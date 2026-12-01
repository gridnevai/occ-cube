#ifndef OCCAD_BOOLEANFEATURE_H
#define OCCAD_BOOLEANFEATURE_H

#include "core/Feature.h"

namespace occad
{
//! Булева операция над двумя телами документа.
//! Параметры: bodyA, bodyB, operation ("fuse"/"cut"/"common"), refine.
class BooleanFeature : public Feature
{
public:
  static constexpr const char* kTypeId = "boolean";

  explicit BooleanFeature(Id theId, const Parameters& theParameters = {});

  TopoDS_Shape compute(RebuildContext& theContext,
                       const TopoDS_Shape& theCurrent) const override;
  QString summary() const override;
};

} // namespace occad

#endif // OCCAD_BOOLEANFEATURE_H
