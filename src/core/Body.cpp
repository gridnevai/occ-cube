#include "core/Body.h"
#include "core/Log.h"
#include "core/RebuildContext.h"
#include "core/OcafHistory.h"
#include "core/TopoHistory.h"

#include <BRepCheck_Analyzer.hxx>
#include <Standard_Failure.hxx>

#include <QJsonArray>
#include <QJsonValue>
#include <QString>

#include <algorithm>
#include <exception>

namespace occad
{
Body::Body(Id theId, std::string theName)
    : myId(theId)
    , myName(std::move(theName))
{
}

Feature* Body::addFeature(std::unique_ptr<Feature> theFeature)
{
  if (!theFeature)
  {
    return nullptr;
  }
  myFeatures.push_back(std::move(theFeature));
  return myFeatures.back().get();
}

Feature* Body::feature(Id theId)
{
  for (const auto& aFeature : myFeatures)
  {
    if (aFeature->id() == theId)
    {
      return aFeature.get();
    }
  }
  return nullptr;
}

const Feature* Body::feature(Id theId) const
{
  for (const auto& aFeature : myFeatures)
  {
    if (aFeature->id() == theId)
    {
      return aFeature.get();
    }
  }
  return nullptr;
}

bool Body::removeFeature(Id theId)
{
  for (auto anIt = myFeatures.begin(); anIt != myFeatures.end(); ++anIt)
  {
    if ((*anIt)->id() == theId)
    {
      myFeatures.erase(anIt);
      return true;
    }
  }
  return false;
}

RebuildResult Body::rebuild(RebuildContext& theContext)
{
  myShape.Nullify();
  myValid = false;
  myError.clear();
  myTopoNames.clear();

  myOcafHistory.beginBody(myId);

  TopoDS_Shape aCurrent;
  TopoNameMap aNames;
  int anIndex = 0;
  const int aTotal = static_cast<int>(myFeatures.size());

  for (const auto& aFeature : myFeatures)
  {
    if (theContext.isCancelled())
    {
      myError = "Перестроение отменено";
      return RebuildResult::cancel();
    }

    if (aFeature->isSuppressed())
    {
      continue;
    }

    try
    {
      theContext.beginFeature(aFeature->id(), aCurrent.IsNull() ? nullptr : &aNames);
      TopoDS_Shape aNext = aFeature->compute(theContext, aCurrent);

      TopoNameMap aNextNames;
      if (theContext.hasOutputNames())
      {
        aNextNames = theContext.takeOutputNames();
      }
      else if (!aNext.IsNull())
      {
        if (aCurrent.IsNull())
        {
          assignBaseNames(aFeature->id(), aNext, aNextNames);
        }
        else
        {
          propagateUnchanged(aCurrent, aNext, aFeature->id(), aNames, aNextNames);
        }
      }

      if (aCurrent.IsNull())
      {
        myOcafHistory.recordBase(aFeature->id(), aNext, aNextNames);
      }
      else
      {
        myOcafHistory.recordFeature(aFeature->id(), aCurrent, aNext, aNames,
                                    aNextNames);
      }

      aCurrent = std::move(aNext);
      aNames = std::move(aNextNames);
    }
    catch (const Standard_Failure& theError)
    {
      myError = QString("Операция «%1»: %2")
                    .arg(QString::fromStdString(aFeature->name()),
                         QString::fromUtf8(theError.GetMessageString()))
                    .toStdString();
      qCWarning(occadLog) << QString::fromStdString(myError);
      return RebuildResult::failure(myError);
    }
    catch (const std::exception& theError)
    {
      myError = QString("Операция «%1»: %2")
                    .arg(QString::fromStdString(aFeature->name()),
                         QString::fromUtf8(theError.what()))
                    .toStdString();
      qCWarning(occadLog) << QString::fromStdString(myError);
      return RebuildResult::failure(myError);
    }

    ++anIndex;
    theContext.reportProgress(aTotal > 0 ? (100 * anIndex) / aTotal : 100,
                              QString::fromStdString(aFeature->name()));
  }

  if (aCurrent.IsNull())
  {
    myError = "В теле нет геометрии: добавьте операцию или включите подавленные";
    return RebuildResult::failure(myError);
  }

  BRepCheck_Analyzer aChecker(aCurrent);
  if (!aChecker.IsValid())
  {
    myError = "Построенная форма не прошла проверку BRepCheck";
    qCWarning(occadLog) << QString::fromStdString(myError);
    return RebuildResult::failure(myError);
  }

  myShape = aCurrent;
  myTopoNames = std::move(aNames);
  myValid = true;
  return RebuildResult{};
}

void Body::restoreTopoNames(const QJsonArray& theJson, const TopoDS_Shape& theShape)
{
  myTopoNames.clear();
  topoNamesFromJson(theJson, theShape, myTopoNames);
}

void Body::setColor(double theRed, double theGreen, double theBlue)
{
  myHasColor = true;
  myColorRed = std::clamp(theRed, 0.0, 1.0);
  myColorGreen = std::clamp(theGreen, 0.0, 1.0);
  myColorBlue = std::clamp(theBlue, 0.0, 1.0);
}

void Body::clearColor()
{
  myHasColor = false;
}

QString Body::ocafBase64(QString* theError) const
{
  return myOcafHistory.toBase64(theError);
}

bool Body::restoreOcaf(const QString& theText, QString* theError)
{
  return myOcafHistory.fromBase64(theText, myId, theError);
}

TopoDS_Shape Body::resolveTopoName(const TopoName& theName) const
{
  TopoDS_Shape aShape = myOcafHistory.resolve(theName);
  if (!aShape.IsNull())
  {
    return aShape;
  }
  return myTopoNames.first(theName);
}

QJsonObject Body::toJson() const
{
  QJsonObject aJson;
  aJson["id"] = static_cast<double>(myId);
  aJson["name"] = QString::fromStdString(myName);
  aJson["visible"] = myVisible;

  const TopoDS_Shape& aNamedShape = myShape.IsNull() ? myCachedShape : myShape;
  aJson["topoNames"] = topoNamesToJson(myTopoNames, aNamedShape);

  QString anOcafError;
  const QString anOcaf = myOcafHistory.toBase64(&anOcafError);
  if (!anOcaf.isEmpty())
  {
    aJson["ocaf"] = anOcaf;
  }
  else if (!anOcafError.isEmpty())
  {
    qCWarning(occadLog) << anOcafError;
  }

  if (myHasColor)
  {
    aJson["color"] = QJsonArray{myColorRed, myColorGreen, myColorBlue};
  }
  if (!myLayers.empty())
  {
    QJsonArray aLayers;
    for (const std::string& aLayer : myLayers)
    {
      aLayers.append(QString::fromStdString(aLayer));
    }
    aJson["layers"] = aLayers;
  }

  QJsonArray aFeatures;
  for (const auto& aFeature : myFeatures)
  {
    aFeatures.append(aFeature->toJson());
  }
  aJson["features"] = aFeatures;
  return aJson;
}

} // namespace occad
