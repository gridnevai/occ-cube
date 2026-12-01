#include "core/Document.h"
#include "core/FeatureRegistry.h"
#include "core/RebuildContext.h"
#include "core/Sketch.h"
#include "core/features/BoxFeature.h"
#include "core/features/ExtrudeFeature.h"

#include <BRepBndLib.hxx>
#include <BRepGProp.hxx>
#include <Bnd_Box.hxx>
#include <GProp_GProps.hxx>
#include <QJsonObject>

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

gp_Ax3 xyPlane()
{
  return gp_Ax3(gp_Pnt(0.0, 0.0, 0.0), gp_Dir(0.0, 0.0, 1.0), gp_Dir(1.0, 0.0, 0.0));
}

occad::Body& addBox(occad::Document& theDocument, const std::string& theName,
                    double theSize)
{
  occad::Body& aBody = theDocument.addBody(theName);
  auto aBox = occad::FeatureRegistry::instance().create(occad::BoxFeature::kTypeId,
                                                        theDocument.nextId());
  aBox->parameters().set("dx", theSize);
  aBox->parameters().set("dy", theSize);
  aBox->parameters().set("dz", theSize);
  aBox->parameters().set("x", -theSize / 2.0);
  aBox->parameters().set("y", -theSize / 2.0);
  aBox->parameters().set("z", -theSize / 2.0);
  aBody.addFeature(std::move(aBox));
  return aBody;
}
} // namespace

