#ifndef OCCAD_EXCHANGESETTINGSDIALOG_H
#define OCCAD_EXCHANGESETTINGSDIALOG_H

#include "core/ShapeIO.h"

#include <QDialog>

#include <string>

class QCheckBox;
class QComboBox;
class QDialogButtonBox;
class QDoubleSpinBox;

//! Настройки импорта или экспорта для конкретного формата.
class ExchangeSettingsDialog : public QDialog
{
  Q_OBJECT
public:
  enum class Mode
  {
    Import,
    StepExport,
    IgesExport,
    StlExport
  };

  struct Result
  {
    bool autoUnit = true;
    occad::LengthUnit unit = occad::LengthUnit::Millimeter;
    bool mergeRoots = false;
    bool sew = false;
    double sewingTolerance = 0.01;
    std::string stepSchema = "AP214IS";
    bool stlAscii = true;
    double stlLinearDeflection = 0.1;
    double stlAngularDeflection = 30.0;
  };

  explicit ExchangeSettingsDialog(Mode theMode, QWidget* theParent = nullptr);

  Result result() const;

private:
  void updateSewState();

  Mode myMode;
  QComboBox* myUnitCombo = nullptr;
  QComboBox* mySchemaCombo = nullptr;
  QCheckBox* myMergeRoots = nullptr;
  QCheckBox* mySew = nullptr;
  QDoubleSpinBox* mySewTolerance = nullptr;
  QCheckBox* myAscii = nullptr;
  QDoubleSpinBox* myLinearDeflection = nullptr;
  QDoubleSpinBox* myAngularDeflection = nullptr;
};

#endif // OCCAD_EXCHANGESETTINGSDIALOG_H
