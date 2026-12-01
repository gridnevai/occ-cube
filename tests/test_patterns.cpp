#include "core/Body.h"
#include "core/Document.h"
#include "core/FeatureRegistry.h"
#include "core/RebuildContext.h"
#include "core/TopoHistory.h"
#include "core/features/BoxFeature.h"
#include "core/features/FilletFeature.h"
#include "core/features/PatternFeature.h"

#include <BRepGProp.hxx>
#include <GProp_GProps.hxx>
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
  if (theShape.IsNull())
  {
    return 0.0;
  }
  GProp_GProps aProps;
  BRepGProp::VolumeProperties(theShape, aProps);
  return std::abs(aProps.Mass());
}

int solidCount(const TopoDS_Shape& theShape)
{
  TopTools_IndexedMapOfShape aSolids;
  TopExp::MapShapes(theShape, TopAbs_SOLID, aSolids);
  return aSolids.Extent();
}

occad::Body& addBox(occad::Document& theDocument, const std::string& theName,
                    double theSize, double theX = 0.0, double theY = 0.0,
                    double theZ = 0.0)
{
  occad::Body& aBody = theDocument.addBody(theName);
  auto aBox = occad::FeatureRegistry::instance().create(occad::BoxFeature::kTypeId,
                                                        theDocument.nextId());
  aBox->parameters().set("dx", theSize);
  aBox->parameters().set("dy", theSize);
  aBox->parameters().set("dz", theSize);
  aBox->parameters().set("x", theX - theSize / 2.0);
  aBox->parameters().set("y", theY - theSize / 2.0);
  aBox->parameters().set("z", theZ - theSize / 2.0);
  aBody.addFeature(std::move(aBox));
  return aBody;
}

occad::PatternFeature* addPattern(occad::Document& theDocument, occad::Body& theBody,
                                  const std::string& theMode, int theCount)
{
  auto aFeature = occad::FeatureRegistry::instance().create(
      occad::PatternFeature::kTypeId, theDocument.nextId());
  auto* aPattern = static_cast<occad::PatternFeature*>(aFeature.get());
  aPattern->parameters().set("mode", theMode);
  aPattern->parameters().set("count", static_cast<double>(theCount));
  theBody.addFeature(std::move(aFeature));
  return aPattern;
}
} // namespace

int main()
{
  using namespace occad;

  // 1. Линейный массив из трёх разрозненных кубов.
  Document aDocument("Массивы");
  Body& aLinearBody = addBox(aDocument, "Линейный", 10.0);
  auto* aLinear = addPattern(aDocument, aLinearBody, "linear", 3);
  aLinear->parameters().set("dx", 20.0);
  aLinear->parameters().set("dy", 0.0);
  aLinear->parameters().set("dz", 0.0);
  aLinear->setName("Линейный массив");

  RebuildContext aContext;
  RebuildResult aResult = aDocument.rebuild(aContext);
  check(aResult.success, "линейный массив не построился: " + aResult.error);
  check(isNear(volume(aLinearBody.shape()), 3000.0, 1.0),
        "объём линейного массива не 3000");
  check(solidCount(aLinearBody.shape()) == 3,
        "линейный массив должен содержать 3 солида");
  check(!aLinearBody.topoNames().empty(), "у линейного массива нет имён");
  check(aLinearBody.features().back()->summary().contains(QStringLiteral("Линейный")),
        "сводка линейного массива неверна");

  // 2. Перекрывающиеся экземпляры объединяются в один солид.
  Body& aOverlapBody = addBox(aDocument, "Перекрытие", 10.0);
  auto* anOverlap = addPattern(aDocument, aOverlapBody, "linear", 3);
  anOverlap->parameters().set("dx", 5.0);
  anOverlap->parameters().set("dy", 0.0);
  anOverlap->parameters().set("dz", 0.0);
  aResult = aDocument.rebuild(aContext);
  check(aResult.success, "перекрывающийся массив не построился: " + aResult.error);
  check(isNear(volume(aOverlapBody.shape()), 2000.0, 1.0),
        "объём перекрывающегося массива не 2000");
  check(solidCount(aOverlapBody.shape()) == 1,
        "перекрывающийся массив должен дать один солид");

  // 3. Круговой массив вокруг оси Z.
  Body& aCircularBody = addBox(aDocument, "Круговой", 10.0, 20.0, 0.0, 0.0);
  auto* aCircular = addPattern(aDocument, aCircularBody, "circular", 4);
  aCircular->parameters().set("angle", 360.0);
  aCircular->parameters().set("axis", std::string("z"));
  aCircular->parameters().set("centerX", 0.0);
  aCircular->parameters().set("centerY", 0.0);
  aCircular->parameters().set("centerZ", 0.0);
  aCircular->setName("Круговой массив");

  aResult = aDocument.rebuild(aContext);
  check(aResult.success, "круговой массив не построился: " + aResult.error);
  check(isNear(volume(aCircularBody.shape()), 4000.0, 1.0),
        "объём кругового массива не 4000");
  check(solidCount(aCircularBody.shape()) == 4,
        "круговой массив должен содержать 4 солида");
  check(aCircularBody.features().back()->summary().contains(QStringLiteral("Круговой")),
        "сводка кругового массива неверна");

  // 4. Скругление после массива работает для compound из нескольких тел.
  {
    auto aFillet = occad::FeatureRegistry::instance().create(
        occad::FilletFeature::kTypeId, aDocument.nextId());
    aFillet->parameters().set("radius", 1.0);
    aFillet->parameters().set("chamfer", false);
    aLinearBody.addFeature(std::move(aFillet));
    aResult = aDocument.rebuild(aContext);
    check(aResult.success, "скругление после массива не удалось: " + aResult.error);
    check(volume(aLinearBody.shape()) < 3000.0,
          "скругление после массива не уменьшило объём");
  }

  // 5. JSON-круговорот сохраняет массив и его параметры.
  const double aLinearVolumeBeforeSave = volume(aLinearBody.shape());
  const QJsonObject aJson = aDocument.toJson();
  QString anError;
  std::unique_ptr<Document> aLoaded = Document::fromJson(aJson, &anError);
  check(aLoaded != nullptr, "документ с массивами не загрузился: "
                               + anError.toStdString());
  if (aLoaded)
  {
    RebuildContext aLoadedContext;
    const RebuildResult aLoadedResult = aLoaded->rebuild(aLoadedContext);
    check(aLoadedResult.success,
          "после загрузки массивы не построились: " + aLoadedResult.error);
    if (aLoadedResult.success)
    {
      check(isNear(volume(aLoaded->bodies().front()->shape()),
                 aLinearVolumeBeforeSave, 1.0),
            "объём линейного массива после загрузки неверен");
      const Body* aLoadedCircular =
          aLoaded->body(aLoaded->bodies().back()->id());
      check(aLoadedCircular == nullptr
                || isNear(volume(aLoadedCircular->shape()), 4000.0, 1.0),
            "объём кругового массива после загрузки неверен");
    }
  }

  if (myFailures != 0)
  {
    std::cerr << myFailures << " проверок не пройдено" << std::endl;
    return 1;
  }
  std::cout << "Все проверки массивов пройдены" << std::endl;
  return 0;
}
