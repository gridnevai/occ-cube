#include "core/Body.h"
#include "core/Document.h"
#include "core/FeatureRegistry.h"
#include "core/RebuildContext.h"
#include "core/features/BoxFeature.h"
#include "core/features/FilletFeature.h"

#include <BRepGProp.hxx>
#include <GProp_GProps.hxx>
#include <QFile>
#include <QTemporaryDir>
#include <TopExp.hxx>
#include <TopTools_IndexedMapOfShape.hxx>
#include <TopoDS.hxx>
#include <TopoDS_Edge.hxx>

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

occad::Body& addBox(occad::Document& theDocument, const std::string& theName)
{
  occad::Body& aBody = theDocument.addBody(theName);
  auto aBox = occad::FeatureRegistry::instance().create(occad::BoxFeature::kTypeId,
                                                        theDocument.nextId());
  aBox->parameters().set("dx", 80.0);
  aBox->parameters().set("dy", 80.0);
  aBox->parameters().set("dz", 80.0);
  aBox->parameters().set("x", -40.0);
  aBox->parameters().set("y", -40.0);
  aBox->parameters().set("z", -40.0);
  aBody.addFeature(std::move(aBox));
  return aBody;
}
} // namespace

int main()
{
  using namespace occad;

  Document aDocument("Рёбра");
  Body& aBox = addBox(aDocument, "Куб");
  RebuildContext aContext;
  check(aDocument.rebuild(aContext).success, "исходный куб не построился");

  TopTools_IndexedMapOfShape anEdges;
  TopExp::MapShapes(aBox.shape(), TopAbs_EDGE, anEdges);
  check(anEdges.Extent() == 12, "у куба не 12 рёбер");
  if (anEdges.Extent() == 0)
  {
    return 1;
  }

  std::vector<TopoDS_Edge> aSelected{TopoDS::Edge(anEdges(1))};
  const std::string aEncoded = FilletFeature::encodeEdges(aBox.shape(), aSelected);
  check(!aEncoded.empty(), "подпись ребра пустая");

  const auto aMatched = FilletFeature::matchEdges(aBox.shape(), aEncoded);
  check(aMatched.size() == 1, "ребро не сопоставилось с телом");

  auto aFillet = FeatureRegistry::instance().create(FilletFeature::kTypeId,
                                                     aDocument.nextId());
  aFillet->parameters().set("radius", 4.0);
  aFillet->parameters().set("chamfer", false);
  aFillet->parameters().set("edges", aEncoded);
  aBox.addFeature(std::move(aFillet));

  const RebuildResult aResult = aDocument.rebuild(aContext);
  check(aResult.success, "скругление одного ребра не удалось: " + aResult.error);
  const double aOneEdgeVolume = volume(aBox.shape());
  check(aOneEdgeVolume < 512000.0, "скругление ребра не уменьшило объём");
  check(aOneEdgeVolume > 0.9 * 512000.0, "скругление одного ребра убрало слишком много");

  // Все рёбра должны убрать больше объёма, чем одно.
  Body& aFullBox = addBox(aDocument, "Куб 2");
  auto aFullFillet = FeatureRegistry::instance().create(FilletFeature::kTypeId,
                                                         aDocument.nextId());
  aFullFillet->parameters().set("radius", 4.0);
  aFullFillet->parameters().set("chamfer", false);
  aFullBox.addFeature(std::move(aFullFillet));
  const RebuildResult aFullResult = aDocument.rebuild(aContext);
  check(aFullResult.success, "скругление всех рёбер не удалось: " + aFullResult.error);
  check(volume(aFullBox.shape()) < aOneEdgeVolume,
        "скругление всех рёбер должно убирать больше объёма");

  // Фаска одного выбранного ребра.
  Body& aChamferBox = addBox(aDocument, "Куб 3");
  auto aChamfer = FeatureRegistry::instance().create(FilletFeature::kTypeId,
                                                      aDocument.nextId());
  aChamfer->parameters().set("radius", 4.0);
  aChamfer->parameters().set("chamfer", true);
  aChamfer->parameters().set("edges", aEncoded);
  aChamferBox.addFeature(std::move(aChamfer));
  const RebuildResult aChamferResult = aDocument.rebuild(aContext);
  check(aChamferResult.success, "фаска одного ребра не удалась: " + aChamferResult.error);
  check(volume(aChamferBox.shape()) < 512000.0,
        "фаска ребра не уменьшила объём");

  // Сохранение/загрузка сохраняет привязку к ребру.
  QTemporaryDir aDirectory;
  check(aDirectory.isValid(), "временный каталог не создан");
  const QString aPath = aDirectory.filePath(QStringLiteral("edges.occcad"));
  QString anError;
  check(aDocument.save(aPath, &anError), "документ не сохранился: " + anError.toStdString());
  std::unique_ptr<Document> aLoaded = Document::load(aPath, &anError);
  check(aLoaded != nullptr, "документ не загрузился: " + anError.toStdString());
  if (aLoaded)
  {
    RebuildContext aLoadedContext;
    const RebuildResult aLoadedResult = aLoaded->rebuild(aLoadedContext);
    check(aLoadedResult.success,
          "после загрузки скругление ребра не построилось: " + aLoadedResult.error);
    const Body* aLoadedBox = aLoaded->body(aBox.id());
    check(aLoadedBox != nullptr, "тело с выбранным ребром потерялось");
    if (aLoadedBox)
    {
      check(isNear(volume(aLoadedBox->shape()), aOneEdgeVolume, 1.0e-3),
            "объём после загрузки не совпадает");
    }
  }

  // Неверная подпись ребра должна давать ошибку, а не падение.
  Body& aBadBox = addBox(aDocument, "Куб 4");
  auto aBadFillet = FeatureRegistry::instance().create(FilletFeature::kTypeId,
                                                       aDocument.nextId());
  aBadFillet->parameters().set("radius", 4.0);
  aBadFillet->parameters().set("edges", std::string("0,0,0;1,1,1;2,2,2;3"));
  aBadBox.addFeature(std::move(aBadFillet));
  const RebuildResult aBadResult = aDocument.rebuild(aContext);
  check(!aBadResult.success, "неверная подпись ребра не вызвала ошибку");

  if (myFailures != 0)
  {
    std::cerr << myFailures << " проверок не пройдено" << std::endl;
    return 1;
  }
  std::cout << "Все проверки скругления выбранных рёбер пройдены" << std::endl;
  return 0;
}
