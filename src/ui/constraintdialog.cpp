#include "ui/constraintdialog.h"

#include <QComboBox>
#include <QDialogButtonBox>
#include <QDoubleSpinBox>
#include <QFormLayout>
#include <QLabel>
#include <QPushButton>
#include <QVBoxLayout>
#include <QVariant>

#include <algorithm>

#include <array>
#include <cmath>

namespace
{
struct ConstraintSpec
{
  ConstraintDialog::Kind kind;
  QString title;
  std::array<int, 3> entitySlots; // 0 none, 1 line, 2 point, 3 circle
  bool needsValue;
  QString valueLabel;
  double defaultValue;
  double minValue;
  double maxValue;
};
} // namespace

ConstraintDialog::ConstraintDialog(const occad::Sketch& theSketch, QWidget* theParent)
    : QDialog(theParent)
    , mySketch(theSketch)
{
  setWindowTitle(tr("Ограничение"));
  setMinimumWidth(440);

  auto* aLayout = new QVBoxLayout(this);
  auto* aForm = new QFormLayout();

  myType = new QComboBox(this);
  myType->addItem(tr("Параллельно"));
  myType->addItem(tr("Перпендикулярно"));
  myType->addItem(tr("Равные длины"));
  myType->addItem(tr("Угол"));
  myType->addItem(tr("Точка на линии"));
  myType->addItem(tr("Точка на окружности"));
  myType->addItem(tr("Касание прямой и окружности"));
  myType->addItem(tr("Симметрия точек"));
  myType->addItem(tr("Диаметр"));
  myType->addItem(tr("Равные радиусы"));
  myType->addItem(tr("Радиус дуги"));
  myType->addItem(tr("Точка на дуге"));
  myType->addItem(tr("Касание прямой и дуги"));
  myType->addItem(tr("Касание двух дуг"));
  myType->addItem(tr("Точка на сплайне"));
  myType->addItem(tr("Касание в начале сплайна"));
  myType->addItem(tr("Касание в конце сплайна"));
  myType->addItem(tr("G1-гладкость сплайнов"));
  myType->addItem(tr("G2-гладкость сплайнов"));
  aForm->addRow(tr("Ограничение:"), myType);

  myLabelA = new QLabel(this);
  myA = new QComboBox(this);
  aForm->addRow(myLabelA, myA);

  myLabelB = new QLabel(this);
  myB = new QComboBox(this);
  aForm->addRow(myLabelB, myB);

  myLabelC = new QLabel(this);
  myC = new QComboBox(this);
  aForm->addRow(myLabelC, myC);

  myValueLabel = new QLabel(this);
  myValue = new QDoubleSpinBox(this);
  myValue->setDecimals(3);
  aForm->addRow(myValueLabel, myValue);

  aLayout->addLayout(aForm);

  myHint = new QLabel(this);
  myHint->setWordWrap(true);
  myHint->setStyleSheet(QStringLiteral("color: #e0a060;"));
  aLayout->addWidget(myHint);

  myButtons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, this);
  aLayout->addWidget(myButtons);

  connect(myType, QOverload<int>::of(&QComboBox::currentIndexChanged), this,
          [this](int) { updateRows(); });
  connect(myA, QOverload<int>::of(&QComboBox::currentIndexChanged), this,
          [this](int) { updateOkState(); });
  connect(myB, QOverload<int>::of(&QComboBox::currentIndexChanged), this,
          [this](int) { updateOkState(); });
  connect(myC, QOverload<int>::of(&QComboBox::currentIndexChanged), this,
          [this](int) { updateOkState(); });
  connect(myButtons, &QDialogButtonBox::accepted, this, &QDialog::accept);
  connect(myButtons, &QDialogButtonBox::rejected, this, &QDialog::reject);

  updateRows();
}

