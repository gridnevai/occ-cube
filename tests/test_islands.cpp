#include "core/Body.h"
#include "core/Document.h"
#include "core/FeatureRegistry.h"
#include "core/RebuildContext.h"
#include "core/Sketch.h"
#include "core/features/ExtrudeFeature.h"

#include <BRepGProp.hxx>
#include <GProp_GProps.hxx>
#include <TopExp.hxx>
#include <TopTools_IndexedMapOfShape.hxx>
#include <TopoDS.hxx>
#include <TopoDS_Face.hxx>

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
  return std::abs(aProps.Mass());
}

gp_Ax3 xyPlane()
{
  return gp_Ax3(gp_Pnt(0.0, 0.0, 0.0), gp_Dir(0.0, 0.0, 1.0), gp_Dir(1.0, 0.0, 0.0));
}
} // namespace

int main()
{
  using namespace occad;
  const double aPi = 3.14159265358979323846;

  // Эскиз: прямоугольник → отверстие → остров → отверстие в острове.
  Sketch aSketch(1, "Острова", xyPlane());
  aSketch.addRectangle(-50.0, -50.0, 50.0, 50.0);
  aSketch.addCircle(0.0, 0.0, 25.0);
  aSketch.addCircle(0.0, 0.0, 15.0);
  aSketch.addCircle(0.0, 0.0, 5.0);
  check(aSketch.solve() != Sketch::SolveStatus::Failed, "эскиз с островами не решился");

  const auto aProfiles = aSketch.closedProfiles();
  check(aProfiles.size() == 1, "эскиз с островами должен дать один профиль");
  if (aProfiles.empty())
  {
    return 1;
  }
  const auto& aProfile = aProfiles.front();
  check(aProfile.holeKeys.size() == 1, "у внешнего контура должно быть одно отверстие");
  check(aProfile.key.find('|') != std::string::npos,
        "ключ профиля не содержит островов");
  check(aProfile.label.contains(QStringLiteral("островов")),
        "подпись профиля не сообщает об островах");

  QString anError;
  const TopoDS_Shape aProfileShape = aSketch.buildProfileShape(aProfile.key, &anError);
  check(!aProfileShape.IsNull(), "профиль с островами не построился: "
                                     + anError.toStdString());
  TopTools_IndexedMapOfShape aFaces;
  TopExp::MapShapes(aProfileShape, TopAbs_FACE, aFaces);
  check(aFaces.Extent() == 2, "профиль должен содержать внешнюю грань и остров");
  TopTools_IndexedMapOfShape aWires;
  TopExp::MapShapes(aProfileShape, TopAbs_WIRE, aWires);
  check(aWires.Extent() == 4, "в профиле должно быть 4 контура (2 грани с отверстиями)");

  Document aDocument("Острова");
  Sketch& aDocSketch = aDocument.addSketch("Эскиз", xyPlane());
  aDocSketch.addRectangle(-50.0, -50.0, 50.0, 50.0);
  aDocSketch.addCircle(0.0, 0.0, 25.0);
  aDocSketch.addCircle(0.0, 0.0, 15.0);
  aDocSketch.addCircle(0.0, 0.0, 5.0);
  aDocSketch.solve();
  const auto aDocProfiles = aDocSketch.closedProfiles();
  check(aDocProfiles.size() == 1, "в документе не найден профиль с островами");
  if (aDocProfiles.empty())
  {
    return 1;
  }

  Body& aBody = aDocument.addBody("Деталь");
  auto aExtrude = FeatureRegistry::instance().create(ExtrudeFeature::kTypeId,
                                                     aDocument.nextId());
  aExtrude->parameters().set("sketchId", static_cast<double>(aDocSketch.id()));
  aExtrude->parameters().set("profile", aDocProfiles.front().key);
  aExtrude->parameters().set("distance", 10.0);
  aBody.addFeature(std::move(aExtrude));

  RebuildContext aContext;
  const RebuildResult aResult = aDocument.rebuild(aContext);
  check(aResult.success, "выдавливание с островами не удалось: " + aResult.error);

  const double anExpectedArea = 10000.0 - 625.0 * aPi + 225.0 * aPi - 25.0 * aPi;
  check(isNear(volume(aBody.shape()), anExpectedArea * 10.0, 1.0),
        "объём тела с островами неверный");
  TopTools_IndexedMapOfShape aSolids;
  TopExp::MapShapes(aBody.shape(), TopAbs_SOLID, aSolids);
  check(aSolids.Extent() == 2, "тело с островом должно состоять из 2 солидов");


  // Вырезание профиля с островом: остров внутри отверстия остаётся
  // материалом, поэтому режущий инструмент строится без острова.
  {
    Document aCutDocument("Вырезание с островом");
    Body& aBase = aCutDocument.addBody("Основа");
    auto aBaseBox = FeatureRegistry::instance().create("box", aCutDocument.nextId());
    aBaseBox->parameters().set("dx", 120.0);
    aBaseBox->parameters().set("dy", 120.0);
    aBaseBox->parameters().set("dz", 20.0);
    aBaseBox->parameters().set("x", -60.0);
    aBaseBox->parameters().set("y", -60.0);
    aBaseBox->parameters().set("z", -10.0);
    aBase.addFeature(std::move(aBaseBox));

    Sketch& aCutSketch = aCutDocument.addSketch("Режущий эскиз", xyPlane());
    aCutSketch.addRectangle(-50.0, -50.0, 50.0, 50.0);
    aCutSketch.addCircle(0.0, 0.0, 25.0);
    aCutSketch.addCircle(0.0, 0.0, 15.0);
    aCutSketch.addCircle(0.0, 0.0, 5.0);
    aCutSketch.solve();
    const auto aCutProfiles = aCutSketch.closedProfiles();
    check(!aCutProfiles.empty(), "режущий профиль с островом не найден");
    if (!aCutProfiles.empty())
    {
      auto aCutExtrude = FeatureRegistry::instance().create(ExtrudeFeature::kTypeId,
                                                             aCutDocument.nextId());
      aCutExtrude->parameters().set("sketchId", static_cast<double>(aCutSketch.id()));
      aCutExtrude->parameters().set("profile", aCutProfiles.front().key);
      aCutExtrude->parameters().set("distance", 20.0);
      aCutExtrude->parameters().set("midplane", true);
      aCutExtrude->parameters().set("operation", std::string("cut"));
      aBase.addFeature(std::move(aCutExtrude));

      RebuildContext aCutContext;
      const RebuildResult aCutResult = aCutDocument.rebuild(aCutContext);
      check(aCutResult.success,
            "вырезание профиля с островом не удалось: " + aCutResult.error);
      const double aRemaining = 120.0 * 120.0 * 20.0
                                - (10000.0 - 625.0 * aPi) * 20.0;
      check(isNear(volume(aBase.shape()), aRemaining, 1.0),
            "остров при вырезании не сохранился как материал");
    }
  }

  // Сохранение/загрузка профиля с островами.
  const QJsonObject aJson = aDocument.toJson();
  std::unique_ptr<Document> aLoaded = Document::fromJson(aJson, &anError);
  check(aLoaded != nullptr, "документ с островами не загрузился: "
                               + anError.toStdString());
  if (aLoaded)
  {
    RebuildContext aLoadedContext;
    const RebuildResult aLoadedResult = aLoaded->rebuild(aLoadedContext);
    check(aLoadedResult.success,
          "после загрузки острова не построились: " + aLoadedResult.error);
    if (aLoadedResult.success)
    {
      check(isNear(volume(aLoaded->bodies().front()->shape()),
                 anExpectedArea * 10.0, 1.0),
            "объём после загрузки не совпадает");
    }
  }

  if (myFailures != 0)
  {
    std::cerr << myFailures << " проверок не пройдено" << std::endl;
    return 1;
  }
  std::cout << "Все проверки вложенных контуров и островов пройдены" << std::endl;
  return 0;
}
