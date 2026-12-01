#include "core/Parameters.h"
#include "core/Log.h"

#include <QString>

#include <type_traits>

namespace occad
{
void Parameters::set(const std::string& theKey, ParameterValue theValue)
{
  myValues[theKey] = std::move(theValue);
}

void Parameters::remove(const std::string& theKey)
{
  myValues.erase(theKey);
}

bool Parameters::contains(const std::string& theKey) const
{
  return myValues.find(theKey) != myValues.end();
}

std::optional<ParameterValue> Parameters::find(const std::string& theKey) const
{
  const auto anIt = myValues.find(theKey);
  if (anIt == myValues.end())
  {
    return std::nullopt;
  }
  return anIt->second;
}

double Parameters::number(const std::string& theKey, double theDefault) const
{
  const auto aValue = find(theKey);
  if (!aValue)
  {
    return theDefault;
  }
  if (const auto* aDouble = std::get_if<double>(&*aValue))
  {
    return *aDouble;
  }
  if (const auto* anInt = std::get_if<int>(&*aValue))
  {
    return static_cast<double>(*anInt);
  }
  if (const auto* aBool = std::get_if<bool>(&*aValue))
  {
    return *aBool ? 1.0 : 0.0;
  }
  qCWarning(occadLog) << "Параметр" << QString::fromStdString(theKey)
                      << "не является числом, используется значение по умолчанию" << theDefault;
  return theDefault;
}

int Parameters::integer(const std::string& theKey, int theDefault) const
{
  return static_cast<int>(number(theKey, static_cast<double>(theDefault)));
}

bool Parameters::boolean(const std::string& theKey, bool theDefault) const
{
  const auto aValue = find(theKey);
  if (!aValue)
  {
    return theDefault;
  }
  if (const auto* aBool = std::get_if<bool>(&*aValue))
  {
    return *aBool;
  }
  return number(theKey, theDefault ? 1.0 : 0.0) != 0.0;
}

std::string Parameters::text(const std::string& theKey, const std::string& theDefault) const
{
  const auto aValue = find(theKey);
  if (!aValue)
  {
    return theDefault;
  }
  if (const auto* aText = std::get_if<std::string>(&*aValue))
  {
    return *aText;
  }
  return theDefault;
}

QJsonObject Parameters::toJson() const
{
  QJsonObject aJson;
  for (const auto& [aKey, aValue] : myValues)
  {
    const QString aName = QString::fromStdString(aKey);
    std::visit(
        [&aJson, &aName](const auto& theValue)
        {
          using T = std::decay_t<decltype(theValue)>;
          if constexpr (std::is_same_v<T, std::string>)
          {
            aJson[aName] = QString::fromStdString(theValue);
          }
          else
          {
            aJson[aName] = theValue;
          }
        },
        aValue);
  }
  return aJson;
}

Parameters Parameters::fromJson(const QJsonObject& theJson)
{
  Parameters aParameters;
  for (auto anIt = theJson.begin(); anIt != theJson.end(); ++anIt)
  {
    const std::string aKey = anIt.key().toStdString();
    const QJsonValue aValue = anIt.value();
    if (aValue.isBool())
    {
      aParameters.set(aKey, aValue.toBool());
    }
    else if (aValue.isString())
    {
      aParameters.set(aKey, aValue.toString().toStdString());
    }
    else if (aValue.isDouble())
    {
      aParameters.set(aKey, aValue.toDouble());
    }
    else
    {
      qCWarning(occadLog) << "Пропущен параметр" << anIt.key() << "неподдерживаемого типа";
    }
  }
  return aParameters;
}

} // namespace occad
