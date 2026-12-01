#ifndef OCCAD_PATTERNDIALOG_H
#define OCCAD_PATTERNDIALOG_H

#include "core/Types.h"

#include <QDialog>

#include <string>

namespace occad
{
class Document;
}

class QComboBox;
class QDialogButtonBox;
class QDoubleSpinBox;
class QGroupBox;
class QSpinBox;

//! Диалог массива: линейный шаг по X/Y/Z или круговой вокруг оси.
class PatternDialog : public QDialog
{
  Q_OBJECT
public:
  struct Result
  {
    occad::Id bodyId = occad::InvalidId;
    std::string mode = "linear";
    int count = 3;
    double dx = 20.0;
    double dy = 0.0;
    double dz = 0.0;
    double angle = 360.0;
    std::string axis = "z";
    double centerX = 0.0;
    double centerY = 0.0;
    double centerZ = 0.0;
  };

  explicit PatternDialog(const occad::Document& theDocument,
                         occad::Id thePreferredBody = occad::InvalidId,
                         QWidget* theParent = nullptr);

  Result result() const;

private:
  void updateModeState();

  const occad::Document& myDocument;
  QComboBox* myBodyCombo = nullptr;
  QComboBox* myModeCombo = nullptr;
  QSpinBox* myCount = nullptr;
  QGroupBox* myLinearGroup = nullptr;
  QDoubleSpinBox* myDx = nullptr;
  QDoubleSpinBox* myDy = nullptr;
  QDoubleSpinBox* myDz = nullptr;
  QGroupBox* myCircularGroup = nullptr;
  QDoubleSpinBox* myAngle = nullptr;
  QComboBox* myAxisCombo = nullptr;
  QDoubleSpinBox* myCenterX = nullptr;
  QDoubleSpinBox* myCenterY = nullptr;
  QDoubleSpinBox* myCenterZ = nullptr;
  QDialogButtonBox* myButtons = nullptr;
};

#endif // OCCAD_PATTERNDIALOG_H
