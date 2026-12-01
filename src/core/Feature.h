#ifndef OCCAD_FEATURE_H
#define OCCAD_FEATURE_H

#include "core/Parameters.h"
#include "core/Types.h"

#include <QJsonObject>
#include <QString>

#include <TopoDS_Shape.hxx>

#include <string>
#include <utility>

namespace occad
{
class RebuildContext;

//! Базовая операция дерева построения.
//! Каждая фича получает форму предыдущей операции и возвращает новую.
//! Базовая фича (например, коробка) предыдущую форму игнорирует.
class Feature
{
public:
  Feature(Id theId, std::string theTypeId);
  virtual ~Feature() = default;

  Id id() const { return myId; }
  const std::string& typeId() const { return myTypeId; }

  const std::string& name() const { return myName; }
  void setName(std::string theName) { myName = std::move(theName); }

  bool isSuppressed() const { return mySuppressed; }
  void setSuppressed(bool theSuppressed) { mySuppressed = theSuppressed; }

  Parameters& parameters() { return myParameters; }
  const Parameters& parameters() const { return myParameters; }

  //! Построить форму. Может бросить исключение OCCT/std — его ловит Body.
  virtual TopoDS_Shape compute(RebuildContext& theContext,
                               const TopoDS_Shape& theCurrent) const = 0;

  //! Краткое описание параметров для дерева документа.
  virtual QString summary() const { return {}; }

  //! Сериализация: id, type, name, suppressed, parameters.
  virtual QJsonObject toJson() const;

private:
  Id myId;
  std::string myTypeId;
  std::string myName;
  bool mySuppressed = false;
  Parameters myParameters;
};

} // namespace occad

#endif // OCCAD_FEATURE_H
