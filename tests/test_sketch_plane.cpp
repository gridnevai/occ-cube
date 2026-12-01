#include "core/Sketch.h"
#include "core/SketchPlane.h"

#include <BRepPrimAPI_MakeBox.hxx>
#include <BRepPrimAPI_MakeCylinder.hxx>
#include <TopExp.hxx>
#include <TopTools_IndexedMapOfShape.hxx>
#include <TopoDS.hxx>
#include <TopoDS_Face.hxx>

#include <cmath>
#include <iostream>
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

gp_Ax3 xyPlane()
{
  return gp_Ax3(gp_Pnt(0.0, 0.0, 0.0), gp_Dir(0.0, 0.0, 1.0),
                gp_Dir(1.0, 0.0, 0.0));
}
} // namespace

int main()
{
  using namespace occad;

  const TopoDS_Shape aBox =
      BRepPrimAPI_MakeBox(gp_Pnt(-20.0, -20.0, -20.0), 40.0, 40.0, 40.0).Shape();
  TopTools_IndexedMapOfShape aFaces;
  TopExp::MapShapes(aBox, TopAbs_FACE, aFaces);
  check(aFaces.Extent() == 6, "у куба не 6 граней");

  std::optional<gp_Ax3> aTopPlane;
  std::optional<gp_Ax3> aSidePlane;
  for (Standard_Integer i = 1; i <= aFaces.Extent(); ++i)
  {
    QString anError;
    const auto aPlane = sketchPlaneFromFace(TopoDS::Face(aFaces(i)), &anError);
    check(aPlane.has_value(), "плоскость грани не построилась: " + anError.toStdString());
    if (!aPlane)
    {
      continue;
    }
    if (isNear(aPlane->Direction().Z(), 1.0))
    {
      aTopPlane = aPlane;
    }
    if (isNear(aPlane->Direction().X(), 1.0))
    {
      aSidePlane = aPlane;
    }
  }

  check(aTopPlane.has_value(), "не найдена верхняя грань");
  if (aTopPlane)
  {
    check(isNear(aTopPlane->Location().X(), 0.0)
              && isNear(aTopPlane->Location().Y(), 0.0)
              && isNear(aTopPlane->Location().Z(), 20.0),
          "начало плоскости верхней грани неверно");
    check(isNear(aTopPlane->XDirection().X(), 1.0), "ось X верхней грани неверна");

    Sketch aSketch(1, "На грани", *aTopPlane);
    const Id aP0 = aSketch.addPoint(5.0, 0.0);
    const Id aP1 = aSketch.addPoint(5.0, 10.0);
    aSketch.addLine(aP0, aP1);
    const gp_Pnt a3d = aSketch.to3d(gp_Pnt2d(5.0, 10.0));
    check(isNear(a3d.X(), 5.0) && isNear(a3d.Y(), 10.0) && isNear(a3d.Z(), 20.0),
          "2D-точка эскиза на грани переведена в 3D неверно");
  }

  check(aSidePlane.has_value(), "не найдена боковая грань +X");
  if (aSidePlane)
  {
    check(isNear(aSidePlane->Location().X(), 20.0), "начало плоскости +X неверно");
    check(isNear(aSidePlane->Location().Y(), 0.0)
              && isNear(aSidePlane->Location().Z(), 0.0),
          "проекция начала на боковую грань неверна");
  }

  // Не плоская грань: цилиндрическая поверхность.
  const TopoDS_Shape aCylinder =
      BRepPrimAPI_MakeCylinder(gp_Ax2(gp_Pnt(0.0, 0.0, 0.0), gp_Dir(0.0, 0.0, 1.0)),
                               10.0, 20.0)
          .Shape();
  TopTools_IndexedMapOfShape aCylinderFaces;
  TopExp::MapShapes(aCylinder, TopAbs_FACE, aCylinderFaces);
  bool hasNonPlanar = false;
  for (Standard_Integer i = 1; i <= aCylinderFaces.Extent(); ++i)
  {
    QString anError;
    if (!sketchPlaneFromFace(TopoDS::Face(aCylinderFaces(i)), &anError))
    {
      hasNonPlanar = true;
    }
  }
  check(hasNonPlanar, "цилиндрическая грань ошибочно принята за плоскую");

  if (myFailures != 0)
  {
    std::cerr << myFailures << " проверок не пройдено" << std::endl;
    return 1;
  }
  std::cout << "Все проверки плоскости эскиза по грани пройдены" << std::endl;
  return 0;
}
