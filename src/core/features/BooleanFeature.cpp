#include "core/features/BooleanFeature.h"
#include "core/features/BooleanUtils.h"
#include "core/Body.h"
#include "core/Document.h"
#include "core/RebuildContext.h"
#include "core/TopoHistory.h"
#include "core/Types.h"

#include <Standard_ConstructionError.hxx>
#include <TopoDS_Shape.hxx>

#include <QString>

namespace occad
{
BooleanFeature::BooleanFeature(Id theId, const Parameters& theParameters)
    : Feature(theId, kTypeId)
{
  parameters() = theParameters;
  if (!parameters().contains("bodyA"))
  {
    parameters().set("bodyA", 0.0);
  }
  if (!parameters().contains("bodyB"))
  {
    parameters().set("bodyB", 0.0);
  }
  if (!parameters().contains("operation"))
  {
    parameters().set("operation", std::string("fuse"));
  }
  if (!parameters().contains("refine"))
  {
    parameters().set("refine", true);
  }

  if (name().empty())
  {
    setName("Булева операция");
  }
}

TopoDS_Shape BooleanFeature::compute(RebuildContext& theContext,
                                     const TopoDS_Shape& theCurrent) const
{
  (void)theCurrent;

  const Document* aDocument = theContext.document();
  if (!aDocument)
  {
    throw Standard_ConstructionError("Нет доступа к документу для булевой операции");
  }

  const Id aBodyA = static_cast<Id>(parameters().number("bodyA", 0.0));
  const Id aBodyB = static_cast<Id>(parameters().number("bodyB", 0.0));
  const Body* aFirst = aDocument->body(aBodyA);
  const Body* aSecond = aDocument->body(aBodyB);
  if (!aFirst || !aSecond || aBodyA == aBodyB)
  {
    throw Standard_ConstructionError("Не найдены тела для булевой операции");
  }
  if (aFirst->shape().IsNull() || aSecond->shape().IsNull())
  {
    throw Standard_ConstructionError("Одно из тел булевой операции пустое");
  }

  const std::string anOperation = parameters().text("operation", "fuse");
  BooleanOperationType aType = BooleanOperationType::Fuse;
  if (anOperation == "cut")
  {
    aType = BooleanOperationType::Cut;
  }
  else if (anOperation == "common")
  {
    aType = BooleanOperationType::Common;
  }
  else if (anOperation != "fuse")
  {
    throw Standard_ConstructionError("Неизвестная булева операция");
  }

  TopoNameMap aOutputNames;
  const TopoDS_Shape aResult =
      applyBoolean(aFirst->shape(), aSecond->shape(), aType,
                   parameters().boolean("refine", true), id(),
                   &aFirst->topoNames(), &aSecond->topoNames(), aOutputNames);
  theContext.setOutputNames(std::move(aOutputNames));
  return aResult;
}

QString BooleanFeature::summary() const
{
  const std::string anOperation = parameters().text("operation", "fuse");
  QString aSymbol = QStringLiteral("∪");
  if (anOperation == "cut")
  {
    aSymbol = QStringLiteral("−");
  }
  else if (anOperation == "common")
  {
    aSymbol = QStringLiteral("∩");
  }

  return QStringLiteral("#%1 %2 #%3")
      .arg(static_cast<int>(parameters().number("bodyA", 0.0)))
      .arg(aSymbol)
      .arg(static_cast<int>(parameters().number("bodyB", 0.0)));
}

} // namespace occad
