#include "core/OcafLinks.h"

#include "core/Log.h"

#include <BinDrivers.hxx>
#include <PCDM_ReaderStatus.hxx>
#include <PCDM_StoreStatus.hxx>
#include <TDataStd_AsciiString.hxx>
#include <TDataStd_Integer.hxx>
#include <TDataStd_Name.hxx>
#include <TDF_ChildIterator.hxx>
#include <TDocStd_Application.hxx>
#include <Standard_Failure.hxx>
#include <TCollection_AsciiString.hxx>
#include <TCollection_ExtendedString.hxx>

#include <QByteArray>
#include <QString>

#include <sstream>

namespace occad
{
namespace
{
Handle(TDocStd_Application) linksApplication()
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

OcafLinks::OcafLinks()
{
  clear();
}

OcafLinks::~OcafLinks() = default;

void OcafLinks::clear()
{
  Handle(TDocStd_Document) aDocument;
  linksApplication()->NewDocument(TCollection_ExtendedString("BinOcaf"), aDocument);
  myDocument = aDocument;
  myLabels.clear();
  myRoot = TDF_Label();
  if (!myDocument.IsNull())
  {
    myRoot = myDocument->Main().NewChild();
    TDataStd_Name::Set(myRoot, TCollection_ExtendedString("References"));
  }
}

TDF_Label OcafLinks::find(const std::string& theKey) const
{
  const auto anIt = myLabels.find(theKey);
  return anIt == myLabels.end() ? TDF_Label() : anIt->second;
}

TDF_Label OcafLinks::findOrCreate(const std::string& theKey)
{
  const TDF_Label anExisting = find(theKey);
  if (!anExisting.IsNull())
  {
    return anExisting;
  }
  if (myRoot.IsNull())
  {
    return {};
  }
  TDF_Label aLabel = myRoot.NewChild();
  TDataStd_Name::Set(aLabel, TCollection_ExtendedString(theKey.c_str()));
  myLabels[theKey] = aLabel;
  return aLabel;
}

void OcafLinks::setReference(const std::string& theKey, Id theBodyId,
                             const TopoName& theName)
{
  const TDF_Label aLabel = findOrCreate(theKey);
  if (aLabel.IsNull())
  {
    return;
  }
  TDataStd_Integer::Set(aLabel, static_cast<Standard_Integer>(theBodyId));
  TDataStd_AsciiString::Set(aLabel, TCollection_AsciiString(theName.c_str()));
}

bool OcafLinks::reference(const std::string& theKey, Id& theBodyId,
                          TopoName& theName) const
{
  const TDF_Label aLabel = find(theKey);
  if (aLabel.IsNull())
  {
    return false;
  }
  Handle(TDataStd_Integer) anId;
  if (!aLabel.FindAttribute(TDataStd_Integer::GetID(), anId) || anId.IsNull())
  {
    return false;
  }
  theBodyId = static_cast<Id>(anId->Get());
  Handle(TDataStd_AsciiString) aName;
  theName.clear();
  if (aLabel.FindAttribute(TDataStd_AsciiString::GetID(), aName)
      && !aName.IsNull())
  {
    theName = aName->Get().ToCString();
  }
  return true;
}

bool OcafLinks::removeReference(const std::string& theKey)
{
  const TDF_Label aLabel = find(theKey);
  if (aLabel.IsNull())
  {
    return false;
  }
  aLabel.ForgetAllAttributes(Standard_True);
  myLabels.erase(theKey);
  return true;
}

QString OcafLinks::toBase64(QString* theError) const
{
  if (myDocument.IsNull())
  {
    return {};
  }
  try
  {
    std::ostringstream aStream;
    const PCDM_StoreStatus aStatus =
        linksApplication()->SaveAs(myDocument, aStream);
    if (aStatus != PCDM_SS_OK)
    {
      if (theError)
      {
        *theError = QStringLiteral("OCAF-ссылки: ошибка сохранения, код %1")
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
    logFailure("OCAF links: SaveAs", theFailure);
    if (theError)
    {
      *theError = QString::fromUtf8(theFailure.GetMessageString());
    }
    return {};
  }
}

bool OcafLinks::fromBase64(const QString& theText, QString* theError)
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
        linksApplication()->Open(aStream, aDocument);
    if (aStatus != PCDM_RS_OK || aDocument.IsNull())
    {
      if (theError)
      {
        *theError = QStringLiteral("OCAF-ссылки: ошибка загрузки, код %1")
                        .arg(static_cast<int>(aStatus));
      }
      return false;
    }

    myDocument = aDocument;
    myLabels.clear();
    myRoot = TDF_Label();
    for (TDF_ChildIterator it(myDocument->Main()); it.More(); it.Next())
    {
      QString aName;
      if (labelName(it.Value(), aName) && aName == QStringLiteral("References"))
      {
        myRoot = it.Value();
        break;
      }
    }
    if (myRoot.IsNull())
    {
      myRoot = myDocument->Main().NewChild();
      TDataStd_Name::Set(myRoot, TCollection_ExtendedString("References"));
    }

    for (TDF_ChildIterator it(myRoot); it.More(); it.Next())
    {
      QString aName;
      if (labelName(it.Value(), aName))
      {
        myLabels[aName.toStdString()] = it.Value();
      }
    }
    return true;
  }
  catch (const Standard_Failure& theFailure)
  {
    logFailure("OCAF links: Open", theFailure);
    if (theError)
    {
      *theError = QString::fromUtf8(theFailure.GetMessageString());
    }
    return false;
  }
}
} // namespace occad
