#include "core/FeatureRegistry.h"
#include "core/Log.h"
#include "core/features/BooleanFeature.h"
#include "core/features/BoxFeature.h"
#include "core/features/ExtrudeFeature.h"
#include "core/features/FilletFeature.h"
#include "core/features/ImportedFeature.h"
#include "core/features/PatternFeature.h"

#include <QString>

namespace occad
{
FeatureRegistry& FeatureRegistry::instance()
{
  static FeatureRegistry aRegistry;
  return aRegistry;
}

FeatureRegistry::FeatureRegistry()
{
  registerType(BoxFeature::kTypeId,
               [](Id theId, const QJsonObject& theParameters)
               {
                 return std::make_unique<BoxFeature>(theId,
                                                     Parameters::fromJson(theParameters));
               });
  registerType(ExtrudeFeature::kTypeId,
               [](Id theId, const QJsonObject& theParameters)
               {
                 return std::make_unique<ExtrudeFeature>(theId,
                                                         Parameters::fromJson(theParameters));
               });
  registerType(BooleanFeature::kTypeId,
               [](Id theId, const QJsonObject& theParameters)
               {
                 return std::make_unique<BooleanFeature>(theId,
                                                         Parameters::fromJson(theParameters));
               });
  registerType(FilletFeature::kTypeId,
               [](Id theId, const QJsonObject& theParameters)
               {
                 return std::make_unique<FilletFeature>(theId,
                                                        Parameters::fromJson(theParameters));
               });
  registerType(ImportedFeature::kTypeId,
               [](Id theId, const QJsonObject& theParameters)
               {
                 return std::make_unique<ImportedFeature>(theId,
                                                          Parameters::fromJson(theParameters));
               });
  registerType(PatternFeature::kTypeId,
               [](Id theId, const QJsonObject& theParameters)
               {
                 return std::make_unique<PatternFeature>(theId,
                                                         Parameters::fromJson(theParameters));
               });
}

void FeatureRegistry::registerType(const std::string& theTypeId, Factory theFactory)
{
  if (theTypeId.empty() || !theFactory)
  {
    qCWarning(occadLog) << "Попытка зарегистрировать некорректный тип фичи";
    return;
  }
  myFactories[theTypeId] = std::move(theFactory);
}

bool FeatureRegistry::contains(const std::string& theTypeId) const
{
  return myFactories.find(theTypeId) != myFactories.end();
}

std::vector<std::string> FeatureRegistry::typeIds() const
{
  std::vector<std::string> aTypes;
  aTypes.reserve(myFactories.size());
  for (const auto& [aTypeId, aFactory] : myFactories)
  {
    aTypes.push_back(aTypeId);
  }
  return aTypes;
}

std::unique_ptr<Feature> FeatureRegistry::create(const std::string& theTypeId, Id theId) const
{
  const auto anIt = myFactories.find(theTypeId);
  if (anIt == myFactories.end())
  {
    qCWarning(occadLog) << "Неизвестный тип фичи:" << QString::fromStdString(theTypeId);
    return nullptr;
  }
  return anIt->second(theId, QJsonObject{});
}

std::unique_ptr<Feature> FeatureRegistry::create(const QJsonObject& theJson) const
{
  const std::string aTypeId = theJson.value("type").toString().toStdString();
  const Id anId = static_cast<Id>(theJson.value("id").toDouble());
  if (aTypeId.empty() || anId == InvalidId)
  {
    qCWarning(occadLog) << "Некорректное JSON-описание фичи";
    return nullptr;
  }

  std::unique_ptr<Feature> aFeature =
      create(aTypeId, anId); // параметры по умолчанию, затем накладываем JSON
  if (!aFeature)
  {
    return nullptr;
  }

  // Накладываем параметры из JSON на значения по умолчанию,
  // чтобы новые поля формата не терялись при загрузке старых файлов.
  const Parameters aParams =
      Parameters::fromJson(theJson.value("parameters").toObject());
  for (const auto& [aKey, aValue] : aParams.values())
  {
    aFeature->parameters().set(aKey, aValue);
  }
  const QString aName = theJson.value("name").toString();
  if (!aName.isEmpty())
  {
    aFeature->setName(aName.toStdString());
  }
  aFeature->setSuppressed(theJson.value("suppressed").toBool(false));
  return aFeature;
}

} // namespace occad
