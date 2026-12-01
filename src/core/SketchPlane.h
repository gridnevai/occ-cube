#ifndef OCCAD_SKETCHPLANE_H
#define OCCAD_SKETCHPLANE_H

#include <QString>

#include <TopoDS_Face.hxx>
#include <gp_Ax3.hxx>

#include <optional>

namespace occad
{
//! Плоскость эскиза по плоской грани тела.
//! Нормаль направлена наружу от грани, начало — проекция глобального
//! начала координат на плоскость, ось X — ближайшая глобальная ось.
std::optional<gp_Ax3> sketchPlaneFromFace(const TopoDS_Face& theFace,
                                          QString* theError = nullptr);

} // namespace occad

#endif // OCCAD_SKETCHPLANE_H
