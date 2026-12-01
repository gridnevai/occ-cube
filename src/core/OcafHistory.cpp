#include "core/OcafHistory.h"

#include "core/Log.h"

#include <BinDrivers.hxx>
#include <PCDM_ReaderStatus.hxx>
#include <PCDM_StoreStatus.hxx>
#include <TDF_ChildIterator.hxx>
#include <TDocStd_Application.hxx>

#include <Standard_Failure.hxx>
#include <TDataStd_Name.hxx>
#include <TNaming_Builder.hxx>
#include <TNaming_NamedShape.hxx>
#include <TNaming_Tool.hxx>
#include <TCollection_ExtendedString.hxx>

#include <QByteArray>
#include <QString>

#include <sstream>

#include <string>

namespace occad
{
namespace
{
Handle(TDocStd_Application) ocafApplication()
{
  static Handle(TDocStd_Application) anApplication = []()
  {
    Handle(TDocStd_Application) anApp = new TDocStd_Application();
    BinDrivers::DefineFormat(anApp);
    return anApp;
  }();
  return anApplication;
}

void logFailure(const char* theStage, const Standard_Failure& theFailure)
{
  qCWarning(occadLog) << theStage
                      << QString::fromUtf8(theFailure.GetMessageString());
}

bool labelName(const TDF_Label& theLabel, QString& theName)
{
  Handle(TDataStd_Name) aName;
  if (!theLabel.FindAttribute(TDataStd_Name::GetID(), aName) || aName.IsNull())
  {
    return false;
  }
  theName = QString::fromUtf16(
      reinterpret_cast<const char16_t*>(aName->Get().ToExtString()));
  return true;
}
} // namespace

OcafHistory::OcafHistory()
{
  clear();
}

OcafHistory::~OcafHistory() = default;

void OcafHistory::clear()
{
  Handle(TDocStd_Document) aDocument;
  ocafApplication()->NewDocument(TCollection_ExtendedString("BinOcaf"), aDocument);
  myDocument = aDocument;
  if (myDocument.IsNull())
  {
    myBodyLabel = TDF_Label();
    return;
  }
  myBodyLabel = myDocument->Main().NewChild();
  TDataStd_Name::Set(myBodyLabel, TCollection_ExtendedString("Body"));
  myFeatureLabels.clear();
  myNameLabels.clear();
  myBodyId = InvalidId;
}

void OcafHistory::beginBody(Id theBodyId)
{
  if (myBodyId == theBodyId)
  {
    return;
  }
  clear();
  myBodyId = theBodyId;
  TDataStd_Name::Set(myBodyLabel,
                     TCollection_ExtendedString(("Body " + std::to_string(theBodyId)).c_str()));
}

QString OcafHistory::toBase64(QString* theError) const
{
  if (myDocument.IsNull())
  {
    return {};
  }
  try
  {
    std::ostringstream aStream;
    const PCDM_StoreStatus aStatus =
        ocafApplication()->SaveAs(myDocument, aStream);
    if (aStatus != PCDM_SS_OK)
    {
      if (theError)
      {
        *theError = QStringLiteral("OCAF: не удалось сохранить документ, код %1")
                        .arg(static_cast<int>(aStatus));
      }
      return {};
    }
    const std::string aData = aStream.str();
    return QString::fromLatin1(
        QByteArray(aData.data(), static_cast<int>(aData.size())).toBase64());
  }
  catch (const Standard_Failure& theFailure)
  {
    logFailure("OCAF: SaveAs", theFailure);
    if (theError)
    {
      *theError = QString::fromUtf8(theFailure.GetMessageString());
    }
    return {};
  }
}

bool OcafHistory::fromBase64(const QString& theText, Id theBodyId,
                             QString* theError)
{
  if (theText.isEmpty())
  {
    return false;
  }
  try
  {
    const QByteArray aBytes = QByteArray::fromBase64(theText.toLatin1());
    std::istringstream aStream(
        std::string(aBytes.constData(), static_cast<std::size_t>(aBytes.size())));
    Handle(TDocStd_Document) aDocument;
    const PCDM_ReaderStatus aStatus =
        ocafApplication()->Open(aStream, aDocument);
    if (aStatus != PCDM_RS_OK || aDocument.IsNull())
    {
      if (theError)
      {
        *theError = QStringLiteral("OCAF: не удалось загрузить документ, код %1")
                        .arg(static_cast<int>(aStatus));
      }
      return false;
    }

    myDocument = aDocument;
    myBodyId = theBodyId;
    myFeatureLabels.clear();
    myNameLabels.clear();
    myBodyLabel = TDF_Label();

    for (TDF_ChildIterator it(myDocument->Main()); it.More(); it.Next())
    {
      const TDF_Label aLabel = it.Value();
      QString aLabelName;
      if (!labelName(aLabel, aLabelName))
      {
        continue;
      }
      if (aLabelName.startsWith(QStringLiteral("Body")))
      {
        myBodyLabel = aLabel;
      }
    }
    if (myBodyLabel.IsNull())
    {
      myBodyLabel = myDocument->Main().NewChild();
    }

    for (TDF_ChildIterator it(myBodyLabel); it.More(); it.Next())
    {
      const TDF_Label aFeatureLabel = it.Value();
      QString aNameText;
      if (labelName(aFeatureLabel, aNameText)
          && aNameText.startsWith(QStringLiteral("Feature ")))
      {
        myFeatureLabels[static_cast<Id>(aNameText.mid(8).toULongLong())] =
            aFeatureLabel;
      }
      for (TDF_ChildIterator aNameIt(aFeatureLabel); aNameIt.More(); aNameIt.Next())
      {
        const TDF_Label aNameLabel = aNameIt.Value();
        QString aStoredName;
        if (labelName(aNameLabel, aStoredName))
        {
          myNameLabels[aStoredName.toStdString()] = aNameLabel;
        }
      }
    }
    return true;
  }
  catch (const Standard_Failure& theFailure)
  {
    logFailure("OCAF: Open", theFailure);
    if (theError)
    {
      *theError = QString::fromUtf8(theFailure.GetMessageString());
    }
    return false;
  }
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