int main()
{
  using namespace occad;

  // 1. Замкнутый прямоугольник даёт один контур.
  Sketch aSketch(1, "Эскиз", xyPlane());
  aSketch.addRectangle(-20.0, -10.0, 20.0, 10.0);
  aSketch.solve();
  const auto aProfiles = aSketch.closedProfiles();
  check(aProfiles.size() == 1, "прямоугольник должен дать один контур");
  if (!aProfiles.empty())
  {
    check(!aProfiles.front().wire.IsNull(), "wire контура пустой");
    check(!aProfiles.front().key.empty(), "ключ контура пустой");
  }

  // 2. Выдавливание прямоугольника 40 × 20 на 15 мм — объём 12000 мм³.
  Document aDocument("Выдавливание");
  Sketch& aDocSketch = aDocument.addSketch("Эскиз 1", xyPlane());
  aDocSketch.addRectangle(-20.0, -10.0, 20.0, 10.0);
  aDocSketch.solve();
  const auto aDocProfiles = aDocSketch.closedProfiles();
  check(aDocProfiles.size() == 1, "в документе не один контур");
  if (aDocProfiles.empty())
  {
    return 1;
  }

  Body& aBody = aDocument.addBody("Деталь 1");
  auto aExtrude = FeatureRegistry::instance().create(ExtrudeFeature::kTypeId,
                                                     aDocument.nextId());
  check(aExtrude != nullptr, "реестр не создал ExtrudeFeature");
  if (!aExtrude)
  {
    return 1;
  }
  aExtrude->parameters().set("sketchId", static_cast<double>(aDocSketch.id()));
  aExtrude->parameters().set("profile", aDocProfiles.front().key);
  aExtrude->parameters().set("distance", 15.0);
  aBody.addFeature(std::move(aExtrude));

  RebuildContext aContext;
  RebuildResult aResult = aDocument.rebuild(aContext);
  check(aResult.success, "выдавливание не построилось: " + aResult.error);
  check(aBody.isValid(), "тело с выдавливанием невалидно");
  check(isNear(volume(aBody.shape()), 12000.0, 1.0e-6), "объём выдавливания не 12000 мм³");

  // 3. После изменения эскиза перестроение обновляет тело, ключ контура стабилен.
  for (const auto& aPoint : aDocSketch.points())
  {
    if (isNear(aPoint.x, -20.0, 1.0e-9))
    {
      aDocSketch.movePoint(aPoint.id, -30.0, aPoint.y);
    }
    else if (isNear(aPoint.x, 20.0, 1.0e-9))
    {
      aDocSketch.movePoint(aPoint.id, 30.0, aPoint.y);
    }
  }
  check(aDocSketch.solve() != Sketch::SolveStatus::Failed, "эскиз не решился после изменения");
  const auto aChangedProfiles = aDocSketch.closedProfiles();
  check(aChangedProfiles.size() == 1, "после изменения контур потерялся");
  if (!aChangedProfiles.empty())
  {
    check(aChangedProfiles.front().key == aDocProfiles.front().key,
          "ключ контура изменился после редактирования");
  }
  aResult = aDocument.rebuild(aContext);
  check(aResult.success, "перестроение после изменения не удалось: " + aResult.error);
  check(isNear(volume(aBody.shape()), 18000.0, 1.0e-6),
        "объём после изменения не 18000 мм³");

  // 4. Документ с эскизом и выдавливанием переживает JSON-круговорот.
  const QJsonObject aJson = aDocument.toJson();
  QString anError;
  std::unique_ptr<Document> aLoaded = Document::fromJson(aJson, &anError);
  check(aLoaded != nullptr, "документ не загрузился: " + anError.toStdString());
  if (aLoaded)
  {
    RebuildContext aLoadedContext;
    const RebuildResult aLoadedResult = aLoaded->rebuild(aLoadedContext);
    check(aLoadedResult.success,
          "загруженный документ не перестроился: " + aLoadedResult.error);
    check(aLoaded->bodies().size() == 1, "в загруженном документе не одно тело");
    if (!aLoaded->bodies().empty())
    {
      check(isNear(volume(aLoaded->bodies().front()->shape()), 18000.0, 1.0e-6),
            "объём после JSON не 18000 мм³");
    }
  }

  // 5. Окружность тоже является замкнутым контуром.
  Sketch aCircleSketch(2, "Круг", xyPlane());
  aCircleSketch.addCircle(0.0, 0.0, 5.0);
  const auto aCircleProfiles = aCircleSketch.closedProfiles();
  check(aCircleProfiles.size() == 1, "окружность не дала контур");

  Document aCircleDocument("Круг");
  Sketch& aCircle = aCircleDocument.addSketch("Эскиз", xyPlane());
  aCircle.addCircle(0.0, 0.0, 5.0);
  const auto aCircleProfile = aCircle.closedProfiles();
  Body& aCircleBody = aCircleDocument.addBody("Тело");
  auto aCircleExtrude = FeatureRegistry::instance().create(ExtrudeFeature::kTypeId,
                                                           aCircleDocument.nextId());
  aCircleExtrude->parameters().set("sketchId", static_cast<double>(aCircle.id()));
  aCircleExtrude->parameters().set("profile", aCircleProfile.front().key);
  aCircleExtrude->parameters().set("distance", 10.0);
  aCircleBody.addFeature(std::move(aCircleExtrude));
  RebuildContext aCircleContext;
  const RebuildResult aCircleResult = aCircleDocument.rebuild(aCircleContext);
  check(aCircleResult.success, "выдавливание круга не удалось: " + aCircleResult.error);
  const double aCylinderVolume = 3.14159265358979323846 * 5.0 * 5.0 * 10.0;
  check(isNear(volume(aCircleBody.shape()), aCylinderVolume, aCylinderVolume * 1.0e-3),
        "объём цилиндра неверный");

  // 6. Разомкнутая линия не считается контуром.
  Sketch anOpen(3, "Линия", xyPlane());
  const Id aP1 = anOpen.addPoint(0.0, 0.0);
  const Id aP2 = anOpen.addPoint(10.0, 0.0);
  anOpen.addLine(aP1, aP2);
  check(anOpen.closedProfiles().empty(), "открытая линия принята за контур");

  // 7. Окружность внутри прямоугольника даёт контур с отверстием.
  Sketch aMulti(4, "Контур с отверстием", xyPlane());
  aMulti.addRectangle(-20.0, -10.0, 20.0, 10.0);
  aMulti.addCircle(0.0, 0.0, 4.0);
  const auto aNested = aMulti.closedProfiles();
  check(aNested.size() == 1, "вложенный контур должен быть один");
  if (!aNested.empty())
  {
    check(aNested.front().holeKeys.size() == 1, "у контура не найдено отверстие");
    check(aNested.front().key.find(';') != std::string::npos,
          "ключ контура с отверстием не содержит разделитель");
  }

  Document aHoleDocument("Отверстие");
  Sketch& aHoleSketch = aHoleDocument.addSketch("Эскиз", xyPlane());
  aHoleSketch.addRectangle(-20.0, -10.0, 20.0, 10.0);
  aHoleSketch.addCircle(0.0, 0.0, 4.0);
  const auto aHoleProfiles = aHoleSketch.closedProfiles();
  check(aHoleProfiles.size() == 1, "контур с отверстием не найден");
  Body& aHoleBody = aHoleDocument.addBody("Тело");
  auto aHoleExtrude = FeatureRegistry::instance().create(ExtrudeFeature::kTypeId,
                                                        aHoleDocument.nextId());
  aHoleExtrude->parameters().set("sketchId", static_cast<double>(aHoleSketch.id()));
  aHoleExtrude->parameters().set("profile", aHoleProfiles.front().key);
  aHoleExtrude->parameters().set("distance", 10.0);
  aHoleBody.addFeature(std::move(aHoleExtrude));
  RebuildContext aHoleContext;
  const RebuildResult aHoleResult = aHoleDocument.rebuild(aHoleContext);
  check(aHoleResult.success, "выдавливание с отверстием не удалось: " + aHoleResult.error);
  const double aHoleExpected = (40.0 * 20.0 - 3.14159265358979323846 * 4.0 * 4.0) * 10.0;
  check(isNear(volume(aHoleBody.shape()), aHoleExpected, 1.0e-3),
        "объём тела с отверстием неверный");

  // 8. Выдавливание «в обе стороны» симметрично относительно плоскости.
  Document aMidDocument("Симметрично");
  Sketch& aMidSketch = aMidDocument.addSketch("Эскиз", xyPlane());
  aMidSketch.addRectangle(-20.0, -10.0, 20.0, 10.0);
  const auto aMidProfiles = aMidSketch.closedProfiles();
  Body& aMidBody = aMidDocument.addBody("Тело");
  auto aMidExtrude = FeatureRegistry::instance().create(ExtrudeFeature::kTypeId,
                                                        aMidDocument.nextId());
  aMidExtrude->parameters().set("sketchId", static_cast<double>(aMidSketch.id()));
  aMidExtrude->parameters().set("profile", aMidProfiles.front().key);
  aMidExtrude->parameters().set("distance", 20.0);
  aMidExtrude->parameters().set("midplane", true);
  aMidBody.addFeature(std::move(aMidExtrude));
  RebuildContext aMidContext;
  const RebuildResult aMidResult = aMidDocument.rebuild(aMidContext);
  check(aMidResult.success, "симметричное выдавливание не удалось: " + aMidResult.error);
  check(isNear(volume(aMidBody.shape()), 16000.0, 1.0e-6),
        "объём симметричного выдавливания не 16000");
  Bnd_Box aMidBox;
  BRepBndLib::Add(aMidBody.shape(), aMidBox);
  if (!aMidBox.IsVoid())
  {
    double aXmin = 0, aYmin = 0, aZmin = 0, aXmax = 0, aYmax = 0, aZmax = 0;
    aMidBox.Get(aXmin, aYmin, aZmin, aXmax, aYmax, aZmax);
    check(isNear(aZmin, -10.0, 1.0e-6) && isNear(aZmax, 10.0, 1.0e-6),
          "симметричное выдавливание не по -10..10 мм");
  }

  // 9. Вырезание выдавливанием из существующего тела (сквозное отверстие).
  Document aCutDocument("Вырезание");
  Body& aCubeBody = addBox(aCutDocument, "Куб", 80.0);
  Sketch& aCutSketch = aCutDocument.addSketch("Эскиз", xyPlane());
  aCutSketch.addRectangle(-10.0, -10.0, 10.0, 10.0);
  const auto aCutProfiles = aCutSketch.closedProfiles();
  auto aCutExtrude = FeatureRegistry::instance().create(ExtrudeFeature::kTypeId,
                                                        aCutDocument.nextId());
  aCutExtrude->parameters().set("sketchId", static_cast<double>(aCutSketch.id()));
  aCutExtrude->parameters().set("profile", aCutProfiles.front().key);
  aCutExtrude->parameters().set("distance", 200.0);
  aCutExtrude->parameters().set("midplane", true);
  aCutExtrude->parameters().set("operation", std::string("cut"));
  aCubeBody.addFeature(std::move(aCutExtrude));
  RebuildContext aCutContext;
  const RebuildResult aCutResult = aCutDocument.rebuild(aCutContext);
  check(aCutResult.success, "вырезание выдавливанием не удалось: " + aCutResult.error);
  check(isNear(volume(aCubeBody.shape()), 512000.0 - 20.0 * 20.0 * 80.0, 1.0e-3),
        "объём куба с вырезанным отверстием неверный");

  if (myFailures != 0)
  {
    std::cerr << myFailures << " проверок не пройдено" << std::endl;
    return 1;
  }
  std::cout << "Все проверки выдавливания пройдены" << std::endl;
  return 0;
}
