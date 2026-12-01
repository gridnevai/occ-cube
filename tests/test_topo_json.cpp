#include "core/Body.h"
#include "core/Document.h"
#include "core/FeatureRegistry.h"
#include "core/RebuildContext.h"
#include "core/TopoHistory.h"
#include "core/features/BoxFeature.h"
#include "core/features/FilletFeature.h"

#include <QJsonArray>
#include <QJsonObject>
#include <QTemporaryDir>
#include <TopoDS.hxx>
#include <TopoDS_Edge.hxx>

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

std::string findEdgeName(const occad::TopoNameMap& theNames)
{
  for (const auto& [aName, aShapes] : theNames.entries())
  {
    if (!aShapes.empty() && aShapes.front().ShapeType() == TopAbs_EDGE)
    {
      return aName;
    }
  }
  return {};
}
} // namespace

int main()
{
  using namespace occad;

  Document aDocument("Имена в JSON");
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
  const std::string anEdgeName = findEdgeName(aBody.topoNames());
  check(!anEdgeName.empty(), "у куба нет исторического имени ребра");

  std::vector<TopoDS_Edge> anEdges{
      TopoDS::Edge(aBody.topoNames().first(anEdgeName))};
  auto aFillet = FeatureRegistry::instance().create(FilletFeature::kTypeId,
                                                     aDocument.nextId());
  aFillet->parameters().set("radius", 4.0);
  aFillet->parameters().set("chamfer", false);
  aFillet->parameters().set("edges",
                            FilletFeature::encodeEdges(aBody.topoNames(), aBody.shape(),
                                                       anEdges));
  aBody.addFeature(std::move(aFillet));
  check(aDocument.rebuild(aContext).success, "скругление не построилось");

  const std::size_t aNameCount = aBody.topoNames().entries().size();
  check(aNameCount > 0, "карта имён пуста");
  const std::string aSavedEdgeName = findEdgeName(aBody.topoNames());
  check(!aSavedEdgeName.empty(), "после скругления нет имени ребра");

  const QJsonObject aJson = aDocument.toJson();
  const QJsonObject aBodyJson = aJson.value("bodies").toArray().first().toObject();
  check(!aBodyJson.value("topoNames").toArray().isEmpty(),
        "карта имён не попала в JSON");

  QTemporaryDir aDir;
  check(aDir.isValid(), "нет временного каталога");
  const QString aPath = aDir.filePath(QStringLiteral("names.occcad"));
  QString anError;
  check(aDocument.save(aPath, &anError), "документ не сохранился: "
                                            + anError.toStdString());
  std::unique_ptr<Document> aLoaded = Document::load(aPath, &anError);
  check(aLoaded != nullptr, "документ не загрузился: " + anError.toStdString());
  if (!aLoaded || aLoaded->bodies().empty())
  {
    return 1;
  }

  const Body& aLoadedBody = *aLoaded->bodies().front();
  check(aLoadedBody.topoNames().entries().size() == aNameCount,
        "карта имён не восстановилась из JSON");
  check(aLoadedBody.topoNames().contains(aSavedEdgeName),
        "историческое имя ребра потерялось в JSON");
  check(!aLoadedBody.topoNames().first(aSavedEdgeName).IsNull(),
        "имя из JSON не привязалось к BREP-кэшу");

  RebuildContext aLoadedContext;
  check(aLoaded->rebuild(aLoadedContext).success,
        "загруженный документ не перестроился");
  check(aLoadedBody.topoNames().contains(aSavedEdgeName),
        "имя исчезло после перестроения загруженного документа");
  check(aLoadedBody.topoNames().entries().size() >= aNameCount,
        "карта имён уменьшилась после перестроения");

  if (myFailures != 0)
  {
    std::cerr << myFailures << " проверок не пройдено" << std::endl;
    return 1;
  }
  std::cout << "Все проверки сохранения карты имён в JSON пройдены" << std::endl;
  return 0;
}
