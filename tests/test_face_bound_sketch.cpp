#include "core/Body.h"
#include "core/Document.h"
#include "core/FeatureRegistry.h"
#include "core/RebuildContext.h"
#include "core/Sketch.h"
#include "core/SketchPlane.h"
#include "core/TopoNaming.h"
#include "core/features/BoxFeature.h"
#include "core/features/ExtrudeFeature.h"

#include <BRepAdaptor_Surface.hxx>
#include <BRepBndLib.hxx>
#include <Bnd_Box.hxx>
#include <GeomAbs_SurfaceType.hxx>
#include <QJsonObject>
#include <TopExp.hxx>
#include <TopTools_IndexedMapOfShape.hxx>
#include <TopoDS.hxx>
#include <TopoDS_Face.hxx>

#include <cmath>
#include <iostream>
#include <memory>
#include <optional>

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

bool isNear(double theA, double theB, double theTolerance = 1.0e-6)
{
  return std::abs(theA - theB) <= theTolerance;
}

std::optional<TopoDS_Face> findTopFace(const TopoDS_Shape& theShape)
{
  TopTools_IndexedMapOfShape aFaces;
  TopExp::MapShapes(theShape, TopAbs_FACE, aFaces);
  for (Standard_Integer i = 1; i <= aFaces.Extent(); ++i)
  {
    const TopoDS_Face aFace = TopoDS::Face(aFaces(i));
    BRepAdaptor_Surface aSurface(aFace);
    if (aSurface.GetType() != GeomAbs_Plane)
    {
      continue;
    }
    gp_Dir aNormal = aSurface.Plane().Axis().Direction();
    if (aFace.Orientation() == TopAbs_REVERSED)
    {
      aNormal.Reverse();
    }
    if (isNear(aNormal.Z(), 1.0))
    {
      return aFace;
    }
  }
  return std::nullopt;
}
} // namespace

