#include "core/features/BoxFeature.h"
#include "core/RebuildContext.h"
#include "core/Types.h"

#include <BRepPrimAPI_MakeBox.hxx>
#include <Standard_ConstructionError.hxx>
#include <gp_Pnt.hxx>

#include <QString>

namespace occad
{
namespace
{
void setDefault(Parameters& theParameters, const char* theKey, double theValue)
{
  if (!theParameters.contains(theKey))
  {
    theParameters.set(theKey, theValue);
  }
}
} // namespace

BoxFeature::BoxFeature(Id theId, const Parameters& theParameters)
    : Feature(theId, kTypeId)
{
  parameters() = theParameters;
  setDefault(parameters(), "dx", 80.0);
  setDefault(parameters(), "dy", 80.0);
  setDefault(parameters(), "dz", 80.0);

  if (name().empty())
  {
    setName("Коробка");
  }
}

TopoDS_Shape BoxFeature::compute(RebuildContext& theContext,
                                 const TopoDS_Shape& theCurrent) const
{
  (void)theCurrent; // базовая операция не использует предыдущую форму
  (void)theContext;

  const double aDx = parameters().number("dx");
  const double aDy = parameters().number("dy");
  const double aDz = parameters().number("dz");
  if (aDx <= units::Tolerance || aDy <= units::Tolerance || aDz <= units::Tolerance)
  {
    throw Standard_ConstructionError("Размеры коробки должны быть больше нуля");
  }

  const gp_Pnt aCorner(parameters().number("x", -aDx / 2.0),
                       parameters().number("y", -aDy / 2.0),
                       parameters().number("z", -aDz / 2.0));

  return BRepPrimAPI_MakeBox(aCorner, aDx, aDy, aDz).Shape();
}

QString BoxFeature::summary() const
{
  const auto aFormat = [](double theValue)
  {
    return QString::number(theValue, 'g', 6);
  };
  return QStringLiteral("%1 × %2 × %3 мм")
      .arg(aFormat(parameters().number("dx")))
      .arg(aFormat(parameters().number("dy")))
      .arg(aFormat(parameters().number("dz")));
}

} // namespace occad
