#include "core/OcafUndo.h"

#include "core/Document.h"

namespace occad
{
void OcafUndo::reset()
{
  myUndo.clear();
  myRedo.clear();
}

bool OcafUndo::push(const Document& theDocument, const QString& theLabel)
{
  QString anError;
  const QString anOcaf = theDocument.toOcafBase64(&anError);
  if (anOcaf.isEmpty())
  {
    return false;
  }
  if (!myUndo.empty() && myUndo.back().ocaf == anOcaf)
  {
    return false;
  }
  myRedo.clear();
  myUndo.push_back({theLabel, anOcaf});
  while (static_cast<int>(myUndo.size()) > myLimit)
  {
    myUndo.erase(myUndo.begin());
  }
  return true;
}

QString OcafUndo::undoLabel() const
{
  return myUndo.empty() ? QString() : myUndo.back().label;
}

QString OcafUndo::redoLabel() const
{
  return myRedo.empty() ? QString() : myRedo.back().label;
}

std::unique_ptr<Document> OcafUndo::undo(const Document& theCurrent, QString* theLabel,
                                         QString* theError)
{
  if (myUndo.empty())
  {
    if (theError)
    {
      *theError = QStringLiteral("Нечего отменять");
    }
    return nullptr;
  }

  QString anError;
  const QString aCurrent = theCurrent.toOcafBase64(&anError);
  if (aCurrent.isEmpty())
  {
    if (theError)
    {
      *theError = anError;
    }
    return nullptr;
  }

  const Step aStep = myUndo.back();
  std::unique_ptr<Document> aDocument =
      Document::fromOcafBase64(aStep.ocaf, theError);
  if (!aDocument)
  {
    return nullptr;
  }

  myRedo.push_back({aStep.label, aCurrent});
  myUndo.pop_back();
  if (theLabel)
  {
    *theLabel = aStep.label;
  }
  return aDocument;
}

std::unique_ptr<Document> OcafUndo::redo(const Document& theCurrent, QString* theLabel,
                                         QString* theError)
{
  if (myRedo.empty())
  {
    if (theError)
    {
      *theError = QStringLiteral("Нечего повторять");
    }
    return nullptr;
  }

  QString anError;
  const QString aCurrent = theCurrent.toOcafBase64(&anError);
  if (aCurrent.isEmpty())
  {
    if (theError)
    {
      *theError = anError;
    }
    return nullptr;
  }

  const Step aStep = myRedo.back();
  std::unique_ptr<Document> aDocument =
      Document::fromOcafBase64(aStep.ocaf, theError);
  if (!aDocument)
  {
    return nullptr;
  }

  myUndo.push_back({aStep.label, aCurrent});
  myRedo.pop_back();
  if (theLabel)
  {
    *theLabel = aStep.label;
  }
  return aDocument;
}
} // namespace occad
