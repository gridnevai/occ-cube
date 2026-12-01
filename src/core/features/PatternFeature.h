#ifndef OCCAD_PATTERNFEATURE_H
#define OCCAD_PATTERNFEATURE_H

#include "core/Feature.h"

namespace occad
{
//! Массив текущего тела: линейный или круговой.
//! Параметры: mode ("linear"/"circular"), count, dx/dy/dz (линейный),
//! angle/axis/centerX/centerY/centerZ (круговой).
class PatternFeature : public Feature
{
public:
  static constexpr const char* kTypeId = "pattern";

  explicit PatternFeature(Id theId, const Parameters& theParameters = {});

  TopoDS_Shape compute(RebuildContext& theContext,
                       const TopoDS_Shape& theCurrent) const override;
  QString summary() const override;
};

} // namespace occad

#endif // OCCAD_PATTERNFEATURE_H
