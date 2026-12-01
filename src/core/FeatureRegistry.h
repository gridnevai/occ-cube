#ifndef OCCAD_FEATUREREGISTRY_H
#define OCCAD_FEATUREREGISTRY_H

#include "core/Feature.h"

#include <QJsonObject>

#include <functional>
#include <map>
#include <memory>
#include <string>
#include <vector>

namespace occad
{
//! Реестр типов фич. Позволяет создавать операции по строковому типу
//! (из JSON, из интерфейса) без жёстких зависимостей между слоями.
class FeatureRegistry
{
public:
  using Factory = std::function<std::unique_ptr<Feature>(Id, const QJsonObject&)>;

  static FeatureRegistry& instance();

  void registerType(const std::string& theTypeId, Factory theFactory);
  bool contains(const std::string& theTypeId) const;
  std::vector<std::string> typeIds() const;

  //! Создать фичу с параметрами по умолчанию.
  std::unique_ptr<Feature> create(const std::string& theTypeId, Id theId) const;

  //! Создать фичу из JSON-описания (id, type, name, suppressed, parameters).
  std::unique_ptr<Feature> create(const QJsonObject& theJson) const;

private:
  FeatureRegistry();
  FeatureRegistry(const FeatureRegistry&) = delete;
  FeatureRegistry& operator=(const FeatureRegistry&) = delete;

  std::map<std::string, Factory> myFactories;
};

} // namespace occad

#endif // OCCAD_FEATUREREGISTRY_H
