#ifndef OCCAD_PARAMETERS_H
#define OCCAD_PARAMETERS_H

#include <QJsonObject>

#include <map>
#include <optional>
#include <string>
#include <variant>

namespace occad
{
//! Значение параметра фичи: число, целое, флаг или строка.
using ParameterValue = std::variant<double, int, bool, std::string>;

//! Набор именованных параметров фичи (размеры, координаты, режимы).
//! Хранится в документе и сериализуется в JSON без потери структуры.
class Parameters
{
public:
  void set(const std::string& theKey, ParameterValue theValue);
  void remove(const std::string& theKey);
  bool contains(const std::string& theKey) const;
  std::optional<ParameterValue> find(const std::string& theKey) const;

  double number(const std::string& theKey, double theDefault = 0.0) const;
  int integer(const std::string& theKey, int theDefault = 0) const;
  bool boolean(const std::string& theKey, bool theDefault = false) const;
  std::string text(const std::string& theKey, const std::string& theDefault = {}) const;

  const std::map<std::string, ParameterValue>& values() const { return myValues; }

  QJsonObject toJson() const;
  static Parameters fromJson(const QJsonObject& theJson);

private:
  std::map<std::string, ParameterValue> myValues;
};

} // namespace occad

#endif // OCCAD_PARAMETERS_H