void ConstraintDialog::populateCombo(QComboBox* theCombo, Slot theSlot)
{
  theCombo->clear();
  if (theSlot == Slot::Line)
  {
    for (const auto& aLine : mySketch.lines())
    {
      theCombo->addItem(QStringLiteral("Линия #%1").arg(static_cast<int>(aLine.id)),
                        QVariant::fromValue<qulonglong>(aLine.id));
    }
  }
  else if (theSlot == Slot::Point)
  {
    for (const auto& aPoint : mySketch.points())
    {
      theCombo->addItem(
          QStringLiteral("Точка #%1 (%2; %3)")
              .arg(static_cast<int>(aPoint.id))
              .arg(QString::number(aPoint.x, 'g', 6), QString::number(aPoint.y, 'g', 6)),
          QVariant::fromValue<qulonglong>(aPoint.id));
    }
  }
  else if (theSlot == Slot::Circle)
  {
    for (const auto& aCircle : mySketch.circles())
    {
      theCombo->addItem(
          QStringLiteral("Окружность #%1 (R %2)")
              .arg(static_cast<int>(aCircle.id))
              .arg(QString::number(aCircle.radius, 'g', 6)),
          QVariant::fromValue<qulonglong>(aCircle.id));
    }
  }
  else if (theSlot == Slot::Arc)
  {
    for (const auto& anArc : mySketch.arcs())
    {
      theCombo->addItem(
          QStringLiteral("Дуга #%1 (R %2)")
              .arg(static_cast<int>(anArc.id))
              .arg(QString::number(mySketch.arcRadius(anArc.id), 'g', 6)),
          QVariant::fromValue<qulonglong>(anArc.id));
    }
  }
  else if (theSlot == Slot::Spline)
  {
    for (const auto& aSpline : mySketch.splines())
    {
      theCombo->addItem(
          QStringLiteral("Сплайн #%1 (%2 точек)")
              .arg(static_cast<int>(aSpline.id))
              .arg(static_cast<int>(aSpline.points.size())),
          QVariant::fromValue<qulonglong>(aSpline.id));
    }
  }
  else if (theSlot == Slot::Round)
  {
    for (const auto& aCircle : mySketch.circles())
    {
      theCombo->addItem(
          QStringLiteral("Окружность #%1 (R %2)")
              .arg(static_cast<int>(aCircle.id))
              .arg(QString::number(aCircle.radius, 'g', 6)),
          QVariant::fromValue<qulonglong>(aCircle.id));
    }
    for (const auto& anArc : mySketch.arcs())
    {
      theCombo->addItem(
          QStringLiteral("Дуга #%1 (R %2)")
              .arg(static_cast<int>(anArc.id))
              .arg(QString::number(mySketch.arcRadius(anArc.id), 'g', 6)),
          QVariant::fromValue<qulonglong>(anArc.id));
    }
  }
}

