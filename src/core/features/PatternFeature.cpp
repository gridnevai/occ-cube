#include "core/features/PatternFeature.h"
#include "core/features/BooleanUtils.h"
#include "core/RebuildContext.h"
#include "core/TopoHistory.h"
#include "core/Types.h"

#include <BRepBndLib.hxx>
#include <BRepBuilderAPI_Transform.hxx>
#include <BRep_Builder.hxx>
#include <Bnd_Box.hxx>
#include <Standard_ConstructionError.hxx>
#include <gp_Ax1.hxx>
#include <gp_Dir.hxx>
#include <gp_Trsf.hxx>
#include <gp_Vec.hxx>
#include <TopExp_Explorer.hxx>
#include <TopoDS_Compound.hxx>

#include <algorithm>
#include <cmath>
#include <utility>

namespace occad
{
namespace
{
void appendSolids(BRep_Builder& theBuilder, TopoDS_Compound& theCompound,
                  const TopoDS_Shape& theShape)
{
  bool hasSolid = false;
  for (TopExp_Explorer anExplorer(theShape, TopAbs_SOLID); anExplorer.More();
       anExplorer.Next())
  {
    theBuilder.Add(theCompound, anExplorer.Current());
    hasSolid = true;
  }
  if (!hasSolid)
  {
    theBuilder.Add(theCompound, theShape);
  }
}
} // namespace

PatternFeature::PatternFeature(Id theId, const Parameters& theParameters)
    : Feature(theId, kTypeId)
{
  parameters() = theParameters;
  if (!parameters().contains("mode"))
  {
    parameters().set("mode", std::string("linear"));
  }
  if (!parameters().contains("count"))
  {
    parameters().set("count", 3.0);
  }
  if (!parameters().contains("dx"))
  {
    parameters().set("dx", 20.0);
  }
  if (!parameters().contains("dy"))
  {
    parameters().set("dy", 0.0);
  }
  if (!parameters().contains("dz"))
  {
    parameters().set("dz", 0.0);
  }
  if (!parameters().contains("angle"))
  {
    parameters().set("angle", 360.0);
  }
  if (!parameters().contains("axis"))
  {
    parameters().set("axis", std::string("z"));
  }
  for (const char* aKey : {"centerX", "centerY", "centerZ"})
  {
    if (!parameters().contains(aKey))
    {
      parameters().set(aKey, 0.0);
    }
  }

  if (name().empty())
  {
    setName("Массив");
  }
}

TopoDS_Shape PatternFeature::compute(RebuildContext& theContext,
                                     const TopoDS_Shape& theCurrent) const
{
  if (theCurrent.IsNull())
  {
    throw Standard_ConstructionError("Нет тела для массива");
  }

  const int aCount =
      std::clamp(static_cast<int>(std::lround(parameters().number("count", 3.0))), 2, 1000);
  const std::string aMode = parameters().text("mode", "linear");

  gp_Trsf aStepTransform;
  if (aMode == "linear")
  {
    const gp_Vec aStep(parameters().number("dx", 20.0),
                       parameters().number("dy", 0.0),
                       parameters().number("dz", 0.0));
    if (aStep.Magnitude() <= units::Tolerance)
    {
      throw Standard_ConstructionError("Шаг линейного массива не должен быть нулевым");
    }
    aStepTransform.SetTranslation(aStep);
  }
  else if (aMode == "circular")
  {
    const double anAngle = parameters().number("angle", 360.0);
    if (std::abs(anAngle) <= units::Tolerance)
    {
      throw Standard_ConstructionError("Угол кругового массива не должен быть нулевым");
    }

    const std::string anAxis = parameters().text("axis", "z");
    gp_Dir aDirection(0.0, 0.0, 1.0);
    if (anAxis == "x")
    {
      aDirection = gp_Dir(1.0, 0.0, 0.0);
    }
    else if (anAxis == "y")
    {
      aDirection = gp_Dir(0.0, 1.0, 0.0);
    }
    else if (anAxis != "z")
    {
      throw Standard_ConstructionError("Неизвестная ось кругового массива");
    }

    const gp_Pnt aCenter(parameters().number("centerX", 0.0),
                         parameters().number("centerY", 0.0),
                         parameters().number("centerZ", 0.0));
    // Полный круг распределяет экземпляры равномерно, иначе угол
    // задаёт положение последнего экземпляра.
    const double aStepAngle =
        (std::abs(std::abs(anAngle) - 360.0) < 1.0e-9)
            ? anAngle / static_cast<double>(aCount)
            : anAngle / static_cast<double>(aCount - 1);
    aStepTransform.SetRotation(gp_Ax1(aCenter, aDirection),
                               aStepAngle * 3.14159265358979323846 / 180.0);
  }
  else
  {
    throw Standard_ConstructionError("Неизвестный тип массива");
  }

  TopoDS_Shape aResult = theCurrent;
  for (int i = 1; i < aCount; ++i)
  {
    gp_Trsf aTransform;
    if (aMode == "linear")
    {
      const gp_Vec aStep(parameters().number("dx", 20.0),
                         parameters().number("dy", 0.0),
                         parameters().number("dz", 0.0));
      aTransform.SetTranslation(aStep * static_cast<double>(i));
    }
    else
    {
      // Накопленное преобразование шага.
      gp_Trsf aRotation = aStepTransform;
      gp_Trsf anAccumulated;
      for (int k = 0; k < i; ++k)
      {
        anAccumulated = aRotation * anAccumulated;
      }
      aTransform = anAccumulated;
    }

    BRepBuilderAPI_Transform aMover(theCurrent, aTransform, Standard_True);
    if (!aMover.IsDone() || aMover.Shape().IsNull())
    {
      throw Standard_ConstructionError("Не удалось построить экземпляр массива");
    }

    // Разрозненные экземпляры не нужно прогонять через булеву операцию:
    // достаточно compound. Это заметно ускоряет большие массивы.
    Bnd_Box aResultBox;
    BRepBndLib::Add(aResult, aResultBox);
    Bnd_Box aCopyBox;
    BRepBndLib::Add(aMover.Shape(), aCopyBox);
    if (aResultBox.IsOut(aCopyBox))
    {
      TopoDS_Compound aCompound;
      BRep_Builder aBuilder;
      aBuilder.MakeCompound(aCompound);
      appendSolids(aBuilder, aCompound, aResult);
      appendSolids(aBuilder, aCompound, aMover.Shape());
      aResult = aCompound;
    }
    else
    {
      aResult = applyBoolean(aResult, aMover.Shape(), BooleanOperationType::Fuse, true);
    }
  }

  TopoNameMap aNames;
  if (const TopoNameMap* anInputNames = theContext.inputNames())
  {
    propagateUnchanged(theCurrent, aResult, id(), *anInputNames, aNames);
  }
  else
  {
    assignBaseNames(id(), aResult, aNames);
  }
  theContext.setOutputNames(std::move(aNames));
  return aResult;
}

QString PatternFeature::summary() const
{
  const int aCount =
      static_cast<int>(std::lround(parameters().number("count", 3.0)));
  if (parameters().text("mode", "linear") == "circular")
  {
    return QStringLiteral("Круговой ×%1, %2°")
        .arg(aCount)
        .arg(QString::number(parameters().number("angle", 360.0), 'g', 6));
  }

  const QString aStep =
      QStringLiteral("%1; %2; %3")
          .arg(QString::number(parameters().number("dx", 20.0), 'g', 6),
               QString::number(parameters().number("dy", 0.0), 'g', 6),
               QString::number(parameters().number("dz", 0.0), 'g', 6));
  return QStringLiteral("Линейный ×%1, (%2) мм").arg(aCount).arg(aStep);
}

} // namespace occad
