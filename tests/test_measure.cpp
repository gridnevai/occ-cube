#include "core/Measure.h"

#include <BRepPrimAPI_MakeBox.hxx>
#include <BRepPrimAPI_MakeCylinder.hxx>
#include <TopExp.hxx>
#include <TopTools_IndexedMapOfShape.hxx>
#include <TopoDS.hxx>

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

bool isNear(double theA, double theB, double theTolerance)
{
  return std::abs(theA - theB) <= theTolerance;
}
} // namespace

int main()
{
  using namespace occad;
  const double aPi = 3.14159265358979323846;

  const TopoDS_Shape aBox =
      BRepPrimAPI_MakeBox(gp_Pnt(-20.0, -20.0, -20.0), 40.0, 40.0, 40.0).Shape();

  const ShapeMeasure aBoxMeasure = measureShape(aBox);
  check(aBoxMeasure.volume && isNear(*aBoxMeasure.volume, 64000.0, 1.0e-6),
        "объём куба не 64000");
  check(aBoxMeasure.point.has_value(), "нет центра куба");

  TopTools_IndexedMapOfShape aFaces;
  TopExp::MapShapes(aBox, TopAbs_FACE, aFaces);
  check(aFaces.Extent() == 6, "у куба не 6 граней");
  bool hasParallel = false;
  bool hasPerpendicular = false;
  for (Standard_Integer i = 1; i <= aFaces.Extent(); ++i)
  {
    for (Standard_Integer j = i + 1; j <= aFaces.Extent(); ++j)
    {
      const auto anAngle = measureAngle(aFaces(i), aFaces(j));
      if (anAngle)
      {
        hasParallel = hasParallel || isNear(*anAngle, 0.0, 1.0e-5);
        hasPerpendicular = hasPerpendicular || isNear(*anAngle, aPi / 2.0, 1.0e-5);
      }
    }
  }
  check(hasParallel, "нет параллельных граней");
  check(hasPerpendicular, "нет перпендикулярных граней");

  TopTools_IndexedMapOfShape anEdges;
  TopExp::MapShapes(aBox, TopAbs_EDGE, anEdges);
  check(anEdges.Extent() == 12, "у куба не 12 рёбер");
  if (anEdges.Extent() > 0)
  {
    const ShapeMeasure anEdgeMeasure = measureShape(anEdges(1));
    check(anEdgeMeasure.length && isNear(*anEdgeMeasure.length, 40.0, 1.0e-6),
          "длина ребра не 40");
    check(anEdgeMeasure.direction.has_value(), "нет направления ребра");
  }

  TopTools_IndexedMapOfShape aVertices;
  TopExp::MapShapes(aBox, TopAbs_VERTEX, aVertices);
  check(aVertices.Extent() == 8, "у куба не 8 вершин");
  if (aVertices.Extent() >= 2)
  {
    const auto aDistance = measureDistance(aVertices(1), aVertices(2));
    check(aDistance.has_value() && *aDistance > 1.0e-9,
          "расстояние между вершинами не вычислено");
  }

  const TopoDS_Shape aCylinder =
      BRepPrimAPI_MakeCylinder(gp_Ax2(gp_Pnt(0.0, 0.0, 0.0), gp_Dir(0.0, 0.0, 1.0)), 5.0, 10.0).Shape();
  TopTools_IndexedMapOfShape aCylinderEdges;
  TopExp::MapShapes(aCylinder, TopAbs_EDGE, aCylinderEdges);
  bool hasRadius = false;
  for (Standard_Integer i = 1; i <= aCylinderEdges.Extent(); ++i)
  {
    const ShapeMeasure anEdgeMeasure = measureShape(aCylinderEdges(i));
    if (anEdgeMeasure.radius && isNear(*anEdgeMeasure.radius, 5.0, 1.0e-6))
    {
      hasRadius = true;
    }
  }
  check(hasRadius, "радиус круглого ребра не найден");

  if (myFailures != 0)
  {
    std::cerr << myFailures << " проверок не пройдено" << std::endl;
    return 1;
  }
  std::cout << "Все проверки измерений пройдены" << std::endl;
  return 0;
}