int main()
{
  using namespace occad;

  Document aDocument("Эскиз на грани");
  Body& aBody = aDocument.addBody("Куб");
  auto aBox = FeatureRegistry::instance().create(BoxFeature::kTypeId,
                                                 aDocument.nextId());
  aBox->parameters().set("dx", 80.0);
  aBox->parameters().set("dy", 80.0);
  aBox->parameters().set("dz", 80.0);
  aBox->parameters().set("x", -40.0);
  aBox->parameters().set("y", -40.0);
  aBox->parameters().set("z", -40.0);
  aBody.addFeature(std::move(aBox));

  RebuildContext aContext;
  check(aDocument.rebuild(aContext).success, "куб не построился");

  const auto aTopFace = findTopFace(aBody.shape());
  check(aTopFace.has_value(), "верхняя грань куба не найдена");
  if (!aTopFace)
  {
    return 1;
  }
  const std::string aFaceName = aBody.topoNames().nameOf(*aTopFace);
  check(!aFaceName.empty(), "у верхней грани нет исторического имени");
  const QString aFallback = TopoNaming::describe(aBody.shape(), *aTopFace);

  QString anError;
  const auto aPlane = sketchPlaneFromFace(*aTopFace, &anError);
  check(aPlane.has_value(), "плоскость верхней грани не построилась: "
                                + anError.toStdString());
  if (!aPlane)
  {
    return 1;
  }

  Sketch& aSketch = aDocument.addSketch("Эскиз на верхней грани", *aPlane);
  aDocument.bindSketchToFace(aSketch.id(), aBody.id(), aFaceName,
                             aFallback.toStdString());
  Id aLinkedBody = InvalidId;
  TopoName aLinkedName;
  check(aDocument.ocafLinks().reference("sketch:" + std::to_string(aSketch.id()),
                                        aLinkedBody, aLinkedName),
        "ссылка на грань не попала в OCAF");
  check(aLinkedBody == aBody.id() && aLinkedName == aFaceName,
        "OCAF-ссылка содержит неверные данные");
  const Id aPoint = aSketch.addPoint(0.0, 0.0);
  check(aPoint != InvalidId, "точка эскиза не добавилась");
  check(isNear(aSketch.to3d(gp_Pnt2d(0.0, 0.0)).Z(), 40.0),
        "начальная плоскость эскиза не на z=40");

  // Увеличиваем высоту куба: верхняя грань должна переехать на z=80.
  aBody.features().front()->parameters().set("dz", 120.0);
  const RebuildResult aChanged = aDocument.rebuild(aContext);
  check(aChanged.success, "перестроение после изменения высоты не удалось: "
                              + aChanged.error);
  check(aSketch.hasFaceBinding(), "привязка эскиза к грани потерялась");
  check(aSketch.faceBodyId() == aBody.id(), "привязка указывает не на то тело");
  check(isNear(aSketch.plane().Location().Z(), 80.0),
        "плоскость эскиза не переехала вместе с гранью");
  check(isNear(aSketch.to3d(gp_Pnt2d(0.0, 0.0)).Z(), 80.0),
        "3D-точка эскиза не переехала вместе с гранью");

  // Цепочка: эскиз на грани источника → выдавливание в другом теле.
  {
    Document aChain("Цепочка");
    Body& aSource = aChain.addBody("Источник");
    auto aSourceBox = FeatureRegistry::instance().create(BoxFeature::kTypeId,
                                                          aChain.nextId());
    aSourceBox->parameters().set("dx", 80.0);
    aSourceBox->parameters().set("dy", 80.0);
    aSourceBox->parameters().set("dz", 80.0);
    aSourceBox->parameters().set("x", -40.0);
    aSourceBox->parameters().set("y", -40.0);
    aSourceBox->parameters().set("z", -40.0);
    aSource.addFeature(std::move(aSourceBox));

    RebuildContext aChainContext;
    check(aChain.rebuild(aChainContext).success, "источник не построился");
    const auto aChainTop = findTopFace(aSource.shape());
    check(aChainTop.has_value(), "верхняя грань источника не найдена");
    if (aChainTop)
    {
      const auto aChainPlane = sketchPlaneFromFace(*aChainTop, &anError);
      check(aChainPlane.has_value(), "плоскость источника не построилась");
      if (aChainPlane)
      {
        Sketch& aChainSketch = aChain.addSketch("Верх", *aChainPlane);
        aChainSketch.bindToFace(aSource.id(), aSource.topoNames().nameOf(*aChainTop),
                                TopoNaming::describe(aSource.shape(), *aChainTop).toStdString());
        aChainSketch.addRectangle(-10.0, -10.0, 10.0, 10.0);
        aChainSketch.solve();
        const auto aProfiles = aChainSketch.closedProfiles();
        check(!aProfiles.empty(), "контур на грани не найден");
        if (!aProfiles.empty())
        {
          Body& aTarget = aChain.addBody("Цель");
          auto aTargetExtrude = FeatureRegistry::instance().create(
              ExtrudeFeature::kTypeId, aChain.nextId());
          aTargetExtrude->parameters().set("sketchId",
                                           static_cast<double>(aChainSketch.id()));
          aTargetExtrude->parameters().set("profile", aProfiles.front().key);
          aTargetExtrude->parameters().set("distance", 10.0);
          aTargetExtrude->parameters().set("operation", std::string("new"));
          aTarget.addFeature(std::move(aTargetExtrude));

          check(aChain.rebuild(aChainContext).success, "цепочка не построилась");
          Bnd_Box aTargetBox;
          BRepBndLib::Add(aTarget.shape(), aTargetBox);
          double x1 = 0.0, y1 = 0.0, z1 = 0.0, x2 = 0.0, y2 = 0.0, z2 = 0.0;
          aTargetBox.Get(x1, y1, z1, x2, y2, z2);
          check(isNear(z1, 40.0), "выдавливание построено не на верхней грани");

          aSource.features().front()->parameters().set("dz", 120.0);
          check(aChain.rebuild(aChainContext).success,
                "цепочка не перестроилась после изменения источника");
          Bnd_Box aMovedBox;
          BRepBndLib::Add(aTarget.shape(), aMovedBox);
          aMovedBox.Get(x1, y1, z1, x2, y2, z2);
          check(isNear(z1, 80.0),
                "выдавливание не переехало вместе с гранью источника");
        }
      }
    }
  }

  // JSON-круговорот сохраняет привязку и обновлённую плоскость.
  const QJsonObject aJson = aDocument.toJson();
  std::unique_ptr<Document> aLoaded = Document::fromJson(aJson, &anError);
  check(aLoaded != nullptr, "документ с привязанным эскизом не загрузился: "
                                + anError.toStdString());
  if (aLoaded && !aLoaded->sketches().empty())
  {
    const Sketch& aLoadedSketch = *aLoaded->sketches().front();
    check(aLoadedSketch.hasFaceBinding(), "привязка к грани потерялась в JSON");
    check(aLoadedSketch.faceBodyId() == aBody.id(),
          "идентификатор тела в привязке потерялся");
    check(aLoadedSketch.faceName() == aFaceName,
          "имя грани в привязке потерялось");
    Id aLoadedLinkedBody = InvalidId;
    TopoName aLoadedLinkedName;
    check(aLoaded->ocafLinks().reference(
              "sketch:" + std::to_string(aLoadedSketch.id()), aLoadedLinkedBody,
              aLoadedLinkedName),
          "OCAF-ссылка на грань потерялась в JSON");
    check(aLoadedLinkedBody == aBody.id() && aLoadedLinkedName == aFaceName,
          "OCAF-ссылка после загрузки содержит неверные данные");
    check(isNear(aLoadedSketch.plane().Location().Z(), 80.0),
          "плоскость привязанного эскиза потерялась в JSON");
  }

  if (myFailures != 0)
  {
    std::cerr << myFailures << " проверок не пройдено" << std::endl;
    return 1;
  }
  std::cout << "Все проверки привязки эскиза к грани пройдены" << std::endl;
  return 0;
}
