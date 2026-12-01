#ifndef OCCAD_OCAFUNDO_H
#define OCCAD_OCAFUNDO_H

#include <QString>

#include <memory>
#include <vector>

namespace occad
{
class Document;

//! Undo/Redo на OCAF-снимках документа.
//! Каждый шаг хранит полноценный BinOcaf-документ в base64.
class OcafUndo
{
public:
  OcafUndo() = default;

  void reset();
  //! Запомнить состояние перед действием.
  bool push(const Document& theDocument, const QString& theLabel);
  bool canUndo() const { return !myUndo.empty(); }
  bool canRedo() const { return !myRedo.empty(); }
  int undoCount() const { return static_cast<int>(myUndo.size()); }
  int redoCount() const { return static_cast<int>(myRedo.size()); }
  QString undoLabel() const;
  QString redoLabel() const;

  //! Восстановить предыдущее состояние; текущее уходит в redo.
  std::unique_ptr<Document> undo(const Document& theCurrent, QString* theLabel = nullptr,
                                 QString* theError = nullptr);
  //! Повторить отменённое состояние.
  std::unique_ptr<Document> redo(const Document& theCurrent, QString* theLabel = nullptr,
                                 QString* theError = nullptr);

private:
  struct Step
  {
    QString label;
    QString ocaf;
  };

  std::vector<Step> myUndo;
  std::vector<Step> myRedo;
  int myLimit = 30;
};

} // namespace occad

#endif // OCCAD_OCAFUNDO_H
