#include "core/SketchPlane.h"

#include "core/Types.h"

#include <BRepAdaptor_Surface.hxx>
#include <GeomAbs_SurfaceType.hxx>
#include <gp_Dir.hxx>
#include <gp_Pln.hxx>
#include <gp_Pnt.hxx>
#include <gp_Vec.hxx>

#include <cmath>

namespace occad
{
namespace
{
gp_Dir planeXDirection(const gp_Dir& theNormal)
{
  gp_Dir aPreferred(1.0, 0.0, 0.0);
  if (std::abs(theNormal.Dot(aPreferred)) > 0.9)
  {
    aPreferred = gp_Dir(0.0, 1.0, 0.0);
  }

  gp_Vec aProjected(aPreferred);
  aProjected -= gp_Vec(theNormal) * aProjected.Dot(gp_Vec(theNormal));
  if (aProjected.Magnitude() <= units::Tolerance)
  {
    aPreferred = gp_Dir(0.0, 0.0, 1.0);
    aProjected = gp_Vec(aPreferred);
    aProjected -= gp_Vec(theNormal) * aProjected.Dot(gp_Vec(theNormal));
  }
  return gp_Dir(aProjected);
}
} // namespace

std::optional<gp_Ax3> sketchPlaneFromFace(const TopoDS_Face& theFace, QString* theError)
{
  if (theFace.IsNull())
  {
    if (theError)
    {
      *theError = QStringLiteral("Грань для эскиза не выбрана");
    }
    return std::nullopt;
  }

  try
  {
    BRepAdaptor_Surface aSurface(theFace);
    if (aSurface.GetType() != GeomAbs_Plane)
    {
      if (theError)
      {
        *theError = QStringLiteral("Эскиз можно построить только на плоской грани");
      }
      return std::nullopt;
    }

    const gp_Pln aPlane = aSurface.Plane();
    gp_Dir aNormal = aPlane.Axis().Direction();
    if (theFace.Orientation() == TopAbs_REVERSED)
    {
      aNormal.Reverse();
    }

    // Проекция глобального начала координат на плоскость грани.
    const gp_Pnt aPlaneLocation = aPlane.Location();
    const gp_Pnt aGlobalOrigin(0.0, 0.0, 0.0);
    const gp_Vec aToOrigin(aPlaneLocation, aGlobalOrigin);
    const gp_Pnt anOrigin =
        aGlobalOrigin.Translated(gp_Vec(aNormal) * (-aToOrigin.Dot(gp_Vec(aNormal))));

    return gp_Ax3(anOrigin, aNormal, planeXDirection(aNormal));
  }
  catch (const Standard_Failure& theFailure)
  {
    if (theError)
    {
      *theError = QString::fromUtf8(theFailure.GetMessageString());
    }
    return std::nullopt;
  }
}

} // namespace occad
