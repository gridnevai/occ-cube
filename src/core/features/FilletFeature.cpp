#include "core/features/FilletFeature.h"
#include "core/TopoHistory.h"
#include "core/TopoNaming.h"
#include "core/RebuildContext.h"
#include "core/Types.h"

#include <BRepAdaptor_Curve.hxx>
#include <BRepFilletAPI_MakeChamfer.hxx>
#include <BRepFilletAPI_MakeFillet.hxx>
#include <BRepGProp.hxx>
#include <GProp_GProps.hxx>
#include <Standard_ConstructionError.hxx>
#include <TopExp.hxx>
#include <TopTools_IndexedMapOfShape.hxx>
#include <TopoDS.hxx>
#include <TopoDS_Edge.hxx>

#include <QStringList>

#include <algorithm>
#include <cmath>
#include <optional>
#include <sstream>

namespace occad
{
namespace
{
struct EdgeSignature
{
  gp_Pnt p1;
  gp_Pnt p2;
  gp_Pnt mid;
  double length = 0.0;
};

QString formatNumber(double theValue)
{
  return QString::number(theValue, 'g', 12);
}

std::optional<EdgeSignature> computeSignature(const TopoDS_Edge& theEdge)
{
  try
  {
    BRepAdaptor_Curve aCurve(theEdge);
    const double aFirst = aCurve.FirstParameter();
    const double aLast = aCurve.LastParameter();
    GProp_GProps aProps;
    BRepGProp::LinearProperties(theEdge, aProps);

    EdgeSignature aSignature;
    aSignature.p1 = aCurve.Value(aFirst);
    aSignature.p2 = aCurve.Value(aLast);
    aSignature.mid = aCurve.Value((aFirst + aLast) / 2.0);
    aSignature.length = std::abs(aProps.Mass());
    return aSignature;
  }
  catch (const Standard_Failure&)
  {
    return std::nullopt;
  }
}

QString signatureToString(const EdgeSignature& theSignature)
{
  return QStringLiteral("%1,%2,%3;%4,%5,%6;%7,%8,%9;%10")
      .arg(formatNumber(theSignature.p1.X()), formatNumber(theSignature.p1.Y()),
           formatNumber(theSignature.p1.Z()))
      .arg(formatNumber(theSignature.p2.X()), formatNumber(theSignature.p2.Y()),
           formatNumber(theSignature.p2.Z()))
      .arg(formatNumber(theSignature.mid.X()), formatNumber(theSignature.mid.Y()),
           formatNumber(theSignature.mid.Z()))
      .arg(formatNumber(theSignature.length));
}

std::optional<EdgeSignature> parseSignature(const QString& theText)
{
  const QStringList aParts = theText.split(QLatin1Char(';'));
  if (aParts.size() != 4)
  {
    return std::nullopt;
  }

  const QStringList aP1 = aParts.at(0).split(QLatin1Char(','));
  const QStringList aP2 = aParts.at(1).split(QLatin1Char(','));
  const QStringList aMid = aParts.at(2).split(QLatin1Char(','));
  if (aP1.size() != 3 || aP2.size() != 3 || aMid.size() != 3)
  {
    return std::nullopt;
  }

  EdgeSignature aSignature;
  aSignature.p1.SetCoord(aP1.at(0).toDouble(), aP1.at(1).toDouble(), aP1.at(2).toDouble());
  aSignature.p2.SetCoord(aP2.at(0).toDouble(), aP2.at(1).toDouble(), aP2.at(2).toDouble());
  aSignature.mid.SetCoord(aMid.at(0).toDouble(), aMid.at(1).toDouble(), aMid.at(2).toDouble());
  aSignature.length = aParts.at(3).toDouble();
  return aSignature;
}

double signatureDistance(const EdgeSignature& theWanted, const EdgeSignature& theCurrent)
{
  const double aDirect = theWanted.p1.Distance(theCurrent.p1)
                         + theWanted.p2.Distance(theCurrent.p2);
  const double aReversed = theWanted.p1.Distance(theCurrent.p2)
                           + theWanted.p2.Distance(theCurrent.p1);
  return std::min(aDirect, aReversed) + theWanted.mid.Distance(theCurrent.mid)
         + std::abs(theWanted.length - theCurrent.length) * 0.1;
}
} // namespace

FilletFeature::FilletFeature(Id theId, const Parameters& theParameters)
    : Feature(theId, kTypeId)
{
  parameters() = theParameters;
  if (!parameters().contains("radius"))
  {
    parameters().set("radius", 2.0);
  }
  if (!parameters().contains("chamfer"))
  {
    parameters().set("chamfer", false);
  }
  if (!parameters().contains("edges"))
  {
    parameters().set("edges", std::string{});
  }

  if (name().empty())
  {
    setName(parameters().boolean("chamfer", false) ? "Фаска" : "Скругление");
  }
}

TopoDS_Shape FilletFeature::compute(RebuildContext& theContext,
                                    const TopoDS_Shape& theCurrent) const
{
  (void)theContext;

  if (theCurrent.IsNull())
  {
    throw Standard_ConstructionError("Нет тела для скругления/фаски");
  }

  const double aRadius = parameters().number("radius", 2.0);
  if (aRadius <= units::Tolerance)
  {
    throw Standard_ConstructionError("Радиус скругления должен быть больше нуля");
  }

  const std::string anEncodedEdges = parameters().text("edges", "");
  std::vector<TopoDS_Edge> anEdges;
  if (anEncodedEdges.empty())
  {
    TopTools_IndexedMapOfShape anEdgeMap;
    TopExp::MapShapes(theCurrent, TopAbs_EDGE, anEdgeMap);
    for (Standard_Integer i = 1; i <= anEdgeMap.Extent(); ++i)
    {
      anEdges.push_back(TopoDS::Edge(anEdgeMap(i)));
    }
  }
  else
  {
    QString anError;
    anEdges = matchEdges(theContext.inputNames(), theCurrent, anEncodedEdges, &anError);
    if (anEdges.empty())
    {
      throw Standard_ConstructionError(
          anError.isEmpty() ? "Выбранные рёбра не найдены" : anError.toUtf8().constData());
    }
  }

  if (anEdges.empty())
  {
    throw Standard_ConstructionError("В теле нет рёбер для скругления/фаски");
  }

  const bool isChamfer = parameters().boolean("chamfer", false);
  if (isChamfer)
  {
    BRepFilletAPI_MakeChamfer aMaker(theCurrent);
    for (const TopoDS_Edge& anEdge : anEdges)
    {
      aMaker.Add(aRadius, anEdge);
    }
    aMaker.Build();
    if (!aMaker.IsDone() || aMaker.Shape().IsNull())
    {
      throw Standard_ConstructionError("Не удалось построить фаску");
    }
    TopoNameMap aNames;
    if (const TopoNameMap* anInputNames = theContext.inputNames())
    {
      propagateNames(aMaker, aMaker.Shape(), id(), *anInputNames, aNames);
    }
    else
    {
      assignBaseNames(id(), aMaker.Shape(), aNames);
    }
    theContext.setOutputNames(std::move(aNames));
    return aMaker.Shape();
  }

  BRepFilletAPI_MakeFillet aMaker(theCurrent);
  for (const TopoDS_Edge& anEdge : anEdges)
  {
    aMaker.Add(aRadius, anEdge);
  }
  aMaker.Build();
  if (!aMaker.IsDone() || aMaker.Shape().IsNull())
  {
    throw Standard_ConstructionError("Не удалось построить скругление");
  }
  TopoNameMap aNames;
  if (const TopoNameMap* anInputNames = theContext.inputNames())
  {
    propagateNames(aMaker, aMaker.Shape(), id(), *anInputNames, aNames);
  }
  else
  {
    assignBaseNames(id(), aMaker.Shape(), aNames);
  }
  theContext.setOutputNames(std::move(aNames));
  return aMaker.Shape();
}

std::string FilletFeature::encodeEdges(const TopoNameMap& theNames,
                                       const TopoDS_Shape& theBody,
                                       const std::vector<TopoDS_Edge>& theEdges)
{
  std::vector<QString> aNames;
  for (const TopoDS_Edge& anEdge : theEdges)
  {
    QString aName = QString::fromStdString(theNames.nameOf(anEdge));
    if (aName.isEmpty())
    {
      aName = TopoNaming::describe(theBody, anEdge);
    }
    if (!aName.isEmpty())
    {
      aNames.push_back(aName);
    }
  }
  return TopoNaming::encode(aNames).toStdString();
}

std::string FilletFeature::encodeEdges(const TopoDS_Shape& theBody,
                                       const std::vector<TopoDS_Edge>& theEdges)
{
  return encodeEdges(TopoNameMap{}, theBody, theEdges);
}

std::vector<TopoDS_Edge> FilletFeature::matchEdges(const TopoNameMap* theNames,
                                                   const TopoDS_Shape& theShape,
                                                   const std::string& theEncoded,
                                                   QString* theError)
{
  std::vector<TopoDS_Edge> aResult;
  if (theEncoded.empty() || theShape.IsNull())
  {
    return aResult;
  }

  const QString anEncodedText = QString::fromStdString(theEncoded);
  if (anEncodedText.trimmed().startsWith(QLatin1Char('[')))
  {
    const std::vector<QString> aNames = TopoNaming::decode(anEncodedText);
    if (aNames.empty())
    {
      if (theError)
      {
        *theError = QStringLiteral("Некорректные топологические имена рёбер");
      }
      return aResult;
    }
    for (const QString& aName : aNames)
    {
      TopoDS_Shape aShape;
      if (theNames)
      {
        aShape = theNames->first(aName.toStdString());
      }
      if (aShape.IsNull())
      {
        aShape = TopoNaming::resolve(theShape, aName);
      }
      if (aShape.IsNull() || aShape.ShapeType() != TopAbs_EDGE)
      {
        if (theError)
        {
          *theError = QStringLiteral("Не удалось найти сохранённое ребро по имени");
        }
        return {};
      }
      aResult.push_back(TopoDS::Edge(aShape));
    }
    return aResult;
  }

  const QStringList aTokens =
      anEncodedText.split(QLatin1Char('|'), Qt::SkipEmptyParts);

  TopTools_IndexedMapOfShape anEdgeMap;
  TopExp::MapShapes(theShape, TopAbs_EDGE, anEdgeMap);

  struct Candidate
  {
    TopoDS_Edge edge;
    EdgeSignature signature;
  };
  std::vector<Candidate> aCandidates;
  for (Standard_Integer i = 1; i <= anEdgeMap.Extent(); ++i)
  {
    const TopoDS_Edge anEdge = TopoDS::Edge(anEdgeMap(i));
    const auto aSignature = computeSignature(anEdge);
    if (aSignature)
    {
      aCandidates.push_back({anEdge, *aSignature});
    }
  }

  std::vector<bool> aUsed(aCandidates.size(), false);
  for (const QString& aToken : aTokens)
  {
    const auto aWanted = parseSignature(aToken);
    if (!aWanted)
    {
      if (theError)
      {
        *theError = QStringLiteral("Некорректная подпись ребра");
      }
      return {};
    }

    double aBestScore = 1.0e100;
    std::size_t aBestIndex = 0;
    for (std::size_t i = 0; i < aCandidates.size(); ++i)
    {
      if (aUsed[i])
      {
        continue;
      }
      const double aScore = signatureDistance(*aWanted, aCandidates[i].signature);
      if (aScore < aBestScore)
      {
        aBestScore = aScore;
        aBestIndex = i;
      }
    }

    if (aBestScore > 0.05)
    {
      if (theError)
      {
        *theError = QStringLiteral("Не удалось сопоставить выбранное ребро с телом");
      }
      return {};
    }
    aUsed[aBestIndex] = true;
    aResult.push_back(aCandidates[aBestIndex].edge);
  }
  return aResult;
}

std::vector<TopoDS_Edge> FilletFeature::matchEdges(const TopoDS_Shape& theShape,
                                                   const std::string& theEncoded,
                                                   QString* theError)
{
  return matchEdges(nullptr, theShape, theEncoded, theError);
}

QString FilletFeature::summary() const
{
  const QString aValue = QString::number(parameters().number("radius", 2.0), 'g', 6);
  const std::string anEdges = parameters().text("edges", "");
  int anEdgeCount = 0;
  if (!anEdges.empty())
  {
    const QString anEdgesText = QString::fromStdString(anEdges);
    if (anEdgesText.trimmed().startsWith(QLatin1Char('[')))
    {
      anEdgeCount = static_cast<int>(TopoNaming::decode(anEdgesText).size());
    }
    else
    {
      anEdgeCount =
          static_cast<int>(std::count(anEdges.begin(), anEdges.end(), '|') + 1);
    }
  }
  const QString aSuffix = anEdgeCount > 0
                              ? QStringLiteral(" (%1 рёб.)").arg(anEdgeCount)
                              : QStringLiteral(" (все рёбра)");
  return (parameters().boolean("chamfer", false)
              ? QStringLiteral("Фаска %1 мм").arg(aValue)
              : QStringLiteral("R %1 мм").arg(aValue))
         + aSuffix;
}

} // namespace occad
