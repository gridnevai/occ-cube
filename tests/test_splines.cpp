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

  // 1. Открытый сплайн: геометрия, JSON, отсутствие замкнутого контура.
  {
    Sketch aSketch(1, "Сплайн", xyPlane());
    const Id p1 = aSketch.addPoint(-20, 0);
    const Id p2 = aSketch.addPoint(-5, 15);
    const Id p3 = aSketch.addPoint(10, -10);
    const Id p4 = aSketch.addPoint(25, 5);
    const Id aSpline = aSketch.addSpline({p1, p2, p3, p4});
    check(aSpline != InvalidId, "сплайн не создан");
    {
      TopTools_IndexedMapOfShape anEdges;
      TopExp::MapShapes(aSketch.toShape(), TopAbs_EDGE, anEdges);
      check(anEdges.Extent() >= 1, "форма сплайна не содержит рёбер");
    }
    check(aSketch.closedProfiles().empty(), "открытый сплайн не должен быть контуром");

    const QJsonObject aJson = aSketch.toJson();
    QString anError;
    std::unique_ptr<Sketch> aLoaded = Sketch::fromJson(aJson, &anError);
    check(aLoaded != nullptr, "сплайн не загрузился: " + anError.toStdString());
    if (aLoaded)
    {
      check(aLoaded->splines().size() == 1, "сплайн потерялся в JSON");
      check(aLoaded->splines().front().points.size() == 4,
            "точки сплайна потерялись в JSON");
    }
  }

  // 2. Замкнутый сплайн как контур, выдавливание.
  {
    Document aDocument("Сплайн-контур");
    Sketch& aSketch = aDocument.addSketch("Эскиз", xyPlane());
    const Id p1 = aSketch.addPoint(0, 0);
    const Id p2 = aSketch.addPoint(30, 0);
    const Id p3 = aSketch.addPoint(15, 20);
    const Id aSpline = aSketch.addSpline({p1, p2, p3, p1});
    check(aSpline != InvalidId, "замкнутый сплайн не создан");
    const auto aProfiles = aSketch.closedProfiles();
    check(aProfiles.size() == 1, "замкнутый сплайн не дал контур");
    if (aProfiles.empty())
    {
      return 1;
    }

    Body& aBody = aDocument.addBody("Тело");
    auto aExtrude = FeatureRegistry::instance().create(ExtrudeFeature::kTypeId,
                                                       aDocument.nextId());
    aExtrude->parameters().set("sketchId", static_cast<double>(aSketch.id()));
    aExtrude->parameters().set("profile", aProfiles.front().key);
    aExtrude->parameters().set("distance", 5.0);
    aBody.addFeature(std::move(aExtrude));

    RebuildContext aContext;
    const RebuildResult aResult = aDocument.rebuild(aContext);
    check(aResult.success, "выдавливание сплайна не удалось: " + aResult.error);
    check(volume(aBody.shape()) > 0.0, "объём сплайнового тела не положительный");
  }

  // 3. Открытый сплайн + линия = замкнутый контур.
  {
    Document aDocument("Сплайн + линия");
    Sketch& aSketch = aDocument.addSketch("Эскиз", xyPlane());
    const Id p1 = aSketch.addPoint(-20, 0);
    const Id p2 = aSketch.addPoint(-5, 20);
    const Id p3 = aSketch.addPoint(10, 20);
    const Id p4 = aSketch.addPoint(20, 0);
    const Id aSpline = aSketch.addSpline({p1, p2, p3, p4});
    check(aSpline != InvalidId, "сплайн не создан");
    check(aSketch.addLine(p4, p1) != InvalidId, "замыкающая линия не создана");
    const auto aProfiles = aSketch.closedProfiles();
    check(aProfiles.size() == 1, "сплайн + линия не дали контур");
    if (aProfiles.empty())
    {
      return 1;
    }

    Body& aBody = aDocument.addBody("Тело");
    auto aExtrude = FeatureRegistry::instance().create(ExtrudeFeature::kTypeId,
                                                       aDocument.nextId());
    aExtrude->parameters().set("sketchId", static_cast<double>(aSketch.id()));
    aExtrude->parameters().set("profile", aProfiles.front().key);
    aExtrude->parameters().set("distance", 4.0);
    aBody.addFeature(std::move(aExtrude));

    RebuildContext aContext;
    const RebuildResult aResult = aDocument.rebuild(aContext);
    check(aResult.success, "выдавливание сплайна с линией не удалось: " + aResult.error);
    check(volume(aBody.shape()) > 0.0, "объём сплайнового контура не положительный");
  }

  if (myFailures != 0)
  {
    std::cerr << myFailures << " проверок не пройдено" << std::endl;
    return 1;
  }
  std::cout << "Все проверки сплайнов пройдены" << std::endl;
  return 0;
}