void ConstraintDialog::updateRows()
{
  static const std::array<ConstraintSpec, 19> aSpecs{{
      {Kind::Parallel, tr("Параллельно"), {{1, 1, 0}}, false, {}, 0, 0, 0},
      {Kind::Perpendicular, tr("Перпендикулярно"), {{1, 1, 0}}, false, {}, 0, 0, 0},
      {Kind::EqualLength, tr("Равные длины"), {{1, 1, 0}}, false, {}, 0, 0, 0},
      {Kind::Angle, tr("Угол"), {{1, 1, 0}}, true, tr("Угол, °:"), 45.0, 0.01, 179.99},
      {Kind::PointOnLine, tr("Точка на линии"), {{2, 1, 0}}, false, {}, 0, 0, 0},
      {Kind::PointOnCircle, tr("Точка на окружности"), {{2, 3, 0}}, false, {}, 0, 0, 0},
      {Kind::TangentLineCircle, tr("Касание"), {{1, 3, 0}}, false, {}, 0, 0, 0},
      {Kind::Symmetric, tr("Симметрия точек"), {{2, 2, 1}}, false, {}, 0, 0, 0},
      {Kind::Diameter, tr("Диаметр"), {{5, 0, 0}}, true, tr("Диаметр, мм:"), 20.0, 0.01,
       100000.0},
      {Kind::EqualRadius, tr("Равные радиусы"), {{5, 5, 0}}, false, {}, 0, 0, 0},
      {Kind::Radius, tr("Радиус дуги"), {{5, 0, 0}}, true, tr("Радиус, мм:"), 10.0, 0.01,
       100000.0},
      {Kind::PointOnArc, tr("Точка на дуге"), {{2, 4, 0}}, false, {}, 0, 0, 0},
      {Kind::TangentLineArc, tr("Касание прямой и дуги"), {{1, 4, 0}}, false, {}, 0, 0, 0},
      {Kind::TangentArcArc, tr("Касание двух дуг"), {{4, 4, 0}}, false, {}, 0, 0, 0},
      {Kind::PointOnSpline, tr("Точка на сплайне"), {{2, 6, 0}}, true, tr("Параметр:"), 0.5,
       0.0, 100.0},
      {Kind::TangentLineSpline, tr("Касание в начале сплайна"), {{1, 6, 0}}, false, {}, 0, 0,
       0},
      {Kind::TangentLineSplineEnd, tr("Касание в конце сплайна"), {{1, 6, 0}}, false, {},
       0, 0, 0},
      {Kind::SplineG1, tr("G1-гладкость сплайнов"), {{6, 6, 0}}, false, {}, 0, 0, 0},
      {Kind::SplineG2, tr("G2-гладкость сплайнов"), {{6, 6, 0}}, false, {}, 0, 0, 0},
  }};

  const int anIndex = std::max(0, myType->currentIndex());
  const ConstraintSpec& aSpec = aSpecs[static_cast<std::size_t>(anIndex)];

  const auto configure = [this](QComboBox* theCombo, QLabel* theLabel, int theSlot)
  {
    const bool isVisible = theSlot != 0;
    theCombo->setVisible(isVisible);
    theLabel->setVisible(isVisible);
    if (!isVisible)
    {
      return;
    }
    const Slot aSlot = theSlot == 1   ? Slot::Line
                       : theSlot == 2 ? Slot::Point
                       : theSlot == 3 ? Slot::Circle
                       : theSlot == 4 ? Slot::Arc
                       : theSlot == 5 ? Slot::Round
                                      : Slot::Spline;
    populateCombo(theCombo, aSlot);
    theLabel->setText(aSlot == Slot::Line    ? tr("Линия:")
                      : aSlot == Slot::Point ? tr("Точка:")
                      : aSlot == Slot::Arc   ? tr("Дуга:")
                      : aSlot == Slot::Round ? tr("Дуга/окружность:")
                      : aSlot == Slot::Spline
                          ? (theCombo == myB ? tr("Сплайн 2:") : tr("Сплайн:"))
                          : tr("Окружность:"));
  };
  configure(myA, myLabelA, aSpec.entitySlots[0]);
  configure(myB, myLabelB, aSpec.entitySlots[1]);
  configure(myC, myLabelC, aSpec.entitySlots[2]);

  // По умолчанию не выбираем один и тот же элемент дважды.
  if (myB->count() > 1 && comboId(myA) == comboId(myB))
  {
    myB->setCurrentIndex(1);
  }
  if (myC->count() > 1 && comboId(myC) == comboId(myA))
  {
    myC->setCurrentIndex(1);
  }

  myValue->setVisible(aSpec.needsValue);
  myValueLabel->setVisible(aSpec.needsValue);
  if (aSpec.needsValue)
  {
    myValueLabel->setText(aSpec.valueLabel);
    myValue->setRange(aSpec.minValue, aSpec.maxValue);
    myValue->setValue(aSpec.defaultValue);
    if (aSpec.kind == Kind::Angle)
    {
      myValue->setSuffix(tr(" °"));
    }
    else if (aSpec.kind == Kind::Radius || aSpec.kind == Kind::Diameter)
    {
      myValue->setSuffix(tr(" мм"));
    }
    else
    {
      myValue->setSuffix(QString());
    }
  }

  updateOkState();
}

