#ifndef OCCAD_CONSTRAINTDIALOG_H
#define OCCAD_CONSTRAINTDIALOG_H

#include "core/Sketch.h"

#include <QDialog>

class QComboBox;
class QDialogButtonBox;
class QDoubleSpinBox;
class QLabel;

//! Диалог добавления геометрического ограничения к элементам эскиза.
class ConstraintDialog : public QDialog
{
  Q_OBJECT
public:
  enum class Kind
  {
    Parallel,
    Perpendicular,
    EqualLength,
    Angle,
    PointOnLine,
    PointOnCircle,
    TangentLineCircle,
    Symmetric,
    Diameter,
    EqualRadius,
    Radius,
    PointOnArc,
    TangentLineArc,
    TangentArcArc,
    PointOnSpline,
    TangentLineSpline,
    TangentLineSplineEnd,
    SplineG1,
    SplineG2
  };

  explicit ConstraintDialog(const occad::Sketch& theSketch, QWidget* theParent = nullptr);

  //! Применить выбранное ограничение к эскизу.
  bool apply(occad::Sketch& theSketch, QString* theError = nullptr) const;

private:
  enum class Slot
  {
    None,
    Line,
    Point,
    Circle,
    Arc,
    Round,
    Spline
  };

  void updateRows();
  void populateCombo(QComboBox* theCombo, Slot theSlot);
  void updateOkState();
  occad::Id comboId(const QComboBox* theCombo) const;

  const occad::Sketch& mySketch;
  QComboBox* myType = nullptr;
  QComboBox* myA = nullptr;
  QComboBox* myB = nullptr;
  QComboBox* myC = nullptr;
  QLabel* myLabelA = nullptr;
  QLabel* myLabelB = nullptr;
  QLabel* myLabelC = nullptr;
  QLabel* myValueLabel = nullptr;
  QDoubleSpinBox* myValue = nullptr;
  QLabel* myHint = nullptr;
  QDialogButtonBox* myButtons = nullptr;
};

#endif // OCCAD_CONSTRAINTDIALOG_H
