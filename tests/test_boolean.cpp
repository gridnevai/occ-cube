#include "core/Body.h"
#include "core/Document.h"
#include "core/FeatureRegistry.h"
#include "core/Parameters.h"
#include "core/RebuildContext.h"
#include "core/features/BooleanFeature.h"
#include "core/features/BoxFeature.h"
#include "core/features/FilletFeature.h"

#include <BRepGProp.hxx>
#include <GProp_GProps.hxx>
#include <QJsonObject>

#include <cmath>
#include <iostream>
#include <memory>
#include <string>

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

occad::Body& addBox(occad::Document& theDocument, const std::string& theName,
                    double theSize, double theCenterX = 0.0)
{
  occad::Body& aBody = theDocument.addBody(theName);
  auto aBox = occad::FeatureRegistry::instance().create(occad::BoxFeature::kTypeId,
                                                        theDocument.nextId());
  aBox->parameters().set("dx", theSize);
  aBox->parameters().set("dy", theSize);
  aBox->parameters().set("dz", theSize);
  aBox->parameters().set("x", theCenterX - theSize / 2.0);
  aBox->parameters().set("y", -theSize / 2.0);
  aBox->parameters().set("z", -theSize / 2.0);
  aBody.addFeature(std::move(aBox));
  return aBody;
}
} // namespace

int main()
{
  using namespace occad;

  // 1. Два перекрывающихся куба: объединение, вычитание, пересечение.
  Document aDocument("Булевы операции");
  Body& aBodyA = addBox(aDocument, "A", 40.0, 0.0);
  Body& aBodyB = addBox(aDocument, "B", 40.0, 20.0);
  Body& aResult = aDocument.addBody("Результат");

  auto aBoolean = FeatureRegistry::instance().create(BooleanFeature::kTypeId,
                                                     aDocument.nextId());
  check(aBoolean != nullptr, "реестр не создал BooleanFeature");
  if (!aBoolean)
  {
    return 1;
  }
  aBoolean->parameters().set("bodyA", static_cast<double>(aBodyA.id()));
  aBoolean->parameters().set("bodyB", static_cast<double>(aBodyB.id()));
  aBoolean->parameters().set("operation", std::string("fuse"));
  aResult.addFeature(std::move(aBoolean));

  RebuildContext aContext;
  RebuildResult aRebuild = aDocument.rebuild(aContext);
  check(aRebuild.success, "объединение не построилось: " + aRebuild.error);
  check(isNear(volume(aResult.shape()), 96000.0, 1.0e-3), "объём объединения не 96000");
  check(isNear(volume(aBodyA.shape()), 64000.0, 1.0e-3),
        "исходное тело A изменилось после объединения");
  check(isNear(volume(aBodyB.shape()), 64000.0, 1.0e-3),
        "исходное тело B изменилось после объединения");

  Feature* aBooleanFeature = aResult.features().front().get();
  aBooleanFeature->parameters().set("operation", std::string("cut"));
  aRebuild = aDocument.rebuild(aContext);
  check(aRebuild.success, "вычитание не построилось: " + aRebuild.error);
  check(isNear(volume(aResult.shape()), 32000.0, 1.0e-3), "объём вычитания не 32000");

  aBooleanFeature->parameters().set("operation", std::string("common"));
  aRebuild = aDocument.rebuild(aContext);
  check(aRebuild.success, "пересечение не построилось: " + aRebuild.error);
  check(isNear(volume(aResult.shape()), 32000.0, 1.0e-3), "объём пересечения не 32000");

  // 2. JSON-круговорот документа с булевой операцией и видимостью тел.
  aBooleanFeature->parameters().set("operation", std::string("fuse"));
  aDocument.rebuild(aContext);
  aBodyB.setVisible(false);
  const QJsonObject aJson = aDocument.toJson();
  QString anError;
  std::unique_ptr<Document> aLoaded = Document::fromJson(aJson, &anError);
  check(aLoaded != nullptr, "документ с булевой операцией не загрузился: "
                                + anError.toStdString());
  if (aLoaded)
  {
    RebuildContext aLoadedContext;
    const RebuildResult aLoadedRebuild = aLoaded->rebuild(aLoadedContext);
    check(aLoadedRebuild.success,
          "загруженный документ не перестроился: " + aLoadedRebuild.error);
    const Body* aLoadedResult = nullptr;
    for (const auto& aBody : aLoaded->bodies())
    {
      if (aBody->id() == aResult.id())
      {
        aLoadedResult = aBody.get();
      }
    }
    check(aLoadedResult != nullptr, "результирующее тело потерялось в JSON");
    if (aLoadedResult)
    {
      check(isNear(volume(aLoadedResult->shape()), 96000.0, 1.0e-3),
            "объём объединения после JSON не 96000");
    }
    const Body* aLoadedB = aLoaded->body(aBodyB.id());
    check(aLoadedB != nullptr, "тело B потерялось в JSON");
    if (aLoadedB)
    {
      check(!aLoadedB->isVisible(), "видимость тела B не сохранилась");
    }
  }

  // 3. Скругление всех рёбер куба.
  Document aFilletDocument("Скругление");
  Body& aFilletBody = addBox(aFilletDocument, "Куб", 80.0);
  auto aFillet = FeatureRegistry::instance().create(FilletFeature::kTypeId,
                                                    aFilletDocument.nextId());
  check(aFillet != nullptr, "реестр не создал FilletFeature");
  aFillet->parameters().set("radius", 5.0);
  aFillet->parameters().set("chamfer", false);
  aFilletBody.addFeature(std::move(aFillet));

  RebuildContext aFilletContext;
  const RebuildResult aFilletResult = aFilletDocument.rebuild(aFilletContext);
  check(aFilletResult.success, "скругление не построилось: " + aFilletResult.error);
  const double aFilletVolume = volume(aFilletBody.shape());
  check(aFilletVolume > 0.8 * 512000.0, "объём после скругления слишком мал");
  check(aFilletVolume < 512000.0, "скругление не уменьшило объём куба");

  // 4. Фаска всех рёбер куба.
  Document aChamferDocument("Фаска");
  Body& aChamferBody = addBox(aChamferDocument, "Куб", 80.0);
  auto aChamfer = FeatureRegistry::instance().create(FilletFeature::kTypeId,
                                                     aChamferDocument.nextId());
  aChamfer->parameters().set("radius", 5.0);
  aChamfer->parameters().set("chamfer", true);
  aChamferBody.addFeature(std::move(aChamfer));

  RebuildContext aChamferContext;
  const RebuildResult aChamferResult = aChamferDocument.rebuild(aChamferContext);
  check(aChamferResult.success, "фаска не построилась: " + aChamferResult.error);
  const double aChamferVolume = volume(aChamferBody.shape());
  check(aChamferVolume > 0.8 * 512000.0, "объём после фаски слишком мал");
  check(aChamferVolume < 512000.0, "фаска не уменьшила объём куба");

  if (myFailures != 0)
  {
    std::cerr << myFailures << " проверок не пройдено" << std::endl;
    return 1;
  }
  std::cout << "Все проверки булевых операций и скруглений пройдены" << std::endl;
  return 0;
}
