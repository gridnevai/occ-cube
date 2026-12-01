#include "core/features/BooleanUtils.h"
#include "core/TopoHistory.h"

#include <BOPAlgo_Operation.hxx>
#include <BRepAlgoAPI_BooleanOperation.hxx>
#include <Standard_ConstructionError.hxx>
#include <TopTools_ListOfShape.hxx>

namespace occad
{
namespace
{
void configureBoolean(BRepAlgoAPI_BooleanOperation& theAlgorithm,
                      const TopoDS_Shape& theObject,
                      const TopoDS_Shape& theTool,
                      BooleanOperationType theType,
                      bool theFillHistory)
{
  if (theObject.IsNull() || theTool.IsNull())
  {
    throw Standard_ConstructionError("Пустая форма в булевой операции");
  }

  BOPAlgo_Operation anOperation = BOPAlgo_FUSE;
  switch (theType)
  {
  case BooleanOperationType::Cut: anOperation = BOPAlgo_CUT; break;
  case BooleanOperationType::Common: anOperation = BOPAlgo_COMMON; break;
  case BooleanOperationType::Fuse: anOperation = BOPAlgo_FUSE; break;
  }

  theAlgorithm.SetNonDestructive(Standard_True);
  theAlgorithm.SetToFillHistory(theFillHistory ? Standard_True : Standard_False);

  TopTools_ListOfShape anArguments;
  anArguments.Append(theObject);
  theAlgorithm.SetArguments(anArguments);

  TopTools_ListOfShape aTools;
  aTools.Append(theTool);
  theAlgorithm.SetTools(aTools);

  theAlgorithm.SetOperation(anOperation);
  theAlgorithm.Build();

  if (!theAlgorithm.IsDone() || theAlgorithm.Shape().IsNull())
  {
    throw Standard_ConstructionError("Булева операция не удалась");
  }
}
} // namespace

TopoDS_Shape applyBoolean(const TopoDS_Shape& theObject,
                          const TopoDS_Shape& theTool,
                          BooleanOperationType theType,
                          bool theRefine)
{
  BRepAlgoAPI_BooleanOperation anAlgorithm;
  configureBoolean(anAlgorithm, theObject, theTool, theType, false);
  if (theRefine)
  {
    anAlgorithm.SimplifyResult(Standard_True, Standard_True);
  }
  return anAlgorithm.Shape();
}

TopoDS_Shape applyBoolean(const TopoDS_Shape& theObject,
                          const TopoDS_Shape& theTool,
                          BooleanOperationType theType,
                          bool theRefine,
                          Id theFeatureId,
                          const TopoNameMap* theObjectNames,
                          const TopoNameMap* theToolNames,
                          TopoNameMap& theOutputNames)
{
  BRepAlgoAPI_BooleanOperation anAlgorithm;
  configureBoolean(anAlgorithm, theObject, theTool, theType, true);
  if (theRefine)
  {
    anAlgorithm.SimplifyResult(Standard_True, Standard_True);
  }
  const TopoDS_Shape aResult = anAlgorithm.Shape();
  if (aResult.IsNull())
  {
    return aResult;
  }

  TopoNameMap anInputNames;
  if (theObjectNames)
  {
    anInputNames.merge(*theObjectNames);
  }
  if (theToolNames)
  {
    anInputNames.merge(*theToolNames);
  }
  if (anInputNames.empty())
  {
    assignBaseNames(theFeatureId, theObject, anInputNames);
    assignBaseNames(theFeatureId, theTool, anInputNames);
  }
  propagateNames(anAlgorithm, aResult, theFeatureId, anInputNames, theOutputNames);
  return aResult;
}

} // namespace occad