void ConstraintDialog::updateOkState()
{
  const int anIndex = std::max(0, myType->currentIndex());
  static const std::array<std::array<int, 3>, 19> aSlots{{
      {{1, 1, 0}}, {{1, 1, 0}}, {{1, 1, 0}}, {{1, 1, 0}}, {{2, 1, 0}},
      {{2, 3, 0}}, {{1, 3, 0}}, {{2, 2, 1}}, {{5, 0, 0}}, {{5, 5, 0}},
      {{5, 0, 0}}, {{2, 4, 0}}, {{1, 4, 0}}, {{4, 4, 0}}, {{2, 6, 0}},
      {{1, 6, 0}}, {{1, 6, 0}}, {{6, 6, 0}}, {{6, 6, 0}}}};

  bool isOk = true;
  const std::array<QComboBox*, 3> aCombos{myA, myB, myC};
  for (std::size_t i = 0; i < 3; ++i)
  {
    if (aSlots[static_cast<std::size_t>(anIndex)][i] != 0)
    {
      isOk = isOk && aCombos[i]->count() > 0;
    }
  }
  if (anIndex == 7) // симметрия: нужны две точки и линия
  {
    isOk = isOk && myA->count() >= 2 && myB->count() >= 2;
  }
  if (isOk && aSlots[static_cast<std::size_t>(anIndex)][0] != 0
      && aSlots[static_cast<std::size_t>(anIndex)][1] != 0)
  {
    isOk = comboId(myA) != comboId(myB);
  }
  if (myButtons)
  {
    myButtons->button(QDialogButtonBox::Ok)->setEnabled(isOk);
  }
  myHint->setText(isOk ? QString()
                       : tr("Для этого ограничения не хватает элементов в эскизе"));
}

occad::Id ConstraintDialog::comboId(const QComboBox* theCombo) const
{
  if (!theCombo || theCombo->currentIndex() < 0 || theCombo->count() == 0)
  {
    return occad::InvalidId;
  }
  return static_cast<occad::Id>(theCombo->currentData().toULongLong());
}

bool ConstraintDialog::apply(occad::Sketch& theSketch, QString* theError) const
{
  const auto aKind = static_cast<Kind>(myType->currentIndex());
  const occad::Id a = comboId(myA);
  const occad::Id b = comboId(myB);
  const occad::Id c = comboId(myC);
  const double aValue = myValue->value();

  occad::Id aResult = occad::InvalidId;
  switch (aKind)
  {
  case Kind::Parallel: aResult = theSketch.addParallel(a, b); break;
  case Kind::Perpendicular: aResult = theSketch.addPerpendicular(a, b); break;
  case Kind::EqualLength: aResult = theSketch.addEqualLength(a, b); break;
  case Kind::Angle: aResult = theSketch.addAngle(a, b, aValue); break;
  case Kind::PointOnLine: aResult = theSketch.addPointOnLine(a, b); break;
  case Kind::PointOnCircle: aResult = theSketch.addPointOnCircle(a, b); break;
  case Kind::TangentLineCircle: aResult = theSketch.addTangentLineCircle(a, b); break;
  case Kind::Symmetric: aResult = theSketch.addSymmetric(a, b, c); break;
  case Kind::Diameter: aResult = theSketch.addDiameter(a, aValue); break;
  case Kind::EqualRadius: aResult = theSketch.addEqualRadius(a, b); break;
  case Kind::Radius: aResult = theSketch.addRadius(a, aValue); break;
  case Kind::PointOnArc: aResult = theSketch.addPointOnArc(a, b); break;
  case Kind::TangentLineArc: aResult = theSketch.addTangentLineArc(a, b); break;
  case Kind::TangentArcArc: aResult = theSketch.addTangentArcArc(a, b); break;
  case Kind::PointOnSpline: aResult = theSketch.addPointOnSpline(a, b, aValue); break;
  case Kind::TangentLineSpline: aResult = theSketch.addTangentLineSpline(a, b); break;
  case Kind::TangentLineSplineEnd:
    aResult = theSketch.addTangentLineSplineEnd(a, b);
    break;
  case Kind::SplineG1: aResult = theSketch.addSplineG1(a, b); break;
  case Kind::SplineG2: aResult = theSketch.addSplineG2(a, b); break;
  }

  if (aResult == occad::InvalidId)
  {
    if (theError)
    {
      *theError = tr("Не удалось добавить ограничение: проверьте выбранные элементы");
    }
    return false;
  }
  return true;
}
