#include "core/Measure.h"

#include <BRepAdaptor_Curve.hxx>
#include <BRepAdaptor_Surface.hxx>
#include <BRepGProp.hxx>
#include <BRepBndLib.hxx>
#include <Bnd_Box.hxx>
#include <GProp_GProps.hxx>
#include <GeomAbs_CurveType.hxx>
#include <GeomAbs_SurfaceType.hxx>
#include <BRep_Tool.hxx>
#include <TopoDS.hxx>
#include <gp_Vec.hxx>

#include <algorithm>
#include <cmath>

namespace occad
{
namespace
{
void measureEdge(const TopoDS_Shape& theShape, ShapeMeasure& theMeasure)
{
  const TopoDS_Edge anEdge = TopoDS::Edge(theShape);
  GProp_GProps aProps;
  BRepGProp::LinearProperties(anEdge, aProps);
  theMeasure.length = std::abs(aProps.Mass());
  theMeasure.point = aProps.CentreOfMass();

  BRepAdaptor_Curve aCurve(anEdge);
  const double aFirst = aCurve.FirstParameter();
  const double aLast = aCurve.LastParameter();
  const double aMid = (aFirst + aLast) / 2.0;
  gp_Pnt aPoint;
  gp_Vec aTangent;
  aCurve.D1(aMid, aPoint, aTangent);
  if (aTangent.Magnitude() > 1.0e-12)
  {
    theMeasure.direction = gp_Dir(aTangent);
  }
  if (aCurve.GetType() == GeomAbs_Circle)
  {
    theMeasure.radius = aCurve.Circle().Radius();
  }
}

void measureFace(const TopoDS_Shape& theShape, ShapeMeasure& theMeasure)
{
  const TopoDS_Face aFace = TopoDS::Face(theShape);
  GProp_GProps aProps;
  BRepGProp::SurfaceProperties(aFace, aProps);
  theMeasure.area = std::abs(aProps.Mass());
  theMeasure.point = aProps.CentreOfMass();

  BRepAdaptor_Surface aSurface(aFace);
  if (aSurface.GetType() == GeomAbs_Plane)
  {
    gp_Dir aNormal = aSurface.Plane().Axis().Direction();
    if (theShape.Orientation() == TopAbs_REVERSED)
    {
      aNormal.Reverse();
    }
    theMeasure.direction = aNormal;
  }
  else if (aSurface.GetType() == GeomAbs_Cylinder)
  {
    theMeasure.radius = aSurface.Cylinder().Radius();
  }
}
} // namespace

ShapeMeasure measureShape(const TopoDS_Shape& theShape)
{
  ShapeMeasure aMeasure;
  if (theShape.IsNull())
  {
    return aMeasure;
  }

  switch (theShape.ShapeType())
  {
  case TopAbs_VERTEX:
    aMeasure.point = BRep_Tool::Pnt(TopoDS::Vertex(theShape));
    break;
  case TopAbs_EDGE:
    measureEdge(theShape, aMeasure);
    break;
  case TopAbs_FACE:
    measureFace(theShape, aMeasure);
    break;
  case TopAbs_SOLID:
  case TopAbs_SHELL:
  case TopAbs_COMPOUND:
  case TopAbs_COMPSOLID:
  {
    GProp_GProps aSurfaceProps;
    BRepGProp::SurfaceProperties(theShape, aSurfaceProps);
    aMeasure.area = std::abs(aSurfaceProps.Mass());
    if (theShape.ShapeType() == TopAbs_SOLID
        || theShape.ShapeType() == TopAbs_COMPSOLID)
    {
      GProp_GProps aVolumeProps;
      BRepGProp::VolumeProperties(theShape, aVolumeProps);
      aMeasure.volume = std::abs(aVolumeProps.Mass());
      aMeasure.point = aVolumeProps.CentreOfMass();
    }
    else
    {
      aMeasure.point = aSurfaceProps.CentreOfMass();
    }
    break;
  }
  default:
    break;
  }

  if (!aMeasure.point)
  {
    Bnd_Box aBox;
    BRepBndLib::Add(theShape, aBox);
    if (!aBox.IsVoid())
    {
      double xmin = 0.0, ymin = 0.0, zmin = 0.0;
      double xmax = 0.0, ymax = 0.0, zmax = 0.0;
      aBox.Get(xmin, ymin, zmin, xmax, ymax, zmax);
      aMeasure.point = gp_Pnt((xmin + xmax) / 2.0, (ymin + ymax) / 2.0,
                              (zmin + zmax) / 2.0);
    }
  }
  return aMeasure;
}

std::optional<double> measureDistance(const TopoDS_Shape& theFirst,
                                      const TopoDS_Shape& theSecond)
{
  const ShapeMeasure aFirst = measureShape(theFirst);
  const ShapeMeasure aSecond = measureShape(theSecond);
  if (!aFirst.point || !aSecond.point)
  {
    return std::nullopt;
  }
  return aFirst.point->Distance(*aSecond.point);
}

std::optional<double> measureAngle(const TopoDS_Shape& theFirst,
                                   const TopoDS_Shape& theSecond)
{
  const ShapeMeasure aFirst = measureShape(theFirst);
  const ShapeMeasure aSecond = measureShape(theSecond);
  if (!aFirst.direction || !aSecond.direction)
  {
    return std::nullopt;
  }
  const double aDot = aFirst.direction->Dot(*aSecond.direction);
  const double aValue = std::clamp(std::abs(aDot), 0.0, 1.0);
  return std::acos(aValue);
}

} // namespace occad
