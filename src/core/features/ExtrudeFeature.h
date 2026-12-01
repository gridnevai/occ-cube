#ifndef OCCAD_EXTRUDEFEATURE_H
#define OCCAD_EXTRUDEFEATURE_H

#include "core/Feature.h"

namespace occad
{
//! Выдавливание замкнутого контура эскиза вдоль нормали плоскости.
//! Параметры: sketchId, profile (ключ контура), distance, combine.
class ExtrudeFeature : public Feature
{
public:
  static constexpr const char* kTypeId = "extrude";

  explicit ExtrudeFeature(Id theId, const Parameters& theParameters = {});

  TopoDS_Shape compute(RebuildContext& theContext,
                       const TopoDS_Shape& theCurrent) const override;
  QString summary() const override;
};

} // namespace occad

#endif // OCCAD_EXTRUDEFEATURE_H
