#ifndef OCCAD_BOOLEANUTILS_H
#define OCCAD_BOOLEANUTILS_H

#include "core/TopoHistory.h"
#include "core/Types.h"

#include <TopoDS_Shape.hxx>

namespace occad
{
enum class BooleanOperationType
{
  Fuse,
  Cut,
  Common
};

//! Неразрушающая булева операция над двумя формами.
//! Бросает Standard_ConstructionError при ошибке.
TopoDS_Shape applyBoolean(const TopoDS_Shape& theObject,
                          const TopoDS_Shape& theTool,
                          BooleanOperationType theType,
                          bool theRefine = true);

//! Булева операция с переносом устойчивых имён через историю OCCT.
//! theObjectNames/theToolNames — карты имён входных форм (могут быть nullptr).
TopoDS_Shape applyBoolean(const TopoDS_Shape& theObject,
                          const TopoDS_Shape& theTool,
                          BooleanOperationType theType,
                          bool theRefine,
                          Id theFeatureId,
                          const TopoNameMap* theObjectNames,
                          const TopoNameMap* theToolNames,
                          TopoNameMap& theOutputNames);

} // namespace occad

#endif // OCCAD_BOOLEANUTILS_H
