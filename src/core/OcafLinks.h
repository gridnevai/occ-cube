#ifndef OCCAD_OCAFLINKS_H
#define OCCAD_OCAFLINKS_H

#include "core/TopoHistory.h"
#include "core/Types.h"

#include <TDocStd_Document.hxx>
#include <TDF_Label.hxx>

#include <map>
#include <string>

namespace occad
{
//! OCAF-хранилище ссылок между телами.
//! Каждая ссылка — метка с именем, bodyId и именем подэлемента.
class OcafLinks
{
public:
  OcafLinks();
  ~OcafLinks();

  void clear();
  void setReference(const std::string& theKey, Id theBodyId,
                    const TopoName& theName);
  bool reference(const std::string& theKey, Id& theBodyId, TopoName& theName) const;
  bool removeReference(const std::string& theKey);

  bool isEmpty() const { return myLabels.empty(); }
  QString toBase64(QString* theError = nullptr) const;
  bool fromBase64(const QString& theText, QString* theError = nullptr);

private:
  TDF_Label findOrCreate(const std::string& theKey);
  TDF_Label find(const std::string& theKey) const;

  Handle(TDocStd_Document) myDocument;
  TDF_Label myRoot;
  std::map<std::string, TDF_Label> myLabels;
};

} // namespace occad

#endif // OCCAD_OCAFLINKS_H
