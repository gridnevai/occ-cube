#ifndef OCCAD_BODY_H
#define OCCAD_BODY_H

#include "core/Feature.h"
#include "core/OcafHistory.h"
#include "core/RebuildResult.h"
#include "core/TopoHistory.h"
#include "core/Types.h"

#include <QJsonArray>
#include <QJsonObject>

#include <TopoDS_Shape.hxx>

#include <memory>
#include <string>
#include <utility>
#include <vector>

namespace occad
{
class RebuildContext;

//! Тело (деталь): упорядоченная цепочка фич и результат перестроения.
class Body
{
public:
  Body(Id theId, std::string theName);

  Id id() const { return myId; }
  const std::string& name() const { return myName; }
  void setName(std::string theName) { myName = std::move(theName); }

  Feature* addFeature(std::unique_ptr<Feature> theFeature);
  Feature* feature(Id theId);
  const Feature* feature(Id theId) const;
  bool removeFeature(Id theId);

  const std::vector<std::unique_ptr<Feature>>& features() const { return myFeatures; }

  //! Последовательно вычислить все фичи, начиная с пустой формы.
  RebuildResult rebuild(RebuildContext& theContext);

  const TopoDS_Shape& shape() const { return myShape; }
  bool isValid() const { return myValid; }

  //! Устойчивые имена подэлементов, вычисленные при последнем перестроении.
  const TopoNameMap& topoNames() const { return myTopoNames; }
  //! OCAF/TNaming-история последнего перестроения.
  const OcafHistory& ocafHistory() const { return myOcafHistory; }
  //! Сериализовать OCAF-документ в base64.
  QString ocafBase64(QString* theError = nullptr) const;
  //! Загрузить OCAF-документ из base64.
  bool restoreOcaf(const QString& theText, QString* theError = nullptr);
  //! Разрешить имя через OCAF, затем через карту имён.
  TopoDS_Shape resolveTopoName(const TopoName& theName) const;
  //! Восстановить карту имён из JSON и геометрии (BREP-кэша).
  void restoreTopoNames(const QJsonArray& theJson, const TopoDS_Shape& theShape);

  //! Цвет тела (RGB 0..1), импортированный из STEP или заданный вручную.
  bool hasColor() const { return myHasColor; }
  double colorRed() const { return myColorRed; }
  double colorGreen() const { return myColorGreen; }
  double colorBlue() const { return myColorBlue; }
  void setColor(double theRed, double theGreen, double theBlue);
  void clearColor();

  //! Имена слоёв, импортированных из STEP.
  const std::vector<std::string>& layers() const { return myLayers; }
  void setLayers(std::vector<std::string> theLayers) { myLayers = std::move(theLayers); }

  bool isVisible() const { return myVisible; }
  void setVisible(bool theVisible) { myVisible = theVisible; }

  //! BREP-кэш геометрии, сохранённый вместе с документом.
  void setCachedShape(const TopoDS_Shape& theShape) { myCachedShape = theShape; }
  const TopoDS_Shape& cachedShape() const { return myCachedShape; }
  bool hasCachedShape() const { return !myCachedShape.IsNull(); }
  const std::string& error() const { return myError; }

  QJsonObject toJson() const;

private:
  Id myId;
  std::string myName;
  std::vector<std::unique_ptr<Feature>> myFeatures;

  TopoDS_Shape myShape;
  TopoDS_Shape myCachedShape;
  TopoNameMap myTopoNames;
  OcafHistory myOcafHistory;
  bool myHasColor = false;
  double myColorRed = 0.35;
  double myColorGreen = 0.58;
  double myColorBlue = 0.86;
  std::vector<std::string> myLayers;
  bool myValid = false;
  bool myVisible = true;
  std::string myError;
};

} // namespace occad

#endif // OCCAD_BODY_H
