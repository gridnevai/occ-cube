#ifndef OCCAD_EXTRUDEEDITDIALOG_H
#define OCCAD_EXTRUDEEDITDIALOG_H

#include "core/Types.h"

#include <QDialog>

#include <string>

namespace occad
{
class Document;
class ExtrudeFeature;
}

class QCheckBox;
class QComboBox;
class QDialogButtonBox;
class QDoubleSpinBox;
class QLabel;

//! Редактирование параметров существующего выдавливания.
class ExtrudeEditDialog : public QDialog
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
  };

  ExtrudeEditDialog(const occad::Document& theDocument,
                    const occad::ExtrudeFeature& theFeature,
                    QWidget* theParent = nullptr);

  Result result() const;

private:
  void rebuildProfiles();

  const occad::Document& myDocument;
  occad::Id myInitialSketch = occad::InvalidId;
  std::string myInitialProfile;
  QComboBox* mySketchCombo = nullptr;
  QComboBox* myProfileCombo = nullptr;
  QDoubleSpinBox* myDistance = nullptr;
  QCheckBox* myMidplane = nullptr;
  QComboBox* myOperation = nullptr;
  QLabel* myHint = nullptr;
  QDialogButtonBox* myButtons = nullptr;
};

#endif // OCCAD_EXTRUDEEDITDIALOG_H
