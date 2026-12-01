#ifndef OCCAD_EXTRUDEDIALOG_H
#define OCCAD_EXTRUDEDIALOG_H

#include "core/Types.h"

#include <QDialog>

#include <string>

namespace occad
{
class Document;
}

class QCheckBox;
class QComboBox;
class QDialogButtonBox;
class QDoubleSpinBox;
class QLabel;

//! Диалог выдавливания: эскиз, контур (с отверстиями), глубина,
//! симметрия, операция (новое тело / объединение / вырезание).
class ExtrudeDialog : public QDialog
{
  Q_OBJECT
public:
  struct Result
  {
    occad::Id sketchId = occad::InvalidId;
    std::string profileKey;
    double distance = 20.0;
    bool midplane = false;
    std::string operation = "new";
    occad::Id targetBodyId = occad::InvalidId;
  };

  explicit ExtrudeDialog(const occad::Document& theDocument,
                         QWidget* theParent = nullptr);

  Result result() const;
  bool hasProfiles() const;

private:
  void rebuildProfiles();
  void updateOperationState();

  const occad::Document& myDocument;
  QComboBox* mySketchCombo = nullptr;
  QComboBox* myProfileCombo = nullptr;
  QDoubleSpinBox* myDistance = nullptr;
  QCheckBox* myMidplane = nullptr;
  QComboBox* myOperation = nullptr;
  QComboBox* myBodyCombo = nullptr;
  QLabel* myHint = nullptr;
  QDialogButtonBox* myButtons = nullptr;
};

#endif // OCCAD_EXTRUDEDIALOG_H
