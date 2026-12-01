#ifndef OCCAD_MEASURE_H
#define OCCAD_MEASURE_H

#include <TopoDS_Shape.hxx>
#include <gp_Dir.hxx>
#include <gp_Pnt.hxx>

#include <optional>

namespace occad
{
//! Измеренные характеристики подэлемента.
struct ShapeMeasure
{
  std::optional<gp_Pnt> point;
  std::optional<double> length;
  std::optional<double> area;
  std::optional<double> volume;
  std::optional<double> radius;
  std::optional<gp_Dir> direction;
};

ShapeMeasure measureShape(const TopoDS_Shape& theShape);

//! Расстояние между характерными точками двух элементов.
std::optional<double> measureDistance(const TopoDS_Shape& theFirst,
                                      const TopoDS_Shape& theSecond);

//! Угол между нормалями/касательными, радианы [0, pi/2].
std::optional<double> measureAngle(const TopoDS_Shape& theFirst,
                                   const TopoDS_Shape& theSecond);

} // namespace occad

#endif // OCCAD_MEASURE_H
