#include "core/Document.h"
#include "core/FeatureRegistry.h"
#include "core/Log.h"
#include "core/RebuildContext.h"
#include "core/ShapeIO.h"
#include "core/SketchPlane.h"
#include "core/TopoNaming.h"

#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonParseError>
#include <QSaveFile>
#include <QString>

#include <TopAbs_ShapeEnum.hxx>
#include <TopoDS.hxx>

#include <algorithm>
#include <exception>

namespace occad
{
namespace
{
QString toString(const std::string& theText)
{
  return QString::fromStdString(theText);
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
  if (!aFile.open(QIODevice::ReadOnly | QIODevice::Text))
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
    if (theError)
    {
      *theError = QStringLiteral("Некорректный JSON: %1").arg(aParseError.errorString());
    }
    return nullptr;
  }
  return fromJson(aJson.object(), theError);
}

} // namespace occad
