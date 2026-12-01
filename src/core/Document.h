#ifndef OCCAD_DOCUMENT_H
#define OCCAD_DOCUMENT_H

#include "core/Body.h"
#include "core/OcafLinks.h"
#include "core/RebuildResult.h"
#include "core/Sketch.h"
#include "core/Types.h"

#include <QJsonObject>
#include <QString>

#include <memory>
#include <string>
#include <utility>
#include <vector>

namespace occad
{
class RebuildContext;

//! Документ CAD: набор тел и сквозной генератор идентификаторов.
//! Источник истины — дерево фич; форма каждый раз перестраивается.
class Document
{
public:
  static constexpr int kFormatVersion = 1;
  static constexpr const char* kFormatName = "occcad";

  Document();
  explicit Document(std::string theName);

  const std::string& name() const { return myName; }
  void setName(std::string theName) { myName = std::move(theName); }

  Body& addBody(std::string theName);
  Body& addBody(std::unique_ptr<Body> theBody);
  Body* body(Id theId);
  const Body* body(Id theId) const;
  const std::vector<std::unique_ptr<Body>>& bodies() const { return myBodies; }

  Sketch& addSketch(std::string theName, const gp_Ax3& thePlane);
  //! Привязать эскиз к грани и сохранить ссылку в OCAF-хранилище.
  void bindSketchToFace(Id theSketchId, Id theBodyId, const TopoName& theName,
                        const std::string& theFallback = {});
  Sketch* sketch(Id theId);
  const Sketch* sketch(Id theId) const;
  const std::vector<std::unique_ptr<Sketch>>& sketches() const { return mySketches; }

  //! Ссылки между телами/эскизами в OCAF-формате.
  const OcafLinks& ocafLinks() const { return myOcafLinks; }

  std::size_t featureCount() const;

  //! Следующий свободный идентификатор для новой фичи/тела.
  Id nextId();

  RebuildResult rebuild(RebuildContext& theContext);

  //! Сериализовать модель документа в OCAF-документ (BinOcaf, base64).
  QString toOcafBase64(QString* theError = nullptr) const;
  //! Восстановить документ из OCAF-модели.
  static std::unique_ptr<Document> fromOcafBase64(const QString& theText,
                                                  QString* theError = nullptr);
  //! Сохранить сырой BinOcaf-файл (.xbf).
  bool saveOcaf(const QString& thePath, QString* theError = nullptr) const;

  QJsonObject toJson() const;
  static std::unique_ptr<Document> fromJson(const QJsonObject& theJson,
                                            QString* theError = nullptr);

  //! Сохранить документ (JSON + встроенный BREP-кэш каждого тела).
  bool save(const QString& thePath, QString* theError = nullptr) const;
  //! Загрузить документ из файла.
  static std::unique_ptr<Document> load(const QString& thePath,
                                        QString* theError = nullptr);

private:
  bool updateBoundSketchPlanes();

  std::string myName;
  Id myNextId = 1;
  std::vector<std::unique_ptr<Body>> myBodies;
  std::vector<std::unique_ptr<Sketch>> mySketches;
  OcafLinks myOcafLinks;
};

} // namespace occad

#endif // OCCAD_DOCUMENT_H
