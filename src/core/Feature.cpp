#include "core/Feature.h"

#include <QString>

namespace occad
{
Feature::Feature(Id theId, std::string theTypeId)
    : myId(theId)
    , myTypeId(std::move(theTypeId))
{
}

QJsonObject Feature::toJson() const
{
  QJsonObject aJson;
  aJson["id"] = static_cast<double>(myId);
  aJson["type"] = QString::fromStdString(myTypeId);
  aJson["name"] = QString::fromStdString(myName);
  aJson["suppressed"] = mySuppressed;
  aJson["parameters"] = myParameters.toJson();
  return aJson;
}

} // namespace occad
