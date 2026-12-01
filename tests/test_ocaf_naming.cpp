#include "core/Body.h"
#include "core/Document.h"
#include "core/FeatureRegistry.h"
#include "core/OcafHistory.h"
#include "core/RebuildContext.h"
#include "core/TopoHistory.h"
#include "core/features/BoxFeature.h"
#include "core/features/FilletFeature.h"

#include <TopoDS.hxx>
#include <QTemporaryDir>
#include <QFile>
#include <TopoDS_Edge.hxx>

#include <iostream>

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

  Document aDocument("OCAF");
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
  check(!aBody.ocafHistory().isEmpty(), "OCAF-история имён пуста");

  const std::string anEdgeName = findEdgeName(aBody.topoNames());
  check(!anEdgeName.empty(), "нет имени ребра");
  TopoDS_Shape anOcafEdge = aBody.ocafHistory().resolve(anEdgeName);
  check(!anOcafEdge.IsNull(), "OCAF не разрешил имя ребра");
  check(anOcafEdge.ShapeType() == TopAbs_EDGE, "OCAF вернул не ребро");
  check(anOcafEdge.IsSame(aBody.topoNames().first(anEdgeName)),
        "OCAF и карта имён вернули разные рёбра");

  std::vector<TopoDS_Edge> anEdges{TopoDS::Edge(anOcafEdge)};
  auto aFillet = FeatureRegistry::instance().create(FilletFeature::kTypeId,
                                                     aDocument.nextId());
  aFillet->parameters().set("radius", 4.0);
  aFillet->parameters().set("chamfer", false);
  aFillet->parameters().set("edges",
                            FilletFeature::encodeEdges(aBody.topoNames(), aBody.shape(),
                                                       anEdges));
  aBody.addFeature(std::move(aFillet));
  check(aDocument.rebuild(aContext).success, "скругление не построилось");

  const std::string aSurvivor = findEdgeName(aBody.topoNames());
  check(!aSurvivor.empty(), "после скругления нет имени ребра");
  check(!aBody.ocafHistory().resolve(aSurvivor).IsNull(),
        "OCAF потерял имя после скругления");

  aBody.features().front()->parameters().set("dx", 120.0);
  aBody.features().front()->parameters().set("dy", 120.0);
  aBody.features().front()->parameters().set("dz", 120.0);
  check(aDocument.rebuild(aContext).success, "куб 120 не построился");
  const TopoDS_Shape aChanged = aBody.resolveTopoName(aSurvivor);
  check(!aChanged.IsNull(), "resolveTopoName потерял имя после изменения размеров");
  check(aChanged.ShapeType() == TopAbs_EDGE, "resolveTopoName вернул не ребро");

  QString anOcafError;
  const QString anOcafText = aBody.ocafBase64(&anOcafError);
  check(!anOcafText.isEmpty(), "OCAF-документ не сериализовался: "
                                   + anOcafError.toStdString());
  OcafHistory aRestored;
  check(aRestored.fromBase64(anOcafText, aBody.id(), &anOcafError),
        "OCAF-документ не загрузился: " + anOcafError.toStdString());
  check(!aRestored.resolve(aSurvivor).IsNull(),
        "загруженный OCAF не разрешил имя ребра");

  QTemporaryDir aDir;
  check(aDir.isValid(), "нет временного каталога");
  const QString aPath = aDir.filePath(QStringLiteral("ocaf.occcad"));
  check(aDocument.save(aPath, &anOcafError), "документ с OCAF не сохранился: "
                                                + anOcafError.toStdString());
  std::unique_ptr<Document> aLoaded = Document::load(aPath, &anOcafError);
  check(aLoaded != nullptr, "документ с OCAF не загрузился: "
                                + anOcafError.toStdString());
  if (aLoaded && !aLoaded->bodies().empty())
  {
    const Body& aLoadedBody = *aLoaded->bodies().front();
    check(!aLoadedBody.ocafHistory().resolve(aSurvivor).IsNull(),
          "OCAF-имя не восстановилось сразу после загрузки");
    RebuildContext aLoadedContext;
    check(aLoaded->rebuild(aLoadedContext).success,
          "загруженный OCAF-документ не перестроился");
    check(!aLoadedBody.ocafHistory().resolve(aSurvivor).IsNull(),
          "OCAF-имя потерялось после перестроения загруженного документа");
  }

  if (myFailures != 0)
  {
    std::cerr << myFailures << " проверок не пройдено" << std::endl;
    return 1;
  }
  std::cout << "Все проверки OCAF/TNaming пройдены" << std::endl;
  return 0;
}
