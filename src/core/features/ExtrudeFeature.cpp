#include "core/features/ExtrudeFeature.h"
#include "core/features/BooleanUtils.h"
#include "core/Document.h"
#include "core/RebuildContext.h"
#include "core/TopoHistory.h"
#include "core/Sketch.h"
#include "core/Types.h"

#include <BRepBuilderAPI_Transform.hxx>
#include <BRepPrimAPI_MakePrism.hxx>
#include <Standard_ConstructionError.hxx>
#include <TopoDS.hxx>
#include <TopoDS_Face.hxx>
#include <TopoDS_Wire.hxx>
#include <gp_Vec.hxx>

#include <cmath>

namespace occad
{
ExtrudeFeature::ExtrudeFeature(Id theId, const Parameters& theParameters)
    : Feature(theId, kTypeId)
{
  parameters() = theParameters;
  if (!parameters().contains("distance"))
  {
    parameters().set("distance", 20.0);
  }
  if (!parameters().contains("profile"))
  {
    parameters().set("profile", std::string{});
  }
  if (!parameters().contains("sketchId"))
  {
    parameters().set("sketchId", 0.0);
  }
  if (!parameters().contains("combine"))
  {
    parameters().set("combine", false);
  }
  if (!parameters().contains("midplane"))
  {
    parameters().set("midplane", false);
  }
  if (!parameters().contains("operation"))
  {
    parameters().set("operation",
                     std::string(parameters().boolean("combine", false) ? "fuse" : "new"));
  }

  if (name().empty())
  {
    setName("Выдавливание");
  }
}

TopoDS_Shape ExtrudeFeature::compute(RebuildContext& theContext,
                                     const TopoDS_Shape& theCurrent) const
{
  const double aDistance = parameters().number("distance", 20.0);
  if (std::abs(aDistance) <= units::Tolerance)
  {
    throw Standard_ConstructionError("Глубина выдавливания должна быть не равна нулю");
  }

  const Id aSketchId = static_cast<Id>(parameters().number("sketchId", 0.0));
  if (aSketchId == InvalidId)
  {
    throw Standard_ConstructionError("Не указан эскиз для выдавливания");
  }

  const Document* aDocument = theContext.document();
  const Sketch* aSketch = aDocument ? aDocument->sketch(aSketchId) : nullptr;
  if (!aSketch)
  {
    throw Standard_ConstructionError("Эскиз для выдавливания не найден");
  }

  const std::string aProfileKey = parameters().text("profile");
  if (aProfileKey.empty())
  {
    throw Standard_ConstructionError("Не выбран контур эскиза для выдавливания");
  }

  std::string anOperation = parameters().text("operation", "");
  if (anOperation.empty())
  {
    anOperation = parameters().boolean("combine", false) ? "fuse" : "new";
  }

  // При вырезании острова внутри отверстий — это материал, который нужно
  // сохранить, поэтому режущий инструмент строится только по основному
  // региону (внешний контур с отверстиями).
  QString anError;
  const TopoDS_Shape aProfileShape =
      anOperation == "cut" ? TopoDS_Shape(aSketch->buildProfileFace(aProfileKey, &anError))
                           : aSketch->buildProfileShape(aProfileKey, &anError);
  if (aProfileShape.IsNull())
  {
    throw Standard_ConstructionError(anError.toUtf8().constData());
  }

  const gp_Vec aNormal(aSketch->plane().Direction());
  TopoDS_Shape aFace = aProfileShape;
  if (parameters().boolean("midplane", false))
  {
    gp_Trsf aTransform;
    aTransform.SetTranslation(aNormal * (-aDistance / 2.0));
    BRepBuilderAPI_Transform aMover(aFace, aTransform, Standard_True);
    if (!aMover.IsDone())
    {
      throw Standard_ConstructionError("Не удалось сместить контур для выдавливания");
    }
    aFace = aMover.Shape();
  }

  gp_Vec aDirection = aNormal * aDistance;
  BRepPrimAPI_MakePrism aPrism(aFace, aDirection);
  if (!aPrism.IsDone() || aPrism.Shape().IsNull())
  {
    throw Standard_ConstructionError("Не удалось выполнить выдавливание");
  }
  TopoDS_Shape aResult = aPrism.Shape();

  if (anOperation == "fuse" || anOperation == "cut")
  {
    if (theCurrent.IsNull())
    {
      throw Standard_ConstructionError(
          "Нет тела для объединения/вырезания при выдавливании");
    }
    TopoNameMap aToolNames;
    assignBaseNames(id(), aResult, aToolNames);
    TopoNameMap aOutputNames;
    aResult = applyBoolean(theCurrent, aResult,
                           anOperation == "cut" ? BooleanOperationType::Cut
                                                : BooleanOperationType::Fuse,
                           true, id(), theContext.inputNames(), &aToolNames,
                           aOutputNames);
    theContext.setOutputNames(std::move(aOutputNames));
  }
  else if (anOperation != "new")
  {
    throw Standard_ConstructionError("Неизвестная операция выдавливания");
  }
  return aResult;
}

QString ExtrudeFeature::summary() const
{
  const QString aDistance = QString::number(parameters().number("distance", 20.0), 'g', 6);
  return parameters().boolean("midplane", false)
             ? QStringLiteral("↔ %1 мм").arg(aDistance)
             : QStringLiteral("%1 мм").arg(aDistance);
}

} // namespace occad
