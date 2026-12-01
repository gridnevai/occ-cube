#ifndef OCCAD_OCAFHISTORY_H
#define OCCAD_OCAFHISTORY_H

#include "core/TopoHistory.h"
#include "core/Types.h"

#include <TDocStd_Document.hxx>
#include <TDF_Label.hxx>
#include <TopoDS_Shape.hxx>

#include <map>

namespace occad
{
//! OCAF/TNaming-слой истории подэлементов тела.
//! Для каждой фичи создаётся метка, для каждого имени — дочерняя метка
//! с TNaming_NamedShape. TNaming хранит эволюцию old -> new, поэтому
//! имя можно разрешить после изменения вышестоящей геометрии.
class OcafHistory
{
public:
  OcafHistory();
  ~OcafHistory();

  void clear();
  void beginBody(Id theBodyId);

  //! Сохранить OCAF-документ в base64 (BinOcaf).
  QString toBase64(QString* theError = nullptr) const;
  //! Загрузить OCAF-документ из base64 и восстановить индексы меток.
  bool fromBase64(const QString& theText, Id theBodyId,
                  QString* theError = nullptr);

  //! Записать базовую форму (первую фичу тела).
  void recordBase(Id theFeatureId, const TopoDS_Shape& theShape,
                  const TopoNameMap& theNames);
  //! Записать изменение формы фичей.
  void recordFeature(Id theFeatureId, const TopoDS_Shape& theInputShape,
                     const TopoDS_Shape& theOutputShape,
                     const TopoNameMap& theInputNames,
                     const TopoNameMap& theOutputNames);

  //! Найти текущую форму по имени через TNaming.
  TopoDS_Shape resolve(const TopoName& theName) const;

  bool isEmpty() const;
  Handle(TDocStd_Document) document() const { return myDocument; }

private:
  TDF_Label featureLabel(Id theFeatureId);
  TDF_Label nameLabel(Id theFeatureId, const TopoName& theName,
                      const TopoDS_Shape& theShape,
                      const TopoDS_Shape& theContextShape);
  TDF_Label existingNameLabel(const TopoName& theName) const;

  Handle(TDocStd_Document) myDocument;
  TDF_Label myBodyLabel;
  Id myBodyId = InvalidId;
  std::map<Id, TDF_Label> myFeatureLabels;
  std::map<TopoName, TDF_Label> myNameLabels;
};

} // namespace occad

#endif // OCCAD_OCAFHISTORY_H
