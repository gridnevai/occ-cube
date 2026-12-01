#ifndef OCCAD_FEATUREEDITDIALOG_H
#define OCCAD_FEATUREEDITDIALOG_H

#include "core/Parameters.h"
#include "core/Types.h"

#include <QDialog>

#include <string>

namespace occad
{
class Body;
class Document;
class Feature;
}

class QCheckBox;
class QComboBox;
class QDialogButtonBox;
class QDoubleSpinBox;
class QGroupBox;
class QLabel;
class QSpinBox;

//! Единый редактор параметров для коробки, скругления/фаски,
//! массива и булевой операции.
class FeatureEditDialog : public QDialog
{
  Q_OBJECT
public:
  FeatureEditDialog(const occad::Document& theDocument,
                    const occad::Body& theBody,
                    const occad::Feature& theFeature,
                    QWidget* theParent = nullptr);

  //! Поддерживается ли редактирование параметров этой операции.
  static bool supports(const occad::Feature& theFeature);

  //! Итоговые параметры операции.
  occad::Parameters parameters() const;

private:
  enum class Mode
  {
    Box,
    Fillet,
    Pattern,
    Boolean,
    Unsupported
  };

  void updatePatternState();
  void updateOkState();

  const occad::Document& myDocument;
  occad::Id myBodyId = 0;
  Mode myMode = Mode::Unsupported;
  occad::Parameters myParameters;

  QDoubleSpinBox* myDx = nullptr;
  QDoubleSpinBox* myDy = nullptr;
  QDoubleSpinBox* myDz = nullptr;
  QCheckBox* myBoxPosition = nullptr;
  QDoubleSpinBox* myX = nullptr;
  QDoubleSpinBox* myY = nullptr;
  QDoubleSpinBox* myZ = nullptr;

  QDoubleSpinBox* myRadius = nullptr;
  QCheckBox* myChamfer = nullptr;
  QCheckBox* myAllEdges = nullptr;

  QComboBox* myPatternMode = nullptr;
  QSpinBox* myCount = nullptr;
  QGroupBox* myLinearGroup = nullptr;
  QDoubleSpinBox* myPatternDx = nullptr;
  QDoubleSpinBox* myPatternDy = nullptr;
  QDoubleSpinBox* myPatternDz = nullptr;
  QGroupBox* myCircularGroup = nullptr;
  QDoubleSpinBox* myAngle = nullptr;
  QComboBox* myAxis = nullptr;
  QDoubleSpinBox* myCenterX = nullptr;
  QDoubleSpinBox* myCenterY = nullptr;
  QDoubleSpinBox* myCenterZ = nullptr;

  QComboBox* myBodyA = nullptr;
  QComboBox* myBodyB = nullptr;
  QComboBox* myBooleanOperation = nullptr;
  QCheckBox* myRefine = nullptr;

  QLabel* myHint = nullptr;
  QDialogButtonBox* myButtons = nullptr;
};

#endif // OCCAD_FEATUREEDITDIALOG_H
