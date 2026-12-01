#ifndef OCCAD_FILLETFEATURE_H
#define OCCAD_FILLETFEATURE_H

#include "core/Feature.h"
#include "core/TopoHistory.h"

#include <TopoDS_Edge.hxx>

#include <string>
#include <vector>

namespace occad
{
//! Скругление или фаска всех рёбер текущего тела.
//! Параметры: radius, chamfer (bool).
class FilletFeature : public Feature
{
public:
  static constexpr const char* kTypeId = "fillet";

  explicit FilletFeature(Id theId, const Parameters& theParameters = {});

  TopoDS_Shape compute(RebuildContext& theContext,
                       const TopoDS_Shape& theCurrent) const override;
  QString summary() const override;

  //! Сериализовать выбранные рёбра устойчивыми именами текущей формы
  //! (историческая карта тела), с геометрическим запасным вариантом.
  static std::string encodeEdges(const TopoNameMap& theNames,
                                 const TopoDS_Shape& theBody,
                                 const std::vector<TopoDS_Edge>& theEdges);
  //! Геометрический вариант для старых вызовов/тестов.
  static std::string encodeEdges(const TopoDS_Shape& theBody,
                                 const std::vector<TopoDS_Edge>& theEdges);
  //! Найти рёбра по историческим именам или старым геометрическим подписям.
  //! theNames может быть nullptr — тогда работает только геометрия.
  static std::vector<TopoDS_Edge> matchEdges(const TopoNameMap* theNames,
                                             const TopoDS_Shape& theShape,
                                             const std::string& theEncoded,
                                             QString* theError = nullptr);
  static std::vector<TopoDS_Edge> matchEdges(const TopoDS_Shape& theShape,
                                             const std::string& theEncoded,
                                             QString* theError = nullptr);
};

} // namespace occad

#endif // OCCAD_FILLETFEATURE_H
