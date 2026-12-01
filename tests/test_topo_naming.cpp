#include "core/Body.h"
#include "core/Document.h"
#include "core/FeatureRegistry.h"
#include "core/RebuildContext.h"
#include "core/TopoNaming.h"
#include "core/features/BoxFeature.h"
#include "core/features/FilletFeature.h"

#include <BRepGProp.hxx>
#include <GProp_GProps.hxx>
#include <TopExp.hxx>
#include <TopTools_IndexedMapOfShape.hxx>
#include <TopoDS.hxx>
#include <TopoDS_Edge.hxx>

#include <cmath>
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

double volume(const TopoDS_Shape& theShape)
{
  GProp_GProps aProps;
  BRepGProp::VolumeProperties(theShape, aProps);
  return aProps.Mass();
}

int indexOf(const TopoDS_Shape& theBody, const TopoDS_Shape& theSubShape,
            TopAbs_ShapeEnum theType)
{
  TopTools_IndexedMapOfShape aMap;
  TopExp::MapShapes(theBody, theType, aMap);
  for (Standard_Integer i = 1; i <= aMap.Extent(); ++i)
  {
    if (aMap(i).IsSame(theSubShape))
    {
      return i;
    }
  }
  return -1;
}
} // namespace

int main()
{
  using namespace occad;

  Document aDocument("Топологические имена");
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
  const TopoDS_Shape aShape80 = aBody.shape();
  check(volume(aShape80) > 500000.0, "объём куба 80 неверный");

  const auto aEdgeNames = TopoNaming::describeAll(aShape80, TopAbs_EDGE);
  check(aEdgeNames.size() == 12, "у куба не 12 имён рёбер");
  check(!aEdgeNames.empty(), "список имён рёбер пуст");
  if (aEdgeNames.empty())
  {
    return 1;
  }

  const QString aDisplayName = TopoNaming::displayName(aEdgeNames.front());
  check(!aDisplayName.isEmpty(), "короткое имя ребра пустое");
  const TopoDS_Shape aResolved = TopoNaming::resolve(aShape80, aEdgeNames.front());
  check(!aResolved.IsNull(), "имя ребра не разрешилось на том же теле");
  const int anOriginalIndex = indexOf(aShape80, aResolved, TopAbs_EDGE);

  // Имена работают и для граней/вершин.
  const auto aFaceNames = TopoNaming::describeAll(aShape80, TopAbs_FACE);
  const auto aVertexNames = TopoNaming::describeAll(aShape80, TopAbs_VERTEX);
  check(aFaceNames.size() == 6, "у куба не 6 имён граней");
  check(aVertexNames.size() == 8, "у куба не 8 имён вершин");
  check(!TopoNaming::resolve(aShape80, aFaceNames.front()).IsNull(),
        "имя грани не разрешилось");
  check(!TopoNaming::resolve(aShape80, aVertexNames.front()).IsNull(),
        "имя вершины не разрешилось");

  // Выбранное ребро используется в скруглении, затем куб масштабируется.
  std::vector<TopoDS_Edge> anEdges{
      TopoDS::Edge(TopoNaming::resolve(aShape80, aEdgeNames.front()))};
  const std::string anEncoded = FilletFeature::encodeEdges(aShape80, anEdges);
  check(!anEncoded.empty(), "топологическое имя ребра не закодировалось");

  auto aFillet = FeatureRegistry::instance().create(FilletFeature::kTypeId,
                                                     aDocument.nextId());
  aFillet->parameters().set("radius", 5.0);
  aFillet->parameters().set("chamfer", false);
  aFillet->parameters().set("edges", anEncoded);
  aBody.addFeature(std::move(aFillet));

  check(aDocument.rebuild(aContext).success, "скругление по имени не построилось");
  const double aVolume80 = volume(aBody.shape());
  check(aVolume80 < 512000.0 && aVolume80 > 0.8 * 512000.0,
        "объём скруглённого куба вне ожидаемого диапазона");

  // Меняем размеры куба: абсолютная геометрия изменилась, имя должно
  // найти соответствующее ребро за счёт нормализованных признаков/индекса.
  Feature* aBoxFeature = aBody.features().front().get();
  aBoxFeature->parameters().set("dx", 100.0);
  aBoxFeature->parameters().set("dy", 100.0);
  aBoxFeature->parameters().set("dz", 100.0);
  aBoxFeature->parameters().set("x", -50.0);
  aBoxFeature->parameters().set("y", -50.0);
  aBoxFeature->parameters().set("z", -50.0);

  const RebuildResult aResizedResult = aDocument.rebuild(aContext);
  check(aResizedResult.success,
        "после изменения размеров топологическая ссылка не сработала: "
            + aResizedResult.error);
  const double aVolume100 = volume(aBody.shape());
  check(aVolume100 < 1000000.0 && aVolume100 > 0.9 * 1000000.0,
        "объём скруглённого куба 100 вне ожидаемого диапазона");

  check(anOriginalIndex > 0, "исходный индекс ребра не найден");

  if (myFailures != 0)
  {
    std::cerr << myFailures << " проверок не пройдено" << std::endl;
    return 1;
  }
  std::cout << "Все проверки топологических имён пройдены" << std::endl;
  return 0;
}
