#include "core/Body.h"
#include "core/Document.h"
#include "core/FeatureRegistry.h"
#include "core/RebuildContext.h"
#include "core/Sketch.h"
#include "core/features/BoxFeature.h"
#include "core/features/ExtrudeFeature.h"

#include <BRepGProp.hxx>
#include <GProp_GProps.hxx>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QTemporaryDir>

#include <cmath>
#include <iostream>
#include <memory>

namespace
{
int myFailures = 0;

void check(bool theCondition, const std::string& theMessage)
{
  if (!theCondition)
  {
    std::cerr << "FAIL: " << theMessage << std::endl;
    ++myFailures;
  }
}

bool isNear(double theA, double theB, double theTolerance)
{
  return std::abs(theA - theB) <= theTolerance;
}

double volume(const TopoDS_Shape& theShape)
{
  if (theShape.IsNull())
  {
    return 0.0;
  }
  GProp_GProps aProps;
  BRepGProp::VolumeProperties(theShape, aProps);
  return aProps.Mass();
}
} // namespace

int main()
{
  using namespace occad;

  QTemporaryDir aDirectory;
  check(aDirectory.isValid(), "не создан временный каталог");
  if (!aDirectory.isValid())
  {
    return 1;
  }
  const QString aPath = aDirectory.filePath(QStringLiteral("model.occcad"));

  // Документ: куб + эскиз + выдавленное тело.
  Document aDocument("Сохранение");
  Body& aCubeBody = aDocument.addBody("Куб");
  auto aCube = FeatureRegistry::instance().create(BoxFeature::kTypeId, aDocument.nextId());
  aCube->parameters().set("dx", 80.0);
  aCube->parameters().set("dy", 80.0);
  aCube->parameters().set("dz", 80.0);
  aCubeBody.addFeature(std::move(aCube));

  Sketch& aSketch = aDocument.addSketch(
      "Эскиз 1", gp_Ax3(gp_Pnt(0.0, 0.0, 0.0), gp_Dir(0.0, 0.0, 1.0),
                        gp_Dir(1.0, 0.0, 0.0)));
  aSketch.addRectangle(-20.0, -10.0, 20.0, 10.0);
  aSketch.solve();
  const auto aProfiles = aSketch.closedProfiles();

  Body& anExtrudeBody = aDocument.addBody("Выдавленное");
  auto anExtrude = FeatureRegistry::instance().create(ExtrudeFeature::kTypeId,
                                                     aDocument.nextId());
  anExtrude->parameters().set("sketchId", static_cast<double>(aSketch.id()));
  anExtrude->parameters().set("profile", aProfiles.front().key);
  anExtrude->parameters().set("distance", 15.0);
  anExtrudeBody.addFeature(std::move(anExtrude));

  RebuildContext aContext;
  RebuildResult aResult = aDocument.rebuild(aContext);
  check(aResult.success, "исходный документ не построился: " + aResult.error);
  check(isNear(volume(anExtrudeBody.shape()), 12000.0, 1.0e-6),
        "объём выдавленного тела не 12000");

  // Сохранение и проверка JSON с BREP.
  QString anError;
  check(aDocument.save(aPath, &anError), "сохранение не удалось: " + anError.toStdString());
  check(QFile::exists(aPath), "файл документа не создан");

  QFile aFile(aPath);
  check(aFile.open(QIODevice::ReadOnly), "файл не открылся для чтения");
  const QByteArray aRaw = aFile.readAll();
  QJsonParseError aParseError;
  const QJsonDocument aJson = QJsonDocument::fromJson(aRaw, &aParseError);
  check(aJson.isObject(), "сохранённый файл не JSON: " + aParseError.errorString().toStdString());
  QString anOcafModel;
  if (aJson.isObject())
  {
    const QJsonArray aBodies = aJson.object().value("bodies").toArray();
    check(aBodies.size() == 2, "в JSON не два тела");
    for (const QJsonValue& aValue : aBodies)
    {
      check(!aValue.toObject().value("brep").toString().isEmpty(),
            "в теле JSON нет BREP-кэша");
    }
    anOcafModel = aJson.object().value("ocafModel").toString();
    check(!anOcafModel.isEmpty(), "в файле нет OCAF-модели документа");
  }

  // Загрузка напрямую из OCAF-модели: фичи и параметры должны восстановиться.
  if (!anOcafModel.isEmpty())
  {
    std::unique_ptr<Document> anOcafLoaded =
        Document::fromOcafBase64(anOcafModel, &anError);
    check(anOcafLoaded != nullptr, "OCAF-модель не загрузилась: "
                                       + anError.toStdString());
    if (anOcafLoaded)
    {
      check(anOcafLoaded->bodies().size() == 2, "в OCAF не два тела");
      check(anOcafLoaded->sketches().size() == 1, "в OCAF не один эскиз");
      const Body* anOcafExtrude = anOcafLoaded->body(anExtrudeBody.id());
      check(anOcafExtrude != nullptr, "в OCAF нет выдавленного тела");
      if (anOcafExtrude && !anOcafExtrude->features().empty())
      {
        const Feature& aFeature = *anOcafExtrude->features().front();
        check(aFeature.typeId() == ExtrudeFeature::kTypeId,
              "в OCAF потерян тип выдавливания");
        check(isNear(aFeature.parameters().number("distance", 0.0), 15.0, 1.0e-9),
              "в OCAF потеряна глубина выдавливания");
      }
      RebuildContext anOcafContext;
      check(anOcafLoaded->rebuild(anOcafContext).success,
            "документ из OCAF не перестроился");
      if (anOcafExtrude)
      {
        check(isNear(volume(anOcafExtrude->shape()), 12000.0, 1.0e-6),
              "объём тела из OCAF не 12000");
      }
    }
  }

  // Даже если JSON-часть потеряет тела, загрузчик должен взять OCAF-модель.
  if (aJson.isObject() && !anOcafModel.isEmpty())
  {
    QJsonObject aSparse = aJson.object();
    aSparse["bodies"] = QJsonArray();
    aSparse["sketches"] = QJsonArray();
    const QString aSparsePath =
        aDirectory.filePath(QStringLiteral("sparse.occcad"));
    QFile aSparseFile(aSparsePath);
    check(aSparseFile.open(QIODevice::WriteOnly | QIODevice::Text),
          "sparse-файл не создан");
    aSparseFile.write(QJsonDocument(aSparse).toJson(QJsonDocument::Indented));
    aSparseFile.close();
    std::unique_ptr<Document> aSparseLoaded = Document::load(aSparsePath, &anError);
    check(aSparseLoaded != nullptr, "sparse OCAF-документ не загрузился");
    if (aSparseLoaded)
    {
      check(aSparseLoaded->bodies().size() == 2,
            "загрузчик не использовал OCAF при пустом JSON-дереве");
      check(aSparseLoaded->sketches().size() == 1,
            "загрузчик потерял эскиз из OCAF");
    if (!aSparseLoaded->sketches().empty())
    {
      const Sketch& aNativeSketch = *aSparseLoaded->sketches().front();
      check(aNativeSketch.points().size() == 4,
            "в OCAF-эскизе не 4 точки");
      check(aNativeSketch.lines().size() == 4,
            "в OCAF-эскизе не 4 линии");
      check(!aNativeSketch.constraints().empty(),
            "в OCAF-эскизе потеряны ограничения");
    }
    }
  }

  // Сырой BinOcaf (.xbf).
  {
    const QString anXbfPath =
        aDirectory.filePath(QStringLiteral("model.xbf"));
    check(aDocument.saveOcaf(anXbfPath, &anError),
          "OCAF .xbf не сохранился: " + anError.toStdString());
    QFile anXbfFile(anXbfPath);
    check(anXbfFile.open(QIODevice::ReadOnly), ".xbf не открылся");
    const QByteArray anXbfData = anXbfFile.readAll();
    check(!anXbfData.isEmpty() && anXbfData.front() != '{',
          ".xbf записан не как бинарный OCAF");

    std::unique_ptr<Document> anXbfLoaded = Document::load(anXbfPath, &anError);
    check(anXbfLoaded != nullptr, ".xbf не загрузился: " + anError.toStdString());
    if (anXbfLoaded)
    {
      check(anXbfLoaded->bodies().size() == 2, "в .xbf не два тела");
      check(anXbfLoaded->sketches().size() == 1, "в .xbf не один эскиз");
      RebuildContext anXbfContext;
      check(anXbfLoaded->rebuild(anXbfContext).success,
            "документ из .xbf не перестроился");
    }
  }

  // Загрузка и перестроение.
  std::unique_ptr<Document> aLoaded = Document::load(aPath, &anError);
  check(aLoaded != nullptr, "загрузка не удалась: " + anError.toStdString());
  if (aLoaded)
  {
    check(aLoaded->bodies().size() == 2, "после загрузки не два тела");
    check(aLoaded->sketches().size() == 1, "после загрузки не один эскиз");

    const Body* aLoadedExtrude = aLoaded->body(anExtrudeBody.id());
    check(aLoadedExtrude != nullptr, "выдавленное тело потерялось");
    if (aLoadedExtrude)
    {
      check(aLoadedExtrude->hasCachedShape(), "BREP-кэш тела не загрузился");
      check(isNear(volume(aLoadedExtrude->cachedShape()), 12000.0, 1.0e-6),
            "объём BREP-кэша не 12000");
    }

    RebuildContext aLoadedContext;
    const RebuildResult aLoadedResult = aLoaded->rebuild(aLoadedContext);
    check(aLoadedResult.success,
          "загруженный документ не перестроился: " + aLoadedResult.error);
    if (!aLoaded->bodies().empty())
    {
      check(isNear(volume(aLoaded->bodies().front()->shape()), 512000.0, 1.0e-3),
            "объём куба после загрузки неверный");
    }
    if (aLoadedExtrude)
    {
      check(isNear(volume(aLoadedExtrude->shape()), 12000.0, 1.0e-6),
            "объём выдавленного тела после загрузки не 12000");
    }
  }

  // Ошибки файловых операций.
  check(!aDocument.save(aDirectory.filePath(QStringLiteral("no/such/dir/file.occcad")),
                        &anError),
        "сохранение в несуществующий каталог должно падать");
  check(Document::load(aDirectory.filePath(QStringLiteral("missing.occcad")), &anError)
            == nullptr,
        "загрузка несуществующего файла должна падать");

  if (myFailures != 0)
  {
    std::cerr << myFailures << " проверок не пройдено" << std::endl;
    return 1;
  }
  std::cout << "Все проверки сохранения/загрузки пройдены" << std::endl;
  return 0;
}
