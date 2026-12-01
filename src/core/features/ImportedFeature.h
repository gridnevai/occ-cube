#ifndef OCCAD_IMPORTEDFEATURE_H
#define OCCAD_IMPORTEDFEATURE_H

#include "core/Feature.h"

namespace occad
{
//! Импортированная геометрия (STEP/IGES/STL/BREP).
//! Точная форма хранится в BREP-кэше тела; фича возвращает её
//! при перестроении. Параметры: bodyId, format, source.
class ImportedFeature : public Feature
{
public:
  static constexpr const char* kTypeId = "imported";

  explicit ImportedFeature(Id theId, const Parameters& theParameters = {});

  TopoDS_Shape compute(RebuildContext& theContext,
                       const TopoDS_Shape& theCurrent) const override;
  QString summary() const override;
};

} // namespace occad

#endif // OCCAD_IMPORTEDFEATURE_H
