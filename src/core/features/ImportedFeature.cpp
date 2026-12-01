#include "core/features/ImportedFeature.h"
#include "core/Body.h"
#include "core/Document.h"
#include "core/RebuildContext.h"
#include "core/Types.h"

#include <QFileInfo>
#include <QString>
#include <Standard_ConstructionError.hxx>

namespace occad
{
ImportedFeature::ImportedFeature(Id theId, const Parameters& theParameters)
    : Feature(theId, kTypeId)
{
  parameters() = theParameters;
  if (!parameters().contains("bodyId"))
  {
    parameters().set("bodyId", 0.0);
  }
  if (!parameters().contains("format"))
  {
    parameters().set("format", std::string{});
  }
  if (!parameters().contains("source"))
  {
    parameters().set("source", std::string{});
  }

  if (name().empty())
  {
    setName("Импорт");
  }
}

TopoDS_Shape ImportedFeature::compute(RebuildContext& theContext,
                                      const TopoDS_Shape& theCurrent) const
{
  (void)theCurrent;

  const Document* aDocument = theContext.document();
  if (!aDocument)
  {
    throw Standard_ConstructionError("Нет доступа к документу для импортированной формы");
  }

  const Id aBodyId = static_cast<Id>(parameters().number("bodyId", 0.0));
  const Body* aBody = aDocument->body(aBodyId);
  if (!aBody)
  {
    throw Standard_ConstructionError("Тело импортированной формы не найдено");
  }
  if (!aBody->hasCachedShape())
  {
    throw Standard_ConstructionError("Нет сохранённой геометрии импорта");
  }
  return aBody->cachedShape();
}

QString ImportedFeature::summary() const
{
  const QString aFormat = QString::fromStdString(parameters().text("format", "импорт")).toUpper();
  const QString aSource = QString::fromStdString(parameters().text("source"));
  if (aSource.isEmpty())
  {
    return aFormat;
  }
  return QStringLiteral("%1: %2").arg(aFormat, QFileInfo(aSource).fileName());
}

} // namespace occad
