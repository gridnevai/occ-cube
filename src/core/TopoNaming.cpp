#include "core/TopoNaming.h"

#include <BRepAdaptor_Curve.hxx>
#include <BRepAdaptor_Surface.hxx>
#include <BRepBndLib.hxx>
#include <BRep_Tool.hxx>
#include <BRepGProp.hxx>
#include <Bnd_Box.hxx>
#include <GProp_GProps.hxx>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <TopExp.hxx>
#include <TopoDS.hxx>
#include <TopTools_IndexedMapOfShape.hxx>

#include <algorithm>
#include <cmath>
#include <utility>

namespace occad
{
namespace
{
struct NameData
{
  TopAbs_ShapeEnum type = TopAbs_SHAPE;
  int index = 0;
  int subType = -1;
  double measure = 0.0;
  double normMeasure = 0.0;
  gp_Pnt p1;
  gp_Pnt p2;
  gp_Pnt center;
  gp_Pnt np1;
  gp_Pnt np2;
  gp_Pnt ncenter;
  int edgeCount = 0;
};

QString typeToString(TopAbs_ShapeEnum theType)
{
  switch (theType)
  {
  case TopAbs_EDGE: return QStringLiteral("edge");
  case TopAbs_FACE: return QStringLiteral("face");
  case TopAbs_VERTEX: return QStringLiteral("vertex");
  default: return QStringLiteral("shape");
  }
}

TopAbs_ShapeEnum typeFromString(const QString& theText)
{
  if (theText == QStringLiteral("edge")) return TopAbs_EDGE;
  if (theText == QStringLiteral("face")) return TopAbs_FACE;
  if (theText == QStringLiteral("vertex")) return TopAbs_VERTEX;
  return TopAbs_SHAPE;
}

QJsonArray pointToJson(const gp_Pnt& thePoint)
{
  return QJsonArray{thePoint.X(), thePoint.Y(), thePoint.Z()};
}

gp_Pnt pointFromJson(const QJsonValue& theValue)
{
  const QJsonArray anArray = theValue.toArray();
  if (anArray.size() != 3)
  {
    return {};
  }
  return gp_Pnt(anArray.at(0).toDouble(), anArray.at(1).toDouble(),
                anArray.at(2).toDouble());
}

gp_Pnt normalized(const gp_Pnt& thePoint, const gp_Pnt& theMin, double theDiag)
{
  if (theDiag <= 1.0e-12)
  {
    return thePoint;
  }
  return gp_Pnt((thePoint.X() - theMin.X()) / theDiag,
                (thePoint.Y() - theMin.Y()) / theDiag,
                (thePoint.Z() - theMin.Z()) / theDiag);
}

void sortEndpoints(gp_Pnt& theP1, gp_Pnt& theP2)
{
  const auto less = [](const gp_Pnt& theA, const gp_Pnt& theB)
  {
    if (std::abs(theA.X() - theB.X()) > 1.0e-9) return theA.X() < theB.X();
    if (std::abs(theA.Y() - theB.Y()) > 1.0e-9) return theA.Y() < theB.Y();
    return theA.Z() < theB.Z();
  };
  if (less(theP2, theP1))
  {
    std::swap(theP1, theP2);
  }
}

void bodyBounds(const TopoDS_Shape& theBody, gp_Pnt& theMin, double& theDiag)
{
  Bnd_Box aBox;
  BRepBndLib::Add(theBody, aBox);
  double aXmin = 0.0, aYmin = 0.0, aZmin = 0.0;
  double aXmax = 0.0, aYmax = 0.0, aZmax = 0.0;
  if (!aBox.IsVoid())
  {
    aBox.Get(aXmin, aYmin, aZmin, aXmax, aYmax, aZmax);
  }
  theMin = gp_Pnt(aXmin, aYmin, aZmin);
  theDiag = theMin.Distance(gp_Pnt(aXmax, aYmax, aZmax));
}

NameData computeData(const TopoDS_Shape& theSubShape, int theIndex,
                     const gp_Pnt& theMin, double theDiag)
{
  NameData aData;
  aData.type = theSubShape.ShapeType();
  aData.index = theIndex;

  const double aDiag = theDiag;

  switch (aData.type)
  {
  case TopAbs_EDGE:
  {
    const TopoDS_Edge anEdge = TopoDS::Edge(theSubShape);
    BRepAdaptor_Curve aCurve(anEdge);
    aData.subType = static_cast<int>(aCurve.GetType());
    aData.p1 = aCurve.Value(aCurve.FirstParameter());
    aData.p2 = aCurve.Value(aCurve.LastParameter());
    sortEndpoints(aData.p1, aData.p2);
    aData.center = aCurve.Value((aCurve.FirstParameter() + aCurve.LastParameter()) / 2.0);

    GProp_GProps aProps;
    BRepGProp::LinearProperties(anEdge, aProps);
    aData.measure = std::abs(aProps.Mass());
    aData.normMeasure = aDiag > 1.0e-12 ? aData.measure / aDiag : 0.0;
    break;
  }
  case TopAbs_FACE:
  {
    const TopoDS_Face aFace = TopoDS::Face(theSubShape);
    BRepAdaptor_Surface aSurface(aFace);
    aData.subType = static_cast<int>(aSurface.GetType());

    GProp_GProps aProps;
    BRepGProp::SurfaceProperties(aFace, aProps);
    aData.center = aProps.CentreOfMass();
    aData.p1 = aData.center;
    aData.p2 = aData.center;
    aData.measure = std::abs(aProps.Mass());
    aData.normMeasure = aDiag > 1.0e-12 ? aData.measure / (aDiag * aDiag) : 0.0;

    TopTools_IndexedMapOfShape anEdges;
    TopExp::MapShapes(aFace, TopAbs_EDGE, anEdges);
    aData.edgeCount = anEdges.Extent();
    break;
  }
  case TopAbs_VERTEX:
  {
    aData.p1 = BRep_Tool::Pnt(TopoDS::Vertex(theSubShape));
    aData.p2 = aData.p1;
    aData.center = aData.p1;
    aData.subType = -1;
    break;
  }
  default:
    break;
  }

  aData.np1 = normalized(aData.p1, theMin, aDiag);
  aData.np2 = normalized(aData.p2, theMin, aDiag);
  aData.ncenter = normalized(aData.center, theMin, aDiag);
  return aData;
}

QJsonObject dataToJson(const NameData& theData)
{
  QJsonObject aJson;
  aJson["t"] = typeToString(theData.type);
  aJson["i"] = theData.index;
  aJson["s"] = theData.subType;
  aJson["v"] = theData.measure;
  aJson["n"] = theData.normMeasure;
  aJson["p1"] = pointToJson(theData.p1);
  aJson["p2"] = pointToJson(theData.p2);
  aJson["c"] = pointToJson(theData.center);
  aJson["np1"] = pointToJson(theData.np1);
  aJson["np2"] = pointToJson(theData.np2);
  aJson["nc"] = pointToJson(theData.ncenter);
  aJson["e"] = theData.edgeCount;
  return aJson;
}

bool parseData(const QString& theName, NameData& theData)
{
  const QJsonDocument aDocument = QJsonDocument::fromJson(theName.toUtf8());
  if (!aDocument.isObject())
  {
    return false;
  }
  const QJsonObject aJson = aDocument.object();
  theData.type = typeFromString(aJson.value("t").toString());
  if (theData.type == TopAbs_SHAPE)
  {
    return false;
  }
  theData.index = aJson.value("i").toInt();
  theData.subType = aJson.value("s").toInt(-1);
  theData.measure = aJson.value("v").toDouble();
  theData.normMeasure = aJson.value("n").toDouble();
  theData.p1 = pointFromJson(aJson.value("p1"));
  theData.p2 = pointFromJson(aJson.value("p2"));
  theData.center = pointFromJson(aJson.value("c"));
  theData.np1 = pointFromJson(aJson.value("np1"));
  theData.np2 = pointFromJson(aJson.value("np2"));
  theData.ncenter = pointFromJson(aJson.value("nc"));
  theData.edgeCount = aJson.value("e").toInt();
  return true;
}

double normalizedDistance(const NameData& theA, const NameData& theB)
{
  return theA.np1.Distance(theB.np1) + theA.np2.Distance(theB.np2)
         + theA.ncenter.Distance(theB.ncenter)
         + std::abs(theA.normMeasure - theB.normMeasure) * 0.5;
}

double absoluteDistance(const NameData& theA, const NameData& theB)
{
  return theA.p1.Distance(theB.p1) + theA.p2.Distance(theB.p2)
         + theA.center.Distance(theB.center)
         + std::abs(theA.measure - theB.measure) * 1.0e-3;
}
} // namespace

QString TopoNaming::describe(const TopoDS_Shape& theBody, const TopoDS_Shape& theSubShape)
{
  if (theBody.IsNull() || theSubShape.IsNull())
  {
    return {};
  }

  gp_Pnt aMin;
  double aDiag = 0.0;
  bodyBounds(theBody, aMin, aDiag);

  TopTools_IndexedMapOfShape aMap;
  TopExp::MapShapes(theBody, theSubShape.ShapeType(), aMap);
  for (Standard_Integer i = 1; i <= aMap.Extent(); ++i)
  {
    if (aMap(i).IsSame(theSubShape))
    {
      return QJsonDocument(dataToJson(computeData(theSubShape, i, aMin, aDiag)))
          .toJson(QJsonDocument::Compact);
    }
  }
  return {};
}

std::vector<QString> TopoNaming::describeAll(const TopoDS_Shape& theBody,
                                             TopAbs_ShapeEnum theType)
{
  std::vector<QString> aNames;
  if (theBody.IsNull())
  {
    return aNames;
  }
  gp_Pnt aMin;
  double aDiag = 0.0;
  bodyBounds(theBody, aMin, aDiag);

  TopTools_IndexedMapOfShape aMap;
  TopExp::MapShapes(theBody, theType, aMap);
  for (Standard_Integer i = 1; i <= aMap.Extent(); ++i)
  {
    const TopoDS_Shape aSubShape = aMap(i);
    aNames.push_back(
        QJsonDocument(dataToJson(computeData(aSubShape, i, aMin, aDiag)))
            .toJson(QJsonDocument::Compact));
  }
  return aNames;
}

TopoDS_Shape TopoNaming::resolve(const TopoDS_Shape& theBody, const QString& theName)
{
  NameData aWanted;
  if (theBody.IsNull() || !parseData(theName, aWanted))
  {
    return {};
  }

  gp_Pnt aMin;
  double aDiag = 0.0;
  bodyBounds(theBody, aMin, aDiag);

  TopTools_IndexedMapOfShape aMap;
  TopExp::MapShapes(theBody, aWanted.type, aMap);
  if (aMap.IsEmpty())
  {
    return {};
  }

  double aBestNormalized = 1.0e100;
  Standard_Integer aBestIndex = 0;
  double aBestAbsolute = 1.0e100;
  Standard_Integer anAbsoluteIndex = 0;

  for (Standard_Integer i = 1; i <= aMap.Extent(); ++i)
  {
    const TopoDS_Shape aCandidate = aMap(i);
    const NameData aData = computeData(aCandidate, i, aMin, aDiag);

    if (aData.subType == aWanted.subType)
    {
      const double anAbsolute = absoluteDistance(aWanted, aData);
      if (anAbsolute < aBestAbsolute)
      {
        aBestAbsolute = anAbsolute;
        anAbsoluteIndex = i;
      }

      double aNormalized = normalizedDistance(aWanted, aData);
      if (i == aWanted.index)
      {
        aNormalized -= 0.05; // предпочитаем тот же топологический индекс
      }
      if (aNormalized < aBestNormalized)
      {
        aBestNormalized = aNormalized;
        aBestIndex = i;
      }
    }
  }

  if (anAbsoluteIndex > 0 && aBestAbsolute < 1.0e-4)
  {
    return aMap(anAbsoluteIndex);
  }
  if (aBestIndex > 0 && aBestNormalized < 0.2)
  {
    return aMap(aBestIndex);
  }
  if (aWanted.index > 0 && aWanted.index <= aMap.Extent())
  {
    const NameData aFallback =
        computeData(aMap(aWanted.index), aWanted.index, aMin, aDiag);
    if (aFallback.subType == aWanted.subType)
    {
      return aMap(aWanted.index);
    }
  }
  return {};
}

QString TopoNaming::encode(const std::vector<QString>& theNames)
{
  QJsonArray anArray;
  for (const QString& aName : theNames)
  {
    if (aName.isEmpty())
    {
      continue;
    }
    const QJsonDocument aDocument = QJsonDocument::fromJson(aName.toUtf8());
    if (aDocument.isObject())
    {
      anArray.append(aDocument.object());
    }
    else
    {
      // Устойчивое историческое имя вида "F3:E5".
      anArray.append(aName);
    }
  }
  return QString::fromUtf8(QJsonDocument(anArray).toJson(QJsonDocument::Compact));
}

std::vector<QString> TopoNaming::decode(const QString& theEncoded)
{
  std::vector<QString> aNames;
  const QJsonDocument aDocument = QJsonDocument::fromJson(theEncoded.toUtf8());
  if (!aDocument.isArray())
  {
    return aNames;
  }
  for (const QJsonValue& aValue : aDocument.array())
  {
    if (aValue.isObject())
    {
      aNames.push_back(
          QJsonDocument(aValue.toObject()).toJson(QJsonDocument::Compact));
    }
    else if (aValue.isString())
    {
      aNames.push_back(aValue.toString());
    }
  }
  return aNames;
}

QString TopoNaming::displayName(const QString& theName)
{
  // Историческое имя: F<фича>:<тип><индекс>.
  if (theName.startsWith(QLatin1Char('F')))
  {
    const int aColon = theName.indexOf(QLatin1Char(':'));
    if (aColon > 1 && aColon + 2 < theName.size())
    {
      bool isFeatureOk = false;
      const int aFeature = theName.mid(1, aColon - 1).toInt(&isFeatureOk);
      bool isIndexOk = false;
      const int anIndex = theName.mid(aColon + 2).toInt(&isIndexOk);
      if (isFeatureOk && isIndexOk)
      {
        const QChar aType = theName.at(aColon + 1);
        const QString aTypeText = aType == QLatin1Char('E')   ? QStringLiteral("Ребро")
                                  : aType == QLatin1Char('F') ? QStringLiteral("Грань")
                                  : aType == QLatin1Char('V') ? QStringLiteral("Вершина")
                                                              : QStringLiteral("Элемент");
        return QStringLiteral("%1 #%2 · F%3").arg(aTypeText).arg(anIndex).arg(aFeature);
      }
    }
  }

  NameData aData;
  if (!parseData(theName, aData))
  {
    return {};
  }
  const QString aType = aData.type == TopAbs_EDGE     ? QStringLiteral("Ребро")
                        : aData.type == TopAbs_FACE   ? QStringLiteral("Грань")
                        : aData.type == TopAbs_VERTEX ? QStringLiteral("Вершина")
                                                      : QStringLiteral("Элемент");
  return QStringLiteral("%1 #%2").arg(aType).arg(aData.index);
}

} // namespace occad
