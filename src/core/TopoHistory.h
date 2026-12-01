#ifndef OCCAD_TOPOHISTORY_H
#define OCCAD_TOPOHISTORY_H

#include "core/Types.h"

#include <QJsonArray>

#include <TopoDS_Shape.hxx>

#include <map>
#include <string>
#include <vector>

class BRepBuilderAPI_MakeShape;

namespace occad
{
//! Карта устойчивых имён подэлементов текущей формы тела.
//! Имя — строка вида "F3:E5" (фича 3, ребро с индексом 5 в её результате).
using TopoName = std::string;

class TopoNameMap
{
public:
  void add(const TopoName& theName, const TopoDS_Shape& theShape);
  void merge(const TopoNameMap& theOther);
  void clear() { myEntries.clear(); }

  const std::vector<TopoDS_Shape>* find(const TopoName& theName) const;
  TopoDS_Shape first(const TopoName& theName) const;
  TopoName nameOf(const TopoDS_Shape& theShape) const;
  bool contains(const TopoName& theName) const { return myEntries.count(theName) != 0; }
  bool empty() const { return myEntries.empty(); }

  const std::map<TopoName, std::vector<TopoDS_Shape>>& entries() const
  {
    return myEntries;
  }

private:
  std::map<TopoName, std::vector<TopoDS_Shape>> myEntries;
};

//! Назначить имена подэлементам базовой фичи (коробка/импорт/выдавливание).
void assignBaseNames(Id theFeatureId, const TopoDS_Shape& theShape,
                     TopoNameMap& theNames);

//! Передать имена через модифицирующую операцию по её истории.
//! Новые элементы результата получают имена по фиче и индексу.
void propagateNames(BRepBuilderAPI_MakeShape& theHistory,
                    const TopoDS_Shape& theOutputShape,
                    Id theFeatureId,
                    const TopoNameMap& theInputNames,
                    TopoNameMap& theOutputNames);

//! Перенести имена без истории: совпадающие TShape сохраняют имя,
//! остальные элементы результата получают базовые имена.
void propagateUnchanged(const TopoDS_Shape& theInputShape,
                        const TopoDS_Shape& theOutputShape,
                        Id theFeatureId,
                        const TopoNameMap& theInputNames,
                        TopoNameMap& theOutputNames);

//! Сериализовать карту имён в JSON (тип + топологический индекс).
QJsonArray topoNamesToJson(const TopoNameMap& theNames,
                           const TopoDS_Shape& theShape);
//! Восстановить карту имён по JSON и геометрии тела.
void topoNamesFromJson(const QJsonArray& theJson, const TopoDS_Shape& theShape,
                       TopoNameMap& theNames);

} // namespace occad

#endif // OCCAD_TOPOHISTORY_H
