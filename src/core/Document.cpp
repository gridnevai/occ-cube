#include "core/Document.h"
#include "core/FeatureRegistry.h"
#include "core/Log.h"
#include "core/RebuildContext.h"
#include "core/ShapeIO.h"
#include "core/SketchPlane.h"
#include "core/TopoNaming.h"

#include <QFile>
#include <QJsonArray>
#include <QJsonObject>
#include <QJsonDocument>
#include <QJsonParseError>
#include <QSaveFile>
#include <QString>

#include <BinDrivers.hxx>
#include <PCDM_ReaderStatus.hxx>
#include <PCDM_StoreStatus.hxx>
#include <TColStd_DataMapIteratorOfDataMapOfStringInteger.hxx>
#include <TDataStd_DataMapIteratorOfDataMapOfStringReal.hxx>
#include <TDataStd_DataMapIteratorOfDataMapOfStringString.hxx>
#include <TDataStd_NamedData.hxx>
#include <TDataStd_Name.hxx>
#include <TDF_ChildIterator.hxx>
#include <TDocStd_Application.hxx>
#include <TCollection_ExtendedString.hxx>
#include <TopAbs_ShapeEnum.hxx>
#include <TopoDS.hxx>

#include <algorithm>
#include <exception>
#include <sstream>

namespace occad
{
namespace
{
QString toString(const std::string& theText)
{
  return QString::fromStdString(theText);
}

Handle(TDocStd_Application) ocafApplication()
{
  static Handle(TDocStd_Application) anApplication = []()
  {
    Handle(TDocStd_Application) anApp = new TDocStd_Application();
    BinDrivers::DefineFormat(anApp);
    return anApp;
  }();
  return anApplication;
}

TCollection_ExtendedString toExtended(const std::string& theText)
{
  const QString aText = QString::fromStdString(theText);
  return TCollection_ExtendedString(aText.toUtf8().constData(), Standard_True);
}

QString fromExtended(const TCollection_ExtendedString& theText)
{
  return QString::fromUtf16(reinterpret_cast<const char16_t*>(theText.ToExtString()));
}

TDF_Label childByName(const TDF_Label& theParent, const char* theName)
{
  for (TDF_ChildIterator anIt(theParent); anIt.More(); anIt.Next())
  {
    Handle(TDataStd_Name) aName;
    if (anIt.Value().FindAttribute(TDataStd_Name::GetID(), aName) && !aName.IsNull()
        && fromExtended(aName->Get()) == QString::fromLatin1(theName))
    {
      return anIt.Value();
    }
  }
  return {};
}

QString labelName(const TDF_Label& theLabel)
{
  Handle(TDataStd_Name) aName;
  if (theLabel.FindAttribute(TDataStd_Name::GetID(), aName) && !aName.IsNull())
  {
    return fromExtended(aName->Get());
  }
  return {};
}

QString namedString(const Handle(TDataStd_NamedData)& theData, const char* theKey)
{
  if (theData.IsNull())
  {
    return {};
  }
  const TCollection_ExtendedString aKey = toExtended(theKey);
  return theData->HasString(aKey) ? fromExtended(theData->GetString(aKey)) : QString();
}

double namedReal(const Handle(TDataStd_NamedData)& theData, const char* theKey,
                 double theDefault = 0.0)
{
  if (theData.IsNull())
  {
    return theDefault;
  }
  const TCollection_ExtendedString aKey = toExtended(theKey);
  return theData->HasReal(aKey) ? theData->GetReal(aKey) : theDefault;
}

Standard_Integer namedInteger(const Handle(TDataStd_NamedData)& theData, const char* theKey,
                              Standard_Integer theDefault = 0)
{
  if (theData.IsNull())
  {
    return theDefault;
  }
  const TCollection_ExtendedString aKey = toExtended(theKey);
  return theData->HasInteger(aKey) ? theData->GetInteger(aKey) : theDefault;
}

void setFeatureParameters(const Handle(TDataStd_NamedData)& theData,
                          const Parameters& theParameters)
{
  for (const auto& [aKey, aValue] : theParameters.values())
  {
    const TCollection_ExtendedString aName = toExtended(aKey);
    if (const auto* aDouble = std::get_if<double>(&aValue))
    {
      theData->SetReal(aName, *aDouble);
    }
    else if (const auto* anInt = std::get_if<int>(&aValue))
    {
      theData->SetInteger(aName, *anInt);
    }
    else if (const auto* aBool = std::get_if<bool>(&aValue))
    {
      theData->SetInteger(aName, *aBool ? 1 : 0);
    }
    else if (const auto* aString = std::get_if<std::string>(&aValue))
    {
      theData->SetString(aName, toExtended(*aString));
    }
  }
}

Parameters readFeatureParameters(const Handle(TDataStd_NamedData)& theData)
{
  Parameters aParameters;
  if (theData.IsNull())
  {
    return aParameters;
  }
  for (TDataStd_DataMapIteratorOfDataMapOfStringReal anIt(theData->GetRealsContainer());
       anIt.More(); anIt.Next())
  {
    aParameters.set(fromExtended(anIt.Key()).toStdString(), anIt.Value());
  }
  for (TColStd_DataMapIteratorOfDataMapOfStringInteger anIt(
           theData->GetIntegersContainer());
       anIt.More(); anIt.Next())
  {
    aParameters.set(fromExtended(anIt.Key()).toStdString(),
                    static_cast<int>(anIt.Value()));
  }
  for (TDataStd_DataMapIteratorOfDataMapOfStringString anIt(
           theData->GetStringsContainer());
       anIt.More(); anIt.Next())
  {
    aParameters.set(fromExtended(anIt.Key()).toStdString(),
                    fromExtended(anIt.Value()).toStdString());
  }
  return aParameters;
}


void setRealValue(const Handle(TDataStd_NamedData)& theData, const char* theKey,
                  double theValue)
{
  theData->SetReal(toExtended(theKey), theValue);
}

void setIntValue(const Handle(TDataStd_NamedData)& theData, const char* theKey,
                 int theValue)
{
  theData->SetInteger(toExtended(theKey), static_cast<Standard_Integer>(theValue));
}

void setStringValue(const Handle(TDataStd_NamedData)& theData, const char* theKey,
                    const std::string& theValue)
{
  theData->SetString(toExtended(theKey), toExtended(theValue));
}

void writeSketchOcaf(const TDF_Label& theLabel, const Sketch& theSketch)
{
  Handle(TDataStd_NamedData) aData = TDataStd_NamedData::Set(theLabel);
  setRealValue(aData, "id", static_cast<double>(theSketch.id()));
  setStringValue(aData, "name", theSketch.name());
  setRealValue(aData, "nextId", static_cast<double>(theSketch.nextIdValue()));

  const TDF_Label aPlaneLabel = theLabel.NewChild();
  TDataStd_Name::Set(aPlaneLabel, toExtended("Plane"));
  Handle(TDataStd_NamedData) aPlane = TDataStd_NamedData::Set(aPlaneLabel);
  const gp_Ax3& anAxes = theSketch.plane();
  setRealValue(aPlane, "originX", anAxes.Location().X());
  setRealValue(aPlane, "originY", anAxes.Location().Y());
  setRealValue(aPlane, "originZ", anAxes.Location().Z());
  setRealValue(aPlane, "normalX", anAxes.Direction().X());
  setRealValue(aPlane, "normalY", anAxes.Direction().Y());
  setRealValue(aPlane, "normalZ", anAxes.Direction().Z());
  setRealValue(aPlane, "xdirX", anAxes.XDirection().X());
  setRealValue(aPlane, "xdirY", anAxes.XDirection().Y());
  setRealValue(aPlane, "xdirZ", anAxes.XDirection().Z());

  if (theSketch.hasFaceBinding())
  {
    const TDF_Label aBindingLabel = theLabel.NewChild();
    TDataStd_Name::Set(aBindingLabel, toExtended("FaceBinding"));
    Handle(TDataStd_NamedData) aBinding = TDataStd_NamedData::Set(aBindingLabel);
    setRealValue(aBinding, "bodyId", static_cast<double>(theSketch.faceBodyId()));
    setStringValue(aBinding, "name", theSketch.faceName());
    setStringValue(aBinding, "fallback", theSketch.faceFallback());
  }

  const TDF_Label aPoints = theLabel.NewChild();
  TDataStd_Name::Set(aPoints, toExtended("Points"));
  for (const Sketch::Point& aPoint : theSketch.points())
  {
    const TDF_Label aLabel = aPoints.NewChild();
    TDataStd_Name::Set(aLabel, toExtended("Point"));
    Handle(TDataStd_NamedData) aValue = TDataStd_NamedData::Set(aLabel);
    setRealValue(aValue, "id", static_cast<double>(aPoint.id));
    setRealValue(aValue, "x", aPoint.x);
    setRealValue(aValue, "y", aPoint.y);
    setIntValue(aValue, "fixed", aPoint.fixed ? 1 : 0);
  }

  const TDF_Label aLines = theLabel.NewChild();
  TDataStd_Name::Set(aLines, toExtended("Lines"));
  for (const Sketch::Line& aLine : theSketch.lines())
  {
    const TDF_Label aLabel = aLines.NewChild();
    TDataStd_Name::Set(aLabel, toExtended("Line"));
    Handle(TDataStd_NamedData) aValue = TDataStd_NamedData::Set(aLabel);
    setRealValue(aValue, "id", static_cast<double>(aLine.id));
    setRealValue(aValue, "p1", static_cast<double>(aLine.p1));
    setRealValue(aValue, "p2", static_cast<double>(aLine.p2));
  }

  const TDF_Label aCircles = theLabel.NewChild();
  TDataStd_Name::Set(aCircles, toExtended("Circles"));
  for (const Sketch::Circle& aCircle : theSketch.circles())
  {
    const TDF_Label aLabel = aCircles.NewChild();
    TDataStd_Name::Set(aLabel, toExtended("Circle"));
    Handle(TDataStd_NamedData) aValue = TDataStd_NamedData::Set(aLabel);
    setRealValue(aValue, "id", static_cast<double>(aCircle.id));
    setRealValue(aValue, "center", static_cast<double>(aCircle.center));
    setRealValue(aValue, "radius", aCircle.radius);
  }

  const TDF_Label aArcs = theLabel.NewChild();
  TDataStd_Name::Set(aArcs, toExtended("Arcs"));
  for (const Sketch::Arc& anArc : theSketch.arcs())
  {
    const TDF_Label aLabel = aArcs.NewChild();
    TDataStd_Name::Set(aLabel, toExtended("Arc"));
    Handle(TDataStd_NamedData) aValue = TDataStd_NamedData::Set(aLabel);
    setRealValue(aValue, "id", static_cast<double>(anArc.id));
    setRealValue(aValue, "start", static_cast<double>(anArc.start));
    setRealValue(aValue, "mid", static_cast<double>(anArc.mid));
    setRealValue(aValue, "end", static_cast<double>(anArc.end));
  }

  const TDF_Label aSplines = theLabel.NewChild();
  TDataStd_Name::Set(aSplines, toExtended("Splines"));
  for (const Sketch::Spline& aSpline : theSketch.splines())
  {
    const TDF_Label aLabel = aSplines.NewChild();
    TDataStd_Name::Set(aLabel, toExtended("Spline"));
    Handle(TDataStd_NamedData) aValue = TDataStd_NamedData::Set(aLabel);
    setRealValue(aValue, "id", static_cast<double>(aSpline.id));
    const TDF_Label aControlPoints = aLabel.NewChild();
    TDataStd_Name::Set(aControlPoints, toExtended("ControlPoints"));
    for (std::size_t i = 0; i < aSpline.points.size(); ++i)
    {
      const TDF_Label aPointRef = aControlPoints.NewChild();
      TDataStd_Name::Set(aPointRef, toExtended("PointRef"));
      Handle(TDataStd_NamedData) aPointData = TDataStd_NamedData::Set(aPointRef);
      setIntValue(aPointData, "index", static_cast<int>(i));
      setRealValue(aPointData, "pointId",
                   static_cast<double>(aSpline.points[i]));
    }
  }

  const TDF_Label aConstraints = theLabel.NewChild();
  TDataStd_Name::Set(aConstraints, toExtended("Constraints"));
  for (const Sketch::Constraint& aConstraint : theSketch.constraints())
  {
    const TDF_Label aLabel = aConstraints.NewChild();
    TDataStd_Name::Set(aLabel, toExtended("Constraint"));
    Handle(TDataStd_NamedData) aValue = TDataStd_NamedData::Set(aLabel);
    setRealValue(aValue, "id", static_cast<double>(aConstraint.id));
    setStringValue(aValue, "type",
                   Sketch::constraintTypeName(aConstraint.type).toStdString());
    setRealValue(aValue, "a", static_cast<double>(aConstraint.a));
    setRealValue(aValue, "b", static_cast<double>(aConstraint.b));
    setRealValue(aValue, "c", static_cast<double>(aConstraint.c));
    setRealValue(aValue, "value", aConstraint.value);
    if (Sketch::isDimensionConstraint(aConstraint.type))
    {
      const TDF_Label aDimensionLabel = aLabel.NewChild();
      TDataStd_Name::Set(aDimensionLabel, toExtended("Dimension"));
      Handle(TDataStd_NamedData) aDimension = TDataStd_NamedData::Set(aDimensionLabel);
      const QString aKind = Sketch::constraintTypeName(aConstraint.type);
      setStringValue(aDimension, "kind", aKind.toStdString());
      setRealValue(aDimension, "value", aConstraint.value);
      double aDisplayValue = aConstraint.value;
      QString aSuffix = QStringLiteral(" мм");
      if (aConstraint.type == Sketch::ConstraintType::Angle)
      {
        aDisplayValue = aConstraint.value * 180.0 / 3.14159265358979323846;
        aSuffix = QStringLiteral(" °");
      }
      QString anAnnotation =
          QStringLiteral("%1 %2%3")
              .arg(aKind, QString::number(aDisplayValue, 'g', 6), aSuffix);
      if (aConstraint.type == Sketch::ConstraintType::Radius)
      {
        anAnnotation.prepend(QStringLiteral("R "));
      }
      else if (aConstraint.type == Sketch::ConstraintType::Diameter)
      {
        anAnnotation.prepend(QStringLiteral("Ø "));
      }
      setStringValue(aDimension, "annotation", anAnnotation.toStdString());
    }
  }
}

std::unique_ptr<Sketch> readSketchOcaf(const TDF_Label& theLabel, QString* theError)
{
  Handle(TDataStd_NamedData) aData;
  theLabel.FindAttribute(TDataStd_NamedData::GetID(), aData);

  const TDF_Label aPlaneLabel = childByName(theLabel, "Plane");
  Handle(TDataStd_NamedData) aPlane;
  if (!aPlaneLabel.IsNull())
  {
    aPlaneLabel.FindAttribute(TDataStd_NamedData::GetID(), aPlane);
  }
  if (aPlane.IsNull())
  {
    if (theError) *theError = QStringLiteral("OCAF: у эскиза нет плоскости");
    return nullptr;
  }

  QJsonObject aJson;
  aJson["id"] = namedReal(aData, "id", 0.0);
  aJson["name"] = namedString(aData, "name");
  aJson["nextId"] = namedReal(aData, "nextId", 1.0);
  QJsonObject aPlaneJson;
  aPlaneJson["origin"] = QJsonArray{namedReal(aPlane, "originX"),
                                     namedReal(aPlane, "originY"),
                                     namedReal(aPlane, "originZ")};
  aPlaneJson["normal"] = QJsonArray{namedReal(aPlane, "normalX"),
                                     namedReal(aPlane, "normalY"),
                                     namedReal(aPlane, "normalZ")};
  aPlaneJson["xdir"] = QJsonArray{namedReal(aPlane, "xdirX"),
                                   namedReal(aPlane, "xdirY"),
                                   namedReal(aPlane, "xdirZ")};
  aJson["plane"] = aPlaneJson;

  const TDF_Label aBindingLabel = childByName(theLabel, "FaceBinding");
  if (!aBindingLabel.IsNull())
  {
    Handle(TDataStd_NamedData) aBinding;
    aBindingLabel.FindAttribute(TDataStd_NamedData::GetID(), aBinding);
    aJson["faceBinding"] = QJsonObject{{"bodyId", namedReal(aBinding, "bodyId", 0.0)},
                                       {"name", namedString(aBinding, "name")},
                                       {"fallback", namedString(aBinding, "fallback")}};
  }

  const auto readEntities = [&](const char* theContainer, auto&& theBuilder)
  {
    QJsonArray anArray;
    const TDF_Label aContainerLabel = childByName(theLabel, theContainer);
    if (!aContainerLabel.IsNull())
    {
      for (TDF_ChildIterator anIt(aContainerLabel); anIt.More(); anIt.Next())
      {
        Handle(TDataStd_NamedData) anEntity;
        anIt.Value().FindAttribute(TDataStd_NamedData::GetID(), anEntity);
        anArray.append(theBuilder(anIt.Value(), anEntity));
      }
    }
    aJson[QString::fromLatin1(theContainer).toLower()] = anArray;
  };

  readEntities("Points", [](const TDF_Label&, const Handle(TDataStd_NamedData)& d)
  {
    return QJsonObject{{"id", namedReal(d, "id", 0.0)},
                       {"x", namedReal(d, "x", 0.0)},
                       {"y", namedReal(d, "y", 0.0)},
                       {"fixed", namedInteger(d, "fixed", 0) != 0}};
  });
  readEntities("Lines", [](const TDF_Label&, const Handle(TDataStd_NamedData)& d)
  {
    return QJsonObject{{"id", namedReal(d, "id", 0.0)},
                       {"p1", namedReal(d, "p1", 0.0)},
                       {"p2", namedReal(d, "p2", 0.0)}};
  });
  readEntities("Circles", [](const TDF_Label&, const Handle(TDataStd_NamedData)& d)
  {
    return QJsonObject{{"id", namedReal(d, "id", 0.0)},
                       {"center", namedReal(d, "center", 0.0)},
                       {"radius", namedReal(d, "radius", 0.0)}};
  });
  readEntities("Arcs", [](const TDF_Label&, const Handle(TDataStd_NamedData)& d)
  {
    return QJsonObject{{"id", namedReal(d, "id", 0.0)},
                       {"start", namedReal(d, "start", 0.0)},
                       {"mid", namedReal(d, "mid", 0.0)},
                       {"end", namedReal(d, "end", 0.0)}};
  });
  readEntities("Splines", [](const TDF_Label& l, const Handle(TDataStd_NamedData)& d)
  {
    QJsonArray aPoints;
    const TDF_Label aControlPoints = childByName(l, "ControlPoints");
    if (!aControlPoints.IsNull())
    {
      for (TDF_ChildIterator anIt(aControlPoints); anIt.More(); anIt.Next())
      {
        Handle(TDataStd_NamedData) aPointData;
        anIt.Value().FindAttribute(TDataStd_NamedData::GetID(), aPointData);
        aPoints.append(namedReal(aPointData, "pointId", 0.0));
      }
    }
    else
    {
      // Совместимость со старым строковым форматом.
      for (const QString& anId : namedString(d, "points").split(QLatin1Char(','),
                                                                Qt::SkipEmptyParts))
      {
        aPoints.append(anId.toDouble());
      }
    }
    return QJsonObject{{"id", namedReal(d, "id", 0.0)}, {"points", aPoints}};
  });
  readEntities("Constraints", [](const TDF_Label&, const Handle(TDataStd_NamedData)& d)
  {
    return QJsonObject{{"id", namedReal(d, "id", 0.0)},
                       {"type", namedString(d, "type")},
                       {"a", namedReal(d, "a", 0.0)},
                       {"b", namedReal(d, "b", 0.0)},
                       {"c", namedReal(d, "c", 0.0)},
                       {"value", namedReal(d, "value", 0.0)}};
  });

  return Sketch::fromJson(aJson, theError);
}

} // namespace

Document::Document()
    : Document("Документ")
{
}

Document::Document(std::string theName)
    : myName(std::move(theName))
{
}

Body& Document::addBody(std::string theName)
{
  return addBody(std::make_unique<Body>(nextId(), std::move(theName)));
}

Body& Document::addBody(std::unique_ptr<Body> theBody)
{
  myBodies.push_back(std::move(theBody));
  return *myBodies.back();
}

Body* Document::body(Id theId)
{
  for (const auto& aBody : myBodies)
  {
    if (aBody->id() == theId)
    {
      return aBody.get();
    }
  }
  return nullptr;
}

Sketch& Document::addSketch(std::string theName, const gp_Ax3& thePlane)
{
  mySketches.push_back(std::make_unique<Sketch>(nextId(), std::move(theName), thePlane));
  return *mySketches.back();
}

void Document::bindSketchToFace(Id theSketchId, Id theBodyId, const TopoName& theName,
                                const std::string& theFallback)
{
  Sketch* aSketch = sketch(theSketchId);
  if (!aSketch)
  {
    return;
  }
  aSketch->bindToFace(theBodyId, theName, theFallback);
  myOcafLinks.setReference("sketch:" + std::to_string(theSketchId), theBodyId, theName);
}

Sketch* Document::sketch(Id theId)
{
  for (const auto& aSketch : mySketches)
  {
    if (aSketch->id() == theId)
    {
      return aSketch.get();
    }
  }
  return nullptr;
}

const Sketch* Document::sketch(Id theId) const
{
  for (const auto& aSketch : mySketches)
  {
    if (aSketch->id() == theId)
    {
      return aSketch.get();
    }
  }
  return nullptr;
}

const Body* Document::body(Id theId) const
{
  for (const auto& aBody : myBodies)
  {
    if (aBody->id() == theId)
    {
      return aBody.get();
    }
  }
  return nullptr;
}

std::size_t Document::featureCount() const
{
  std::size_t aCount = 0;
  for (const auto& aBody : myBodies)
  {
    aCount += aBody->features().size();
  }
  return aCount;
}

Id Document::nextId()
{
  return myNextId++;
}

QString Document::toOcafBase64(QString* theError) const
{
  try
  {
    Handle(TDocStd_Document) anOcaf;
    ocafApplication()->NewDocument(TCollection_ExtendedString("BinOcaf"), anOcaf);
    if (anOcaf.IsNull())
    {
      if (theError)
      {
        *theError = QStringLiteral("OCAF: не удалось создать документ");
      }
      return {};
    }

    const TDF_Label aRoot = anOcaf->Main().NewChild();
    TDataStd_Name::Set(aRoot, toExtended("Model"));
    Handle(TDataStd_NamedData) aRootData = TDataStd_NamedData::Set(aRoot);
    aRootData->SetString(toExtended("name"), toExtended(myName));
    aRootData->SetReal(toExtended("nextId"), static_cast<double>(myNextId));
    const QString anOcafLinks = myOcafLinks.toBase64();
    if (!anOcafLinks.isEmpty())
    {
      aRootData->SetString(toExtended("ocafLinks"), toExtended(anOcafLinks.toStdString()));
    }

    const TDF_Label aBodiesLabel = aRoot.NewChild();
    TDataStd_Name::Set(aBodiesLabel, toExtended("Bodies"));
    for (const auto& aBody : myBodies)
    {
      const TDF_Label aBodyLabel = aBodiesLabel.NewChild();
      TDataStd_Name::Set(aBodyLabel, toExtended(aBody->name()));
      Handle(TDataStd_NamedData) aBodyData = TDataStd_NamedData::Set(aBodyLabel);
      aBodyData->SetReal(toExtended("id"), static_cast<double>(aBody->id()));
      aBodyData->SetInteger(toExtended("visible"), aBody->isVisible() ? 1 : 0);
      aBodyData->SetInteger(toExtended("hasColor"), aBody->hasColor() ? 1 : 0);
      if (aBody->hasColor())
      {
        aBodyData->SetReal(toExtended("colorR"), aBody->colorRed());
        aBodyData->SetReal(toExtended("colorG"), aBody->colorGreen());
        aBodyData->SetReal(toExtended("colorB"), aBody->colorBlue());
      }
      QStringList aLayerList;
      for (const std::string& aLayer : aBody->layers())
      {
        aLayerList.append(QString::fromStdString(aLayer));
      }
      if (!aLayerList.isEmpty())
      {
        aBodyData->SetString(toExtended("layers"),
                             toExtended(aLayerList.join(QStringLiteral(";")).toStdString()));
      }

      const TopoDS_Shape& aNamedShape =
          aBody->shape().IsNull() ? aBody->cachedShape() : aBody->shape();
      const QJsonArray aNames = topoNamesToJson(aBody->topoNames(), aNamedShape);
      if (!aNames.isEmpty())
      {
        aBodyData->SetString(
            toExtended("topoNames"),
            toExtended(QString::fromUtf8(QJsonDocument(aNames).toJson(QJsonDocument::Compact))
                           .toStdString()));
      }
      if (!aNamedShape.IsNull())
      {
        aBodyData->SetString(toExtended("brep"),
                             toExtended(shapeToBase64(aNamedShape).toStdString()));
      }
      const QString anOcaf = aBody->ocafBase64();
      if (!anOcaf.isEmpty())
      {
        aBodyData->SetString(toExtended("ocaf"), toExtended(anOcaf.toStdString()));
      }

      const TDF_Label aFeaturesLabel = aBodyLabel.NewChild();
      TDataStd_Name::Set(aFeaturesLabel, toExtended("Features"));
      for (const auto& aFeature : aBody->features())
      {
        const TDF_Label aFeatureLabel = aFeaturesLabel.NewChild();
        TDataStd_Name::Set(aFeatureLabel, toExtended(aFeature->name()));
        Handle(TDataStd_NamedData) aFeatureData = TDataStd_NamedData::Set(aFeatureLabel);
        aFeatureData->SetReal(toExtended("id"), static_cast<double>(aFeature->id()));
        aFeatureData->SetString(toExtended("type"), toExtended(aFeature->typeId()));
        aFeatureData->SetInteger(toExtended("suppressed"),
                                 aFeature->isSuppressed() ? 1 : 0);
        const TDF_Label aParametersLabel = aFeatureLabel.NewChild();
        TDataStd_Name::Set(aParametersLabel, toExtended("Parameters"));
        Handle(TDataStd_NamedData) aParametersData =
            TDataStd_NamedData::Set(aParametersLabel);
        setFeatureParameters(aParametersData, aFeature->parameters());
      }
    }

    const TDF_Label aSketchesLabel = aRoot.NewChild();
    TDataStd_Name::Set(aSketchesLabel, toExtended("Sketches"));
    for (const auto& aSketch : mySketches)
    {
      const TDF_Label aSketchLabel = aSketchesLabel.NewChild();
      TDataStd_Name::Set(aSketchLabel, toExtended("Sketch"));
      Handle(TDataStd_NamedData) aSketchData = TDataStd_NamedData::Set(aSketchLabel);
      aSketchData->SetReal(toExtended("id"), static_cast<double>(aSketch->id()));
      aSketchData->SetString(toExtended("name"), toExtended(aSketch->name()));
      writeSketchOcaf(aSketchLabel, *aSketch);
    }

    std::ostringstream aStream;
    const PCDM_StoreStatus aStatus = ocafApplication()->SaveAs(anOcaf, aStream);
    if (aStatus != PCDM_SS_OK)
    {
      if (theError)
      {
        *theError = QStringLiteral("OCAF: ошибка сохранения модели, код %1")
                        .arg(static_cast<int>(aStatus));
      }
      return {};
    }
    const std::string aData = aStream.str();
    return QString::fromLatin1(
        QByteArray(aData.data(), static_cast<int>(aData.size())).toBase64());
  }
  catch (const Standard_Failure& theFailure)
  {
    if (theError)
    {
      *theError = QString::fromUtf8(theFailure.GetMessageString());
    }
    return {};
  }
}

bool Document::saveOcaf(const QString& thePath, QString* theError) const
{
  const QString anOcaf = toOcafBase64(theError);
  if (anOcaf.isEmpty())
  {
    return false;
  }
  const QByteArray aData = QByteArray::fromBase64(anOcaf.toLatin1());
  QSaveFile aFile(thePath);
  if (!aFile.open(QIODevice::WriteOnly))
  {
    if (theError)
    {
      *theError = aFile.errorString();
    }
    return false;
  }
  if (aFile.write(aData) != aData.size() || !aFile.commit())
  {
    if (theError)
    {
      *theError = aFile.errorString();
    }
    aFile.cancelWriting();
    return false;
  }
  if (theError)
  {
    theError->clear();
  }
  return true;
}

std::unique_ptr<Document> Document::fromOcafBase64(const QString& theText,
                                                   QString* theError)
{
  const auto fail = [theError](const QString& theMessage) -> std::unique_ptr<Document>
  {
    if (theError)
    {
      *theError = theMessage;
    }
    qCWarning(occadLog) << theMessage;
    return nullptr;
  };

  if (theText.isEmpty())
  {
    return fail("Пустой OCAF-документ");
  }

  try
  {
    const QByteArray aBytes = QByteArray::fromBase64(theText.toLatin1());
    std::istringstream aStream(
        std::string(aBytes.constData(), static_cast<std::size_t>(aBytes.size())));
    Handle(TDocStd_Application) aReaderApp = new TDocStd_Application();
    BinDrivers::DefineFormat(aReaderApp);
    Handle(TDocStd_Document) anOcaf;
    const PCDM_ReaderStatus aStatus = aReaderApp->Open(aStream, anOcaf);
    if (aStatus != PCDM_RS_OK || anOcaf.IsNull())
    {
      return fail(QStringLiteral("OCAF: ошибка загрузки модели, код %1")
                      .arg(static_cast<int>(aStatus)));
    }

    const TDF_Label aRoot = childByName(anOcaf->Main(), "Model");
    if (aRoot.IsNull())
    {
      return fail("OCAF: в документе нет модели");
    }
    Handle(TDataStd_NamedData) aRootData;
    aRoot.FindAttribute(TDataStd_NamedData::GetID(), aRootData);
    auto aDocument = std::make_unique<Document>(
        namedString(aRootData, "name").toStdString());
    aDocument->myNextId = static_cast<Id>(namedReal(aRootData, "nextId", 1.0));
    const QString anOcafLinks = namedString(aRootData, "ocafLinks");
    if (!anOcafLinks.isEmpty())
    {
      aDocument->myOcafLinks.fromBase64(anOcafLinks);
    }

    Id aMaxId = 0;
    const TDF_Label aBodiesLabel = childByName(aRoot, "Bodies");
    if (!aBodiesLabel.IsNull())
    {
      for (TDF_ChildIterator anIt(aBodiesLabel); anIt.More(); anIt.Next())
      {
        const TDF_Label aBodyLabel = anIt.Value();
        Handle(TDataStd_NamedData) aBodyData;
        aBodyLabel.FindAttribute(TDataStd_NamedData::GetID(), aBodyData);
        const Id aBodyId = static_cast<Id>(namedReal(aBodyData, "id", 0.0));
        if (aBodyId == InvalidId)
        {
          continue;
        }
        auto aBody = std::make_unique<Body>(
            aBodyId, namedString(aBodyData, "name").toStdString());
        aBody->setVisible(namedInteger(aBodyData, "visible", 1) != 0);
        if (namedInteger(aBodyData, "hasColor", 0) != 0)
        {
          aBody->setColor(namedReal(aBodyData, "colorR", 0.35),
                          namedReal(aBodyData, "colorG", 0.58),
                          namedReal(aBodyData, "colorB", 0.86));
        }
        const QString anEncodedLayers = namedString(aBodyData, "layers");
        if (!anEncodedLayers.isEmpty())
        {
          std::vector<std::string> aLayers;
          for (const QString& aLayer : anEncodedLayers.split(QLatin1Char(';'),
                                                             Qt::SkipEmptyParts))
          {
            aLayers.push_back(aLayer.toStdString());
          }
          aBody->setLayers(std::move(aLayers));
        }

        const QString aBrep = namedString(aBodyData, "brep");
        const TopoDS_Shape aCached =
            aBrep.isEmpty() ? TopoDS_Shape() : shapeFromBase64(aBrep);
        if (!aCached.IsNull())
        {
          aBody->setCachedShape(aCached);
          const QString aTopoNames = namedString(aBodyData, "topoNames");
          if (!aTopoNames.isEmpty())
          {
            const QJsonDocument aNamesDoc =
                QJsonDocument::fromJson(aTopoNames.toUtf8());
            aBody->restoreTopoNames(aNamesDoc.array(), aCached);
          }
        }
        const QString anOcafBody = namedString(aBodyData, "ocaf");
        if (!anOcafBody.isEmpty())
        {
          aBody->restoreOcaf(anOcafBody);
        }

        const TDF_Label aFeaturesLabel = childByName(aBodyLabel, "Features");
        if (!aFeaturesLabel.IsNull())
        {
          for (TDF_ChildIterator aFeatureIt(aFeaturesLabel); aFeatureIt.More();
               aFeatureIt.Next())
          {
            const TDF_Label aFeatureLabel = aFeatureIt.Value();
            Handle(TDataStd_NamedData) aFeatureData;
            aFeatureLabel.FindAttribute(TDataStd_NamedData::GetID(), aFeatureData);
            const Id aFeatureId =
                static_cast<Id>(namedReal(aFeatureData, "id", 0.0));
            const std::string aType = namedString(aFeatureData, "type").toStdString();
            auto aFeature =
                FeatureRegistry::instance().create(aType, aFeatureId);
            if (!aFeature)
            {
              continue;
            }
            aFeature->setName(namedString(aFeatureData, "name").toStdString());
            if (aFeature->name().empty())
            {
              aFeature->setName(labelName(aFeatureLabel).toStdString());
            }
            aFeature->setSuppressed(namedInteger(aFeatureData, "suppressed", 0) != 0);
            const TDF_Label aParametersLabel = childByName(aFeatureLabel, "Parameters");
            if (!aParametersLabel.IsNull())
            {
              Handle(TDataStd_NamedData) aParametersData;
              aParametersLabel.FindAttribute(TDataStd_NamedData::GetID(), aParametersData);
              aFeature->parameters() = readFeatureParameters(aParametersData);
            }
            aMaxId = std::max(aMaxId, aFeatureId);
            aBody->addFeature(std::move(aFeature));
          }
        }

        aMaxId = std::max(aMaxId, aBodyId);
        aDocument->myBodies.push_back(std::move(aBody));
      }
    }

    const TDF_Label aSketchesLabel = childByName(aRoot, "Sketches");
    if (!aSketchesLabel.IsNull())
    {
      for (TDF_ChildIterator anIt(aSketchesLabel); anIt.More(); anIt.Next())
      {
        Handle(TDataStd_NamedData) aSketchData;
        anIt.Value().FindAttribute(TDataStd_NamedData::GetID(), aSketchData);
        QString anError;
        std::unique_ptr<Sketch> aSketch;
        const QString aJsonText = namedString(aSketchData, "json");
        if (!aJsonText.isEmpty())
        {
          // Совместимость с OCAF-моделями предыдущего шага.
          const QJsonDocument aSketchJson =
              QJsonDocument::fromJson(aJsonText.toUtf8());
          if (aSketchJson.isObject())
          {
            aSketch = Sketch::fromJson(aSketchJson.object(), &anError);
          }
        }
        else
        {
          aSketch = readSketchOcaf(anIt.Value(), &anError);
        }
        if (!aSketch)
        {
          qCWarning(occadLog) << "OCAF-эскиз не загрузился:" << anError;
          continue;
        }
        aMaxId = std::max(aMaxId, aSketch->id());
        aDocument->mySketches.push_back(std::move(aSketch));
      }
    }

    if (aDocument->myNextId <= aMaxId)
    {
      aDocument->myNextId = aMaxId + 1;
    }
    return aDocument;
  }
  catch (const Standard_Failure& theFailure)
  {
    return fail(QString::fromUtf8(theFailure.GetMessageString()));
  }
}

bool Document::updateBoundSketchPlanes()
{
  bool isChanged = false;
  for (const auto& aSketch : mySketches)
  {
    if (!aSketch || !aSketch->hasFaceBinding())
    {
      continue;
    }
    Body* aBody = body(aSketch->faceBodyId());
    if (!aBody || !aBody->isValid() || aBody->shape().IsNull())
    {
      continue;
    }

    const std::string aLinkKey = "sketch:" + std::to_string(aSketch->id());
    Id aFaceBodyId = aSketch->faceBodyId();
    TopoName aFaceName = aSketch->faceName();
    Id aLinkBodyId = InvalidId;
    TopoName aLinkName;
    if (myOcafLinks.reference(aLinkKey, aLinkBodyId, aLinkName))
    {
      aFaceBodyId = aLinkBodyId;
      aFaceName = aLinkName;
    }
    else
    {
      myOcafLinks.setReference(aLinkKey, aSketch->faceBodyId(), aSketch->faceName());
    }
    aBody = body(aFaceBodyId);
    if (!aBody || !aBody->isValid() || aBody->shape().IsNull())
    {
      continue;
    }

    TopoDS_Shape aFace = aBody->ocafHistory().resolve(aFaceName);
    if (aFace.IsNull())
    {
      if (const auto* aShapes = aBody->topoNames().find(aFaceName))
      {
        if (!aShapes->empty())
        {
          aFace = aShapes->front();
        }
      }
    }
    if (aFace.IsNull() && !aSketch->faceFallback().empty())
    {
      aFace = TopoNaming::resolve(
          aBody->shape(), QString::fromStdString(aSketch->faceFallback()));
    }
    if (aFace.IsNull() || aFace.ShapeType() != TopAbs_FACE)
    {
      continue;
    }

    QString anError;
    if (aSketch->updatePlaneFromFace(TopoDS::Face(aFace), &anError))
    {
      isChanged = true;
    }
    const std::string aCurrentName = aBody->topoNames().nameOf(aFace);
    if (!aCurrentName.empty() && aCurrentName != aSketch->faceName())
    {
      aSketch->setFaceName(aCurrentName);
      myOcafLinks.setReference(aLinkKey, aFaceBodyId, aCurrentName);
    }
  }
  return isChanged;
}

RebuildResult Document::rebuild(RebuildContext& theContext)
{
  theContext.setDocument(this);

  if (myBodies.empty())
  {
    return RebuildResult::failure("Документ пуст: нет ни одного тела");
  }

  // Эскизы на гранях зависят от результата перестроения. Делаем несколько
  // проходов, пока плоскости привязанных эскизов не стабилизируются.
  for (int aPass = 0;; ++aPass)
  {
    for (const auto& aBody : myBodies)
    {
      if (theContext.isCancelled())
      {
        return RebuildResult::cancel();
      }

      const RebuildResult aResult = aBody->rebuild(theContext);
      if (!aResult)
      {
        return aResult;
      }
    }

    if (aPass >= 2 || !updateBoundSketchPlanes())
    {
      break;
    }
  }
  return RebuildResult{};
}

QJsonObject Document::toJson() const
{
  QJsonObject aJson;
  aJson["format"] = QString::fromLatin1(kFormatName);
  aJson["version"] = kFormatVersion;
  aJson["name"] = toString(myName);
  aJson["nextId"] = static_cast<double>(myNextId);

  QJsonArray aBodies;
  for (const auto& aBody : myBodies)
  {
    aBodies.append(aBody->toJson());
  }
  aJson["bodies"] = aBodies;

  QJsonArray aSketches;
  for (const auto& aSketch : mySketches)
  {
    aSketches.append(aSketch->toJson());
  }
  aJson["sketches"] = aSketches;

  QString anOcafError;
  const QString anOcafLinks = myOcafLinks.toBase64(&anOcafError);
  if (!anOcafLinks.isEmpty())
  {
    aJson["ocafLinks"] = anOcafLinks;
  }
  else if (!anOcafError.isEmpty())
  {
    qCWarning(occadLog) << anOcafError;
  }
  return aJson;
}

std::unique_ptr<Document> Document::fromJson(const QJsonObject& theJson, QString* theError)
{
  const auto fail = [theError](const QString& theMessage) -> std::unique_ptr<Document>
  {
    if (theError)
    {
      *theError = theMessage;
    }
    qCWarning(occadLog) << theMessage;
    return nullptr;
  };

  if (theJson.value("format").toString() != QString::fromLatin1(kFormatName))
  {
    return fail("Это не документ occcad");
  }
  const int aVersion = theJson.value("version").toInt();
  if (aVersion < 1 || aVersion > kFormatVersion)
  {
    return fail(QString("Неподдерживаемая версия формата: %1").arg(aVersion));
  }

  auto aDocument = std::make_unique<Document>(theJson.value("name").toString("Документ").toStdString());
  aDocument->myNextId = static_cast<Id>(theJson.value("nextId").toDouble(1));

  Id aMaxId = 0;
  const QJsonArray aBodies = theJson.value("bodies").toArray();
  for (const QJsonValue& aBodyValue : aBodies)
  {
    const QJsonObject aBodyJson = aBodyValue.toObject();
    const Id aBodyId = static_cast<Id>(aBodyJson.value("id").toDouble());
    if (aBodyId == InvalidId)
    {
      return fail("В документе найдено тело без идентификатора");
    }

    auto aBody = std::make_unique<Body>(aBodyId,
                                        aBodyJson.value("name").toString("Тело").toStdString());
    aBody->setVisible(aBodyJson.value("visible").toBool(true));
    const QJsonArray aColor = aBodyJson.value("color").toArray();
    if (aColor.size() == 3)
    {
      aBody->setColor(aColor.at(0).toDouble(), aColor.at(1).toDouble(),
                      aColor.at(2).toDouble());
    }
    std::vector<std::string> aLayers;
    for (const QJsonValue& aLayerValue : aBodyJson.value("layers").toArray())
    {
      const QString aLayer = aLayerValue.toString();
      if (!aLayer.isEmpty())
      {
        aLayers.push_back(aLayer.toStdString());
      }
    }
    if (!aLayers.empty())
    {
      aBody->setLayers(std::move(aLayers));
    }

    const QString aBrepText = aBodyJson.value("brep").toString();
    if (!aBrepText.isEmpty())
    {
      const TopoDS_Shape aCached = shapeFromBase64(aBrepText);
      if (!aCached.IsNull())
      {
        aBody->setCachedShape(aCached);
        aBody->restoreTopoNames(aBodyJson.value("topoNames").toArray(), aCached);
      }
    }
    const QString anOcafText = aBodyJson.value("ocaf").toString();
    if (!anOcafText.isEmpty())
    {
      QString anOcafError;
      if (!aBody->restoreOcaf(anOcafText, &anOcafError))
      {
        qCWarning(occadLog) << "OCAF-документ тела не загрузился:" << anOcafError;
      }
    }
    aMaxId = std::max(aMaxId, aBodyId);

    const QJsonArray aFeatures = aBodyJson.value("features").toArray();
    for (const QJsonValue& aFeatureValue : aFeatures)
    {
      auto aFeature = FeatureRegistry::instance().create(aFeatureValue.toObject());
      if (!aFeature)
      {
        return fail("Не удалось создать операцию из документа");
      }
      aMaxId = std::max(aMaxId, aFeature->id());
      aBody->addFeature(std::move(aFeature));
    }
    aDocument->myBodies.push_back(std::move(aBody));
  }

  for (const QJsonValue& aSketchValue : theJson.value("sketches").toArray())
  {
    auto aSketch = Sketch::fromJson(aSketchValue.toObject(), theError);
    if (!aSketch)
    {
      return nullptr;
    }
    aMaxId = std::max(aMaxId, aSketch->id());
    aDocument->mySketches.push_back(std::move(aSketch));
  }

  const QString anOcafLinks = theJson.value("ocafLinks").toString();
  if (!anOcafLinks.isEmpty())
  {
    QString anOcafError;
    if (!aDocument->myOcafLinks.fromBase64(anOcafLinks, &anOcafError))
    {
      qCWarning(occadLog) << "OCAF-ссылки не загрузились:" << anOcafError;
    }
  }

  if (aDocument->myNextId <= aMaxId)
  {
    aDocument->myNextId = aMaxId + 1;
  }
  if (theError)
  {
    theError->clear();
  }
  return aDocument;
}

bool Document::save(const QString& thePath, QString* theError) const
{
  QJsonObject aJson = toJson();
  QJsonArray aBodies = aJson.value("bodies").toArray();
  for (int i = 0; i < aBodies.size() && i < static_cast<int>(myBodies.size()); ++i)
  {
    const Body& aBody = *myBodies[static_cast<std::size_t>(i)];
    if (aBody.shape().IsNull())
    {
      continue;
    }
    QJsonObject aBodyJson = aBodies.at(i).toObject();
    aBodyJson["brep"] = shapeToBase64(aBody.shape());
    aBodies.replace(i, aBodyJson);
  }
  aJson["bodies"] = aBodies;

  QString anOcafError;
  const QString anOcafModel = toOcafBase64(&anOcafError);
  if (!anOcafModel.isEmpty())
  {
    aJson["ocafModel"] = anOcafModel;
  }
  else if (!anOcafError.isEmpty())
  {
    qCWarning(occadLog) << "OCAF-модель не сохранилась:" << anOcafError;
  }

  QSaveFile aFile(thePath);
  if (!aFile.open(QIODevice::WriteOnly | QIODevice::Text))
  {
    if (theError)
    {
      *theError = aFile.errorString();
    }
    return false;
  }

  const QByteArray aData = QJsonDocument(aJson).toJson(QJsonDocument::Indented);
  if (aFile.write(aData) != aData.size())
  {
    if (theError)
    {
      *theError = aFile.errorString();
    }
    aFile.cancelWriting();
    return false;
  }
  if (!aFile.commit())
  {
    if (theError)
    {
      *theError = aFile.errorString();
    }
    return false;
  }
  if (theError)
  {
    theError->clear();
  }
  return true;
}

std::unique_ptr<Document> Document::load(const QString& thePath, QString* theError)
{
  QFile aFile(thePath);
  if (!aFile.open(QIODevice::ReadOnly))
  {
    if (theError)
    {
      *theError = aFile.errorString();
    }
    return nullptr;
  }

  const QByteArray aData = aFile.readAll();
  QJsonParseError aParseError;
  const QJsonDocument aJson = QJsonDocument::fromJson(aData, &aParseError);
  if (aJson.isNull() || !aJson.isObject())
  {
    // Попробовать открыть файл как сырой BinOcaf.
    const QString anOcafText = QString::fromLatin1(aData.toBase64());
    QString anOcafError;
    std::unique_ptr<Document> anOcafDocument =
        fromOcafBase64(anOcafText, &anOcafError);
    if (anOcafDocument)
    {
      return anOcafDocument;
    }
    if (theError)
    {
      *theError = QStringLiteral("Некорректный JSON: %1").arg(aParseError.errorString());
    }
    return nullptr;
  }

  const QJsonObject anObject = aJson.object();
  const QString anOcafModel = anObject.value("ocafModel").toString();
  if (!anOcafModel.isEmpty())
  {
    QString anOcafError;
    std::unique_ptr<Document> anOcafDocument =
        fromOcafBase64(anOcafModel, &anOcafError);
    if (anOcafDocument)
    {
      return anOcafDocument;
    }
    qCWarning(occadLog) << "OCAF-модель не загрузилась, используется JSON:"
                        << anOcafError;
  }
  return fromJson(anObject, theError);
}

} // namespace occad
