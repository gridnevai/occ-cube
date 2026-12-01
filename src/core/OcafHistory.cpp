#include "core/OcafHistory.h"

#include "core/Log.h"

#include <Standard_Failure.hxx>
#include <TDataStd_Name.hxx>
#include <TNaming_Builder.hxx>
#include <TNaming_NamedShape.hxx>
#include <TNaming_Tool.hxx>
#include <TCollection_ExtendedString.hxx>

#include <string>

namespace occad
{
namespace
{
void logFailure(const char* theStage, const Standard_Failure& theFailure)
{
  qCWarning(occadLog) << theStage
                      << QString::fromUtf8(theFailure.GetMessageString());
}
} // namespace

OcafHistory::OcafHistory()
    : myDocument(new TDocStd_Document("BinXCAF"))
{
  myBodyLabel = myDocument->Main().NewChild();
  TDataStd_Name::Set(myBodyLabel, TCollection_ExtendedString("Body"));
}

OcafHistory::~OcafHistory() = default;

void OcafHistory::clear()
{
  myDocument = new TDocStd_Document("BinXCAF");
  myBodyLabel = myDocument->Main().NewChild();
  TDataStd_Name::Set(myBodyLabel, TCollection_ExtendedString("Body"));
  myFeatureLabels.clear();
  myNameLabels.clear();
}

void OcafHistory::beginBody(Id theBodyId)
{
  clear();
  TDataStd_Name::Set(myBodyLabel,
                     TCollection_ExtendedString(("Body " + std::to_string(theBodyId)).c_str()));
}

bool OcafHistory::isEmpty() const
{
  return myNameLabels.empty();
}

TDF_Label OcafHistory::featureLabel(Id theFeatureId)
{
  const auto anIt = myFeatureLabels.find(theFeatureId);
  if (anIt != myFeatureLabels.end())
  {
    return anIt->second;
  }
  TDF_Label aLabel = myBodyLabel.NewChild();
  TDataStd_Name::Set(
      aLabel, TCollection_ExtendedString(("Feature " + std::to_string(theFeatureId)).c_str()));
  myFeatureLabels[theFeatureId] = aLabel;
  return aLabel;
}

TDF_Label OcafHistory::existingNameLabel(const TopoName& theName) const
{
  const auto anIt = myNameLabels.find(theName);
  return anIt == myNameLabels.end() ? TDF_Label() : anIt->second;
}

TDF_Label OcafHistory::nameLabel(Id theFeatureId, const TopoName& theName,
                                 const TopoDS_Shape& theShape,
                                 const TopoDS_Shape& theContextShape)
{
  TDF_Label aLabel = existingNameLabel(theName);
  if (!aLabel.IsNull())
  {
    return aLabel;
  }

  aLabel = featureLabel(theFeatureId).NewChild();
  TDataStd_Name::Set(aLabel, TCollection_ExtendedString(theName.c_str()));
  try
  {
    TNaming_Builder aBuilder(aLabel);
    aBuilder.Select(theShape, theContextShape);
  }
  catch (const Standard_Failure& theFailure)
  {
    logFailure("OCAF: Select", theFailure);
  }
  myNameLabels[theName] = aLabel;
  return aLabel;
}

void OcafHistory::recordBase(Id theFeatureId, const TopoDS_Shape& theShape,
                             const TopoNameMap& theNames)
{
  if (theShape.IsNull())
  {
    return;
  }
  featureLabel(theFeatureId);
  for (const auto& [aName, aShapes] : theNames.entries())
  {
    for (const TopoDS_Shape& aShape : aShapes)
    {
      if (aShape.IsNull())
      {
        continue;
      }
      TDF_Label aLabel = nameLabel(theFeatureId, aName, aShape, theShape);
      if (aLabel.IsNull())
      {
        continue;
      }
      try
      {
        TNaming_Builder aBuilder(aLabel);
        aBuilder.Generated(aShape);
      }
      catch (const Standard_Failure& theFailure)
      {
        logFailure("OCAF: Generated", theFailure);
      }
    }
  }
}

void OcafHistory::recordFeature(Id theFeatureId, const TopoDS_Shape& theInputShape,
                                const TopoDS_Shape& theOutputShape,
                                const TopoNameMap& theInputNames,
                                const TopoNameMap& theOutputNames)
{
  if (theOutputShape.IsNull())
  {
    return;
  }
  featureLabel(theFeatureId);

  for (const auto& [aName, anOldShapes] : theInputNames.entries())
  {
    const TDF_Label aLabel = existingNameLabel(aName);
    if (aLabel.IsNull())
    {
      continue;
    }
    const auto* aNewShapes = theOutputNames.find(aName);
    try
    {
      TNaming_Builder aBuilder(aLabel);
      if (!aNewShapes || aNewShapes->empty())
      {
        for (const TopoDS_Shape& anOld : anOldShapes)
        {
          if (!anOld.IsNull())
          {
            aBuilder.Delete(anOld);
          }
        }
        continue;
      }

      for (const TopoDS_Shape& anOld : anOldShapes)
      {
        for (const TopoDS_Shape& aNew : *aNewShapes)
        {
          if (!anOld.IsNull() && !aNew.IsNull())
          {
            aBuilder.Modify(anOld, aNew);
          }
        }
      }
    }
    catch (const Standard_Failure& theFailure)
    {
      logFailure("OCAF: Modify/Delete", theFailure);
    }
  }

  for (const auto& [aName, aShapes] : theOutputNames.entries())
  {
    if (theInputNames.contains(aName))
    {
      continue;
    }
    for (const TopoDS_Shape& aShape : aShapes)
    {
      if (aShape.IsNull())
      {
        continue;
      }
      TDF_Label aLabel = nameLabel(theFeatureId, aName, aShape, theOutputShape);
      if (aLabel.IsNull())
      {
        continue;
      }
      try
      {
        TNaming_Builder aBuilder(aLabel);
        aBuilder.Generated(aShape);
      }
      catch (const Standard_Failure& theFailure)
      {
        logFailure("OCAF: Generated new", theFailure);
      }
    }
  }
  (void)theInputShape;
}

TopoDS_Shape OcafHistory::resolve(const TopoName& theName) const
{
  const TDF_Label aLabel = existingNameLabel(theName);
  if (aLabel.IsNull())
  {
    return {};
  }
  Handle(TNaming_NamedShape) aNamedShape;
  if (!aLabel.FindAttribute(TNaming_NamedShape::GetID(), aNamedShape)
      || aNamedShape.IsNull())
  {
    return {};
  }
  try
  {
    return TNaming_Tool::CurrentShape(aNamedShape);
  }
  catch (const Standard_Failure& theFailure)
  {
    logFailure("OCAF: CurrentShape", theFailure);
    return {};
  }
}
} // namespace occad
