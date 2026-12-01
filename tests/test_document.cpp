#include "core/Body.h"
#include "core/Document.h"
#include "core/FeatureRegistry.h"
#include "core/RebuildContext.h"
#include "core/features/BoxFeature.h"

#include <BRepBndLib.hxx>
#include <Bnd_Box.hxx>
#include <QJsonArray>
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

bool sameSize(const TopoDS_Shape& theShape, double theExpected)
{
  if (theShape.IsNull())
  {
    return false;
  }
  Bnd_Box aBox;
  BRepBndLib::Add(theShape, aBox);
  if (aBox.IsVoid())
  {
    return false;
  }
  double aXmin = 0.0, aYmin = 0.0, aZmin = 0.0;
  double aXmax = 0.0, aYmax = 0.0, aZmax = 0.0;
  aBox.Get(aXmin, aYmin, aZmin, aXmax, aYmax, aZmax);
  return std::abs((aXmax - aXmin) - theExpected) < 1.0e-6
         && std::abs((aYmax - aYmin) - theExpected) < 1.0e-6
         && std::abs((aZmax - aZmin) - theExpected) < 1.0e-6;
}
} // namespace

int main()
{
  using namespace occad;

  // 1. Документ с коробкой строится и даёт куб 80 × 80 × 80.
  Document aDocument("Тест");
  Body& aBody = aDocument.addBody("Деталь 1");
  auto aBox = FeatureRegistry::instance().create(BoxFeature::kTypeId, aDocument.nextId());
  check(aBox != nullptr, "реестр не создал BoxFeature");
  if (!aBox)
  {
    return 1;
  }
  check(aBox->summary() == QString::fromUtf8("80 × 80 × 80 мм"), "неверная подпись параметров");
  aBody.addFeature(std::move(aBox));

  RebuildContext aContext;
  RebuildResult aResult = aDocument.rebuild(aContext);
  check(aResult.success, "перестроение не удалось: " + aResult.error);
  check(aBody.isValid(), "тело помечено невалидным");
  check(sameSize(aBody.shape(), 80.0), "размер построенного куба не 80 мм");

  // 2. Сериализация в JSON и обратно.
  const QJsonObject aJson = aDocument.toJson();
  check(aJson.value("format").toString() == QStringLiteral("occcad"), "неверный format");
  check(aJson.value("version").toInt() == Document::kFormatVersion, "неверная version");
  check(aJson.value("bodies").toArray().size() == 1, "неверное число тел в JSON");

  QString anError;
  std::unique_ptr<Document> aLoaded = Document::fromJson(aJson, &anError);
  check(aLoaded != nullptr, "загрузка из JSON не удалась: " + anError.toStdString());
  if (aLoaded)
  {
    check(aLoaded->bodies().size() == 1, "после загрузки неверное число тел");
    check(aLoaded->featureCount() == 1, "после загрузки неверное число операций");
    RebuildResult aLoadedResult = aLoaded->rebuild(aContext);
    check(aLoadedResult.success, "перестроение загруженного документа: " + aLoadedResult.error);
    check(sameSize(aLoaded->bodies().front()->shape(), 80.0),
          "размер куба после JSON-круга не 80 мм");
  }

  // 3. Ошибочные параметры не должны ронять приложение.
  Document aBadDocument("Плохой");
  Body& aBadBody = aBadDocument.addBody("Деталь");
  auto aBadBox = FeatureRegistry::instance().create(BoxFeature::kTypeId, aBadDocument.nextId());
  aBadBox->parameters().set("dx", 0.0);
  aBadBody.addFeature(std::move(aBadBox));
  const RebuildResult aBadResult = aBadDocument.rebuild(aContext);
  check(!aBadResult.success, "коробка нулевого размера не должна строиться");
  check(!aBadResult.error.empty(), "нет текста ошибки для нулевой коробки");

  // 4. Неизвестный тип фичи.
  const QJsonObject aBogus = QJsonObject{
      {"id", 1.0}, {"type", "does-not-exist"}, {"parameters", QJsonObject{}}};
  check(FeatureRegistry::instance().create(aBogus) == nullptr,
        "неизвестный тип фичи должен возвращать nullptr");

  if (myFailures != 0)
  {
    std::cerr << myFailures << " проверок не пройдено" << std::endl;
    return 1;
  }
  std::cout << "Все проверки ядра пройдены" << std::endl;
  return 0;
}
