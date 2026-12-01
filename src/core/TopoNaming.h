#ifndef OCCAD_TOPONAMING_H
#define OCCAD_TOPONAMING_H

#include <QString>

#include <TopAbs_ShapeEnum.hxx>
#include <TopoDS_Shape.hxx>

#include <vector>

namespace occad
{
//! Устойчивые имена подэлементов тела (грани, рёбра, вершины).
//! Имя содержит тип, топологический индекс, абсолютную геометрию
//! и геометрию, нормализованную по габаритам тела. При перестроении
//! сначала ищется точное совпадение, затем нормализованное, затем
//! используется индекс как запасной вариант.
class TopoNaming
{
public:
  //! Имя подэлемента относительно тела; пустая строка, если элемент не найден.
  static QString describe(const TopoDS_Shape& theBody, const TopoDS_Shape& theSubShape);
  //! Имена всех подэлементов заданного типа.
  static std::vector<QString> describeAll(const TopoDS_Shape& theBody,
                                          TopAbs_ShapeEnum theType);
  //! Найти подэлемент по сохранённому имени.
  static TopoDS_Shape resolve(const TopoDS_Shape& theBody, const QString& theName);

  //! Сериализация списка имён в JSON-массив.
  static QString encode(const std::vector<QString>& theNames);
  static std::vector<QString> decode(const QString& theEncoded);

  //! Короткое имя для интерфейса («Ребро #3»).
  static QString displayName(const QString& theName);
};

} // namespace occad

#endif // OCCAD_TOPONAMING_H
