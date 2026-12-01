#ifndef OCCAD_BOXFEATURE_H
#define OCCAD_BOXFEATURE_H

#include "core/Feature.h"

namespace occad
{
//! Базовая операция: параллелепипед (коробка) по размерам и точке привязки.
//! Параметры: dx, dy, dz — размеры; x, y, z — координаты угла (по умолчанию
//! коробка центрируется в начале координат).
class BoxFeature : public Feature
{
public:
  static constexpr const char* kTypeId = "box";

  explicit BoxFeature(Id theId, const Parameters& theParameters = {});

  TopoDS_Shape compute(RebuildContext& theContext,
                       const TopoDS_Shape& theCurrent) const override;
  QString summary() const override;
};

} // namespace occad

#endif // OCCAD_BOXFEATURE_H
