#include "core/Document.h"
#include "core/FeatureRegistry.h"
#include "core/RebuildContext.h"
#include "core/Sketch.h"
#include "core/features/ExtrudeFeature.h"

#include <BRepGProp.hxx>
#include <GProp_GProps.hxx>
#include <QJsonObject>
#include <TopExp.hxx>
#include <TopTools_IndexedMapOfShape.hxx>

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
  GProp_GProps aProps;
  BRepGProp::VolumeProperties(theShape, aProps);
  return aProps.Mass();
}

gp_Ax3 xyPlane()
{
  return gp_Ax3(gp_Pnt(0.0, 0.0, 0.0), gp_Dir(0.0, 0.0, 1.0), gp_Dir(1.0, 0.0, 0.0));
}
} // namespace

int main()
{
  using namespace occad;

  // 1. Полукруг: дуга + линия образуют замкнутый контур.
  Sketch aSketch(1, "Полукруг", xyPlane());
  const Id aStart = aSketch.addPoint(-10.0, 0.0);
  const Id aMid = aSketch.addPoint(0.0, 10.0);
  const Id anEnd = aSketch.addPoint(10.0, 0.0);
  const Id anArc = aSketch.addArc(aStart, aMid, anEnd);
  check(anArc != InvalidId, "дуга не создана");
  const Id aBaseLine = aSketch.addLine(anEnd, aStart);
  check(aBaseLine != InvalidId, "основание полукруга не создано");

  {
    const TopoDS_Shape aShape = aSketch.toShape();
    TopTools_IndexedMapOfShape anEdges;
    TopExp::MapShapes(aShape, TopAbs_EDGE, anEdges);
    check(anEdges.Extent() >= 2, "форма эскиза не содержит дугу и линию");
  }

  const auto aProfiles = aSketch.closedProfiles();
  check(aProfiles.size() == 1, "полукруг не дал один контур");
  if (!aProfiles.empty())
  {
    check(aProfiles.front().key.find('a') != std::string::npos,
          "в ключе контура нет дуги");
  }

  // 2. Выдавливание полукруга: площадь πr²/2 × высота.
  Document aDocument("Дуга");
  Sketch& aDocSketch = aDocument.addSketch("Эскиз", xyPlane());
  const Id aDocStart = aDocSketch.addPoint(-10.0, 0.0);
  const Id aDocMid = aDocSketch.addPoint(0.0, 10.0);
  const Id aDocEnd = aDocSketch.addPoint(10.0, 0.0);
  aDocSketch.addArc(aDocStart, aDocMid, aDocEnd);
  aDocSketch.addLine(aDocEnd, aDocStart);
  const auto aDocProfiles = aDocSketch.closedProfiles();
  check(aDocProfiles.size() == 1, "контур полукруга не найден в документе");
  if (aDocProfiles.empty())
  {
    return 1;
  }

  Body& aBody = aDocument.addBody("Полукруг");
  auto aExtrude = FeatureRegistry::instance().create(ExtrudeFeature::kTypeId,
                                                     aDocument.nextId());
  aExtrude->parameters().set("sketchId", static_cast<double>(aDocSketch.id()));
  aExtrude->parameters().set("profile", aDocProfiles.front().key);
  aExtrude->parameters().set("distance", 4.0);
  aBody.addFeature(std::move(aExtrude));

  RebuildContext aContext;
  const RebuildResult aResult = aDocument.rebuild(aContext);
  check(aResult.success, "выдавливание дуги не удалось: " + aResult.error);
  const double aExpected = 3.14159265358979323846 * 10.0 * 10.0 / 2.0 * 4.0;
  check(isNear(volume(aBody.shape()), aExpected, aExpected * 1.0e-3),
        "объём полукруглого тела неверный");

  // 3. JSON-круговорот дуги.
  const QJsonObject aJson = aSketch.toJson();
  QString anError;
  std::unique_ptr<Sketch> aLoaded = Sketch::fromJson(aJson, &anError);
  check(aLoaded != nullptr, "эскиз с дугой не загрузился: " + anError.toStdString());
  if (aLoaded)
  {
    check(aLoaded->arcs().size() == 1, "дуга потерялась в JSON");
    check(aLoaded->closedProfiles().size() == 1, "контур с дугой потерялся в JSON");
  }

  // 4. Коллинеарные точки не создают дугу.
  Sketch aBad(2, "Плохая дуга", xyPlane());
  const Id aP1 = aBad.addPoint(0.0, 0.0);
  const Id aP2 = aBad.addPoint(5.0, 0.0);
  const Id aP3 = aBad.addPoint(10.0, 0.0);
  check(aBad.addArc(aP1, aP2, aP3) == InvalidId,
        "коллинеарные точки создали дугу");

  if (myFailures != 0)
  {
    std::cerr << myFailures << " проверок не пройдено" << std::endl;
    return 1;
  }
  std::cout << "Все проверки дуг пройдены" << std::endl;
  return 0;
}
