#include "ui/exchangesettingsdialog.h"

#include <QCheckBox>
#include <QComboBox>
#include <QDialogButtonBox>
#include <QDoubleSpinBox>
#include <QFormLayout>
#include <QVBoxLayout>

namespace
{
void addUnitItems(QComboBox* theCombo, bool theWithAuto)
{
  if (theWithAuto)
  {
    theCombo->addItem(QObject::tr("Авто (из файла)"), -1);
  }
  theCombo->addItem(QObject::tr("Миллиметры (мм)"),
                    static_cast<int>(occad::LengthUnit::Millimeter));
  theCombo->addItem(QObject::tr("Сантиметры (см)"),
                    static_cast<int>(occad::LengthUnit::Centimeter));
  theCombo->addItem(QObject::tr("Метры (м)"),
                    static_cast<int>(occad::LengthUnit::Meter));
  theCombo->addItem(QObject::tr("Дюймы (in)"),
                    static_cast<int>(occad::LengthUnit::Inch));
}
} // namespace

ExchangeSettingsDialog::ExchangeSettingsDialog(Mode theMode, QWidget* theParent)
    : QDialog(theParent)
    , myMode(theMode)
{
  QString aTitle = tr("Настройки импорта");
  switch (theMode)
  {
  case Mode::StepExport: aTitle = tr("Экспорт STEP"); break;
  case Mode::IgesExport: aTitle = tr("Экспорт IGES"); break;
  case Mode::StlExport: aTitle = tr("Экспорт STL"); break;
  case Mode::Import: break;
  }
  setWindowTitle(aTitle);
  setMinimumWidth(430);

  auto* aLayout = new QVBoxLayout(this);
  auto* aForm = new QFormLayout();

  myUnitCombo = new QComboBox(this);
  addUnitItems(myUnitCombo, theMode == Mode::Import);
  aForm->addRow(theMode == Mode::Import ? tr("Единицы файла:") : tr("Единицы:"),
                myUnitCombo);

  if (theMode == Mode::StepExport)
  {
    mySchemaCombo = new QComboBox(this);
    mySchemaCombo->addItem(tr("AP214 IS"), QStringLiteral("AP214IS"));
    mySchemaCombo->addItem(tr("AP203"), QStringLiteral("AP203"));
    mySchemaCombo->addItem(tr("AP242 DIS"), QStringLiteral("AP242DIS"));
    aForm->addRow(tr("Схема STEP:"), mySchemaCombo);
  }

  if (theMode == Mode::Import)
  {
    myMergeRoots = new QCheckBox(tr("Объединить корни в одно тело"), this);
    aForm->addRow(QString(), myMergeRoots);

    mySew = new QCheckBox(tr("Сшивать поверхности"), this);
    aForm->addRow(QString(), mySew);

    mySewTolerance = new QDoubleSpinBox(this);
    mySewTolerance->setRange(0.0001, 10.0);
    mySewTolerance->setDecimals(4);
    mySewTolerance->setValue(0.01);
    mySewTolerance->setSuffix(tr(" мм"));
    aForm->addRow(tr("Допуск сшивания:"), mySewTolerance);
  }

  if (theMode == Mode::StlExport)
  {
    myAscii = new QCheckBox(tr("Текстовый STL (ASCII)"), this);
    myAscii->setChecked(true);
    aForm->addRow(QString(), myAscii);

    myLinearDeflection = new QDoubleSpinBox(this);
    myLinearDeflection->setRange(0.001, 100.0);
    myLinearDeflection->setDecimals(4);
    myLinearDeflection->setValue(0.1);
    myLinearDeflection->setSuffix(tr(" мм"));
    aForm->addRow(tr("Линейное отклонение:"), myLinearDeflection);

    myAngularDeflection = new QDoubleSpinBox(this);
    myAngularDeflection->setRange(1.0, 90.0);
    myAngularDeflection->setDecimals(1);
    myAngularDeflection->setValue(30.0);
    myAngularDeflection->setSuffix(tr(" °"));
    aForm->addRow(tr("Угловое отклонение:"), myAngularDeflection);
  }

  aLayout->addLayout(aForm);
  auto* aButtons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, this);
  aLayout->addWidget(aButtons);

  if (mySew)
  {
    connect(mySew, &QCheckBox::toggled, this, [this](bool) { updateSewState(); });
  }
  connect(aButtons, &QDialogButtonBox::accepted, this, &QDialog::accept);
  connect(aButtons, &QDialogButtonBox::rejected, this, &QDialog::reject);

  updateSewState();
}

void ExchangeSettingsDialog::updateSewState()
{
  if (mySewTolerance)
  {
    mySewTolerance->setEnabled(mySew && mySew->isChecked());
  }
}

ExchangeSettingsDialog::Result ExchangeSettingsDialog::result() const
{
  Result aResult;
  const int aUnit = myUnitCombo->currentData().toInt();
  aResult.autoUnit = aUnit < 0;
  aResult.unit = aResult.autoUnit
                     ? occad::LengthUnit::Millimeter
                     : static_cast<occad::LengthUnit>(aUnit);
  if (myMergeRoots)
  {
    aResult.mergeRoots = myMergeRoots->isChecked();
  }
  if (mySew)
  {
    aResult.sew = mySew->isChecked();
  }
  if (mySewTolerance)
  {
    aResult.sewingTolerance = mySewTolerance->value();
  }
  if (mySchemaCombo)
  {
    aResult.stepSchema = mySchemaCombo->currentData().toString().toStdString();
  }
  if (myAscii)
  {
    aResult.stlAscii = myAscii->isChecked();
  }
  if (myLinearDeflection)
  {
    aResult.stlLinearDeflection = myLinearDeflection->value();
  }
  if (myAngularDeflection)
  {
    aResult.stlAngularDeflection = myAngularDeflection->value();
  }
  return aResult;
}
