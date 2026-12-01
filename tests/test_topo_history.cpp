#include "core/Body.h"
#include "core/Document.h"
#include "core/FeatureRegistry.h"
#include "core/RebuildContext.h"
#include "core/TopoHistory.h"
#include "core/TopoNaming.h"
#include "core/features/BooleanFeature.h"
#include "core/features/BoxFeature.h"
#include "core/features/FilletFeature.h"
#include "core/features/ImportedFeature.h"

#include <BRepPrimAPI_MakeCylinder.hxx>
#include <BRep_Tool.hxx>
#include <BRepGProp.hxx>
#include <GProp_GProps.hxx>
#include <TopExp.hxx>
#include <TopExp_Explorer.hxx>
#include <TopTools_IndexedMapOfShape.hxx>
#include <TopoDS.hxx>
#include <TopoDS_Edge.hxx>

#include <cmath>
#include <iostream>
#include <string>
#include <vector>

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
  if (theShape.IsNull())
  {
    return 0.0;
  }
  GProp_GProps aProps;
  BRepGProp::VolumeProperties(theShape, aProps);
  return aProps.Mass();
}

occad::Body& addBox(occad::Document& theDocument, const std::string& theName,
                    double theSize)
{
  occad::Body& aBody = theDocument.addBody(theName);
  auto aBox = occad::FeatureRegistry::instance().create(occad::BoxFeature::kTypeId,
                                                        theDocument.nextId());
  aBox->parameters().set("dx", theSize);
  aBox->parameters().set("dy", theSize);
  aBox->parameters().set("dz", theSize);
  aBox->parameters().set("x", -theSize / 2.0);
  aBox->parameters().set("y", -theSize / 2.0);
  aBox->parameters().set("z", -theSize / 2.0);
  aBody.addFeature(std::move(aBox));
  return aBody;
}

occad::Body& addCylinder(occad::Document& theDocument, const std::string& theName)
{
  occad::Body& aBody = theDocument.addBody(theName);
  auto anImport = occad::FeatureRegistry::instance().create(
      occad::ImportedFeature::kTypeId, theDocument.nextId());
  anImport->parameters().set("bodyId", static_cast<double>(aBody.id()));
  anImport->parameters().set("format", std::string("brep"));
  aBody.addFeature(std::move(anImport));
  aBody.setCachedShape(
      BRepPrimAPI_MakeCylinder(gp_Ax2(gp_Pnt(0.0, 0.0, -60.0),
                                      gp_Dir(0.0, 0.0, 1.0)),
                               10.0, 120.0)
          .Shape());
  return aBody;
}

std::string findName(const occad::TopoNameMap& theNames, char theType,
                     const std::string& thePrefix)
{
  for (const auto& [aName, aShapes] : theNames.entries())
  {
    if (aName.rfind(thePrefix, 0) == 0 && aName.size() > thePrefix.size()
        && aName[thePrefix.size()] == theType)
    {
      return aName;
    }
  }
  return {};
}

std::string findOuterEdgeName(const occad::TopoNameMap& theNames,
                              const std::string& thePrefix)
{
  // Ребро с максимальной координатой X — заведомо внешнее, не задетое
  // центральным отверстием.
  std::string aBestName;
  double aBestX = -1.0e100;
  for (const auto& [aName, aShapes] : theNames.entries())
  {
    if (aName.rfind(thePrefix, 0) != 0 || aName.size() <= thePrefix.size()
        || aName[thePrefix.size()] != 'E')
    {
      continue;
    }
    for (const auto& aShape : aShapes)
    {
      if (aShape.ShapeType() != TopAbs_EDGE)
      {
        continue;
      }
      TopExp_Explorer anExplorer(aShape, TopAbs_VERTEX);
      for (; anExplorer.More(); anExplorer.Next())
      {
        const gp_Pnt aPoint = BRep_Tool::Pnt(TopoDS::Vertex(anExplorer.Current()));
        if (aPoint.X() > aBestX)
        {
          aBestX = aPoint.X();
          aBestName = aName;
        }
      }
    }
  }
  return aBestName;
}
} // namespace

