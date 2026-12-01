#ifndef OCCAD_TYPES_H
#define OCCAD_TYPES_H

#include <cstdint>
#include <string>

namespace occad
{
//! Идентификатор объекта документа. Уникален в пределах документа.
using Id = std::uint64_t;

constexpr Id InvalidId = 0;

//! Единицы и допуски ядра. Внутри всё хранится в миллиметрах.
namespace units
{
constexpr double Millimeter = 1.0;
constexpr double Tolerance = 1.0e-7;
} // namespace units

} // namespace occad

#endif // OCCAD_TYPES_H