int main()
{
  using namespace occad;

  // 1. Базовые имена появляются после перестроения.
  Document aDocument("История");
  Body& aBox = addBox(aDocument, "Куб", 80.0);
  RebuildContext aContext;
  check(aDocument.rebuild(aContext).success, "куб не построился");
  const std::string aBoxPrefix = "F" + std::to_string(aBox.features().front()->id()) + ":";
  check(aBox.topoNames().entries().size() >= 12 + 6 + 8,
        "после перестроения нет имён вершин/рёбер/граней");
  const std::string aBoxEdgeName = findName(aBox.topoNames(), 'E', aBoxPrefix);
  check(!aBoxEdgeName.empty(), "не найдено историческое имя ребра куба");
  check(!aBox.topoNames().first(aBoxEdgeName).IsNull(),
        "историческое имя ребра не разрешилось");
  std::string aSurvivingEdgeName;
  for (const auto& [aName, aShapes] : aBox.topoNames().entries())
  {
    if (aName != aBoxEdgeName && aName.rfind(aBoxPrefix, 0) == 0
        && aName.size() > aBoxPrefix.size() && aName[aBoxPrefix.size()] == 'E')
    {
      aSurvivingEdgeName = aName;
      break;
    }
  }
  check(!aSurvivingEdgeName.empty(), "не найдено второе ребро куба");

  // 2. Скругление по историческому имени ребра.
  std::vector<TopoDS_Edge> aSelected{
      TopoDS::Edge(aBox.topoNames().first(aBoxEdgeName))};
  const std::string anEncoded =
      FilletFeature::encodeEdges(aBox.topoNames(), aBox.shape(), aSelected);
  check(anEncoded.find("F") != std::string::npos,
        "при кодировании ребра не использовано историческое имя");
  check(FilletFeature::matchEdges(nullptr, aBox.shape(), anEncoded).empty(),
        "историческое имя ребра не должно разрешаться без карты имён");
  check(!FilletFeature::matchEdges(&aBox.topoNames(), aBox.shape(), anEncoded).empty(),
        "историческое имя ребра не разрешилось по карте имён");

  auto aFillet = FeatureRegistry::instance().create(FilletFeature::kTypeId,
                                                     aDocument.nextId());
  aFillet->parameters().set("radius", 4.0);
  aFillet->parameters().set("chamfer", false);
  aFillet->parameters().set("edges", anEncoded);
  aBox.addFeature(std::move(aFillet));

  check(aDocument.rebuild(aContext).success,
        "скругление по историческому имени не построилось");
  const double aVolume80 = volume(aBox.shape());
  check(aVolume80 < 512000.0 && aVolume80 > 0.85 * 512000.0,
        "объём скруглённого куба вне ожидаемого диапазона");

  // 3. Имя переживает изменение размеров куба.
  Feature* aBoxFeature = aBox.features().front().get();
  aBoxFeature->parameters().set("dx", 120.0);
  aBoxFeature->parameters().set("dy", 120.0);
  aBoxFeature->parameters().set("dz", 120.0);
  aBoxFeature->parameters().set("x", -60.0);
  aBoxFeature->parameters().set("y", -60.0);
  aBoxFeature->parameters().set("z", -60.0);
  const RebuildResult aResized = aDocument.rebuild(aContext);
  check(aResized.success,
        "имя ребра не пережило изменение размеров: " + aResized.error);
  check(aBox.topoNames().contains(aSurvivingEdgeName),
        "имя ребра исчезло после изменения размеров");
  const double aVolume120 = volume(aBox.shape());
  check(aVolume120 < 1728000.0 && aVolume120 > 0.9 * 1728000.0,
        "объём скруглённого куба 120 вне ожидаемого диапазона");

  // 4. Булева операция передаёт имена через историю OCCT.
  Document aBooleanDocument("История булевой операции");
  Body& aFirst = addBox(aBooleanDocument, "Куб", 100.0);
  Body& aSecond = addCylinder(aBooleanDocument, "Цилиндр");
  Body& aResult = aBooleanDocument.addBody("Результат");
  auto aBoolean = FeatureRegistry::instance().create(BooleanFeature::kTypeId,
                                                      aBooleanDocument.nextId());
  aBoolean->parameters().set("bodyA", static_cast<double>(aFirst.id()));
  aBoolean->parameters().set("bodyB", static_cast<double>(aSecond.id()));
  aBoolean->parameters().set("operation", std::string("cut"));
  aBoolean->parameters().set("refine", true);
  aResult.addFeature(std::move(aBoolean));
  RebuildContext aBooleanContext;
  const RebuildResult aBooleanRebuild = aBooleanDocument.rebuild(aBooleanContext);
  check(aBooleanRebuild.success,
        "булева операция не построилась: " + aBooleanRebuild.error);
  check(volume(aResult.shape()) < 1.0e6 && volume(aResult.shape()) > 0.8e6,
        "объём результата вычитания неверный");
  check(!aResult.topoNames().empty(), "у результата нет исторических имён");

  // Все рёбра результата должны иметь имена.
  TopTools_IndexedMapOfShape anEdges;
  TopExp::MapShapes(aResult.shape(), TopAbs_EDGE, anEdges);
  int anUnnamed = 0;
  for (Standard_Integer i = 1; i <= anEdges.Extent(); ++i)
  {
    if (aResult.topoNames().nameOf(anEdges(i)).empty())
    {
      ++anUnnamed;
    }
  }
  check(anUnnamed == 0, "часть рёбер результата осталась без имён");

  const std::string aSourcePrefix = "F" + std::to_string(aFirst.features().front()->id()) + ":";
  const std::string anOuterEdgeName = findOuterEdgeName(aResult.topoNames(), aSourcePrefix);
  check(!anOuterEdgeName.empty(), "не найдено внешнее ребро, унаследованное от куба");
  check(aResult.topoNames().contains(anOuterEdgeName),
        "унаследованное имя ребра отсутствует в карте результата");

  // Скругление ребра, имя которого пришло из исходного тела через булеву операцию.
  std::vector<TopoDS_Edge> anOuterEdge{
      TopoDS::Edge(aResult.topoNames().first(anOuterEdgeName))};
  const std::string aBooleanFilletEdges =
      FilletFeature::encodeEdges(aResult.topoNames(), aResult.shape(), anOuterEdge);
  check(FilletFeature::matchEdges(nullptr, aResult.shape(), aBooleanFilletEdges).empty(),
        "унаследованное имя разрешилось без карты имён");
  check(!FilletFeature::matchEdges(&aResult.topoNames(), aResult.shape(),
                                   aBooleanFilletEdges)
             .empty(),
        "унаследованное имя не разрешилось по карте имён результата");
  auto aBooleanFillet = FeatureRegistry::instance().create(FilletFeature::kTypeId,
                                                            aBooleanDocument.nextId());
  aBooleanFillet->parameters().set("radius", 3.0);
  aBooleanFillet->parameters().set("chamfer", false);
  aBooleanFillet->parameters().set("edges", aBooleanFilletEdges);
  aResult.addFeature(std::move(aBooleanFillet));

  const RebuildResult aFilletOnBoolean = aBooleanDocument.rebuild(aBooleanContext);
  check(aFilletOnBoolean.success,
        "скругление ребра после булевой операции не удалось: "
            + aFilletOnBoolean.error);
  std::string aSurvivingBooleanName;
  for (const auto& [aName, aShapes] : aResult.topoNames().entries())
  {
    if (aName != anOuterEdgeName && aName.rfind(aSourcePrefix, 0) == 0
        && aName.size() > aSourcePrefix.size() && aName[aSourcePrefix.size()] == 'E')
    {
      aSurvivingBooleanName = aName;
      break;
    }
  }
  check(!aSurvivingBooleanName.empty(),
        "после булевой операции не найдено второе имя ребра");
  check(aResult.topoNames().contains(aSurvivingBooleanName),
        "имя ребра исчезло после скругления результата булевой операции");

  // 5. Геометрический запасной вариант для старых файлов.
  const std::string aLegacy = "0,0,0;1,1,1;2,2,2;3";
  check(FilletFeature::matchEdges(aResult.shape(), aLegacy).empty(),
        "некорректная старая подпись не должна находить ребро");

  if (myFailures != 0)
  {
    std::cerr << myFailures << " проверок не пройдено" << std::endl;
    return 1;
  }
  std::cout << "Все проверки истории топологических имён пройдены" << std::endl;
  return 0;
}
