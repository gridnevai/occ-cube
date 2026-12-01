#include "ui/patterndialog.h"

#include "core/Body.h"
#include "core/Document.h"

#include <QComboBox>
#include <QDialogButtonBox>
#include <QDoubleSpinBox>
#include <QFormLayout>
#include <QGroupBox>
#include <QSpinBox>
#include <QVBoxLayout>

PatternDialog::PatternDialog(const occad::Document& theDocument,
                             occad::Id thePreferredBody, QWidget* theParent)
    : QDialog(theParent)
    , myDocument(theDocument)
{
  setWindowTitle(tr("Массив"));
  setMinimumWidth(460);

  auto* aLayout = new QVBoxLayout(this);

  auto* aBodyForm = new QFormLayout();
  myBodyCombo = new QComboBox(this);
  for (const auto& aBody : myDocument.bodies())
  {
    const QString aLabel =
        QStringLiteral("%1 (#%2)")
            .arg(QString::fromStdString(aBody->name()))
            .arg(static_cast<int>(aBody->id()));
    myBodyCombo->addItem(aLabel, QVariant::fromValue<qulonglong>(aBody->id()));
    if (aBody->id() == thePreferredBody)
    {
      myBodyCombo->setCurrentIndex(myBodyCombo->count() - 1);
    }
  }
  aBodyForm->addRow(tr("Тело:"), myBodyCombo);

  myModeCombo = new QComboBox(this);
  myModeCombo->addItem(tr("Линейный"), QStringLiteral("linear"));
  myModeCombo->addItem(tr("Круговой"), QStringLiteral("circular"));
  aBodyForm->addRow(tr("Тип:"), myModeCombo);

  myCount = new QSpinBox(this);
  myCount->setRange(2, 1000);
  myCount->setValue(3);
  aBodyForm->addRow(tr("Количество:"), myCount);
  aLayout->addLayout(aBodyForm);

  myLinearGroup = new QGroupBox(tr("Шаг линейного массива"), this);
  auto* aLinearForm = new QFormLayout(myLinearGroup);
  myDx = new QDoubleSpinBox(myLinearGroup);
  myDx->setRange(-100000.0, 100000.0);
  myDx->setDecimals(3);
  myDx->setValue(20.0);
  myDx->setSuffix(tr(" мм"));
  aLinearForm->addRow(tr("По X:"), myDx);
  myDy = new QDoubleSpinBox(myLinearGroup);
  myDy->setRange(-100000.0, 100000.0);
  myDy->setDecimals(3);
  myDy->setValue(0.0);
  myDy->setSuffix(tr(" мм"));
  aLinearForm->addRow(tr("По Y:"), myDy);
  myDz = new QDoubleSpinBox(myLinearGroup);
  myDz->setRange(-100000.0, 100000.0);
  myDz->setDecimals(3);
  myDz->setValue(0.0);
  myDz->setSuffix(tr(" мм"));
  aLinearForm->addRow(tr("По Z:"), myDz);
  aLayout->addWidget(myLinearGroup);

  myCircularGroup = new QGroupBox(tr("Круговой массив"), this);
  auto* aCircularForm = new QFormLayout(myCircularGroup);
  myAngle = new QDoubleSpinBox(myCircularGroup);
  myAngle->setRange(-360.0, 360.0);
  myAngle->setDecimals(2);
  myAngle->setValue(360.0);
  myAngle->setSuffix(tr(" °"));
  aCircularForm->addRow(tr("Общий угол:"), myAngle);
  myAxisCombo = new QComboBox(myCircularGroup);
  myAxisCombo->addItem(tr("X"), QStringLiteral("x"));
  myAxisCombo->addItem(tr("Y"), QStringLiteral("y"));
  myAxisCombo->addItem(tr("Z"), QStringLiteral("z"));
  myAxisCombo->setCurrentIndex(2);
  aCircularForm->addRow(tr("Ось:"), myAxisCombo);
  myCenterX = new QDoubleSpinBox(myCircularGroup);
  myCenterX->setRange(-100000.0, 100000.0);
  myCenterX->setDecimals(3);
  myCenterX->setValue(0.0);
  myCenterX->setSuffix(tr(" мм"));
  aCircularForm->addRow(tr("Центр X:"), myCenterX);
  myCenterY = new QDoubleSpinBox(myCircularGroup);
  myCenterY->setRange(-100000.0, 100000.0);
  myCenterY->setDecimals(3);
  myCenterY->setValue(0.0);
  myCenterY->setSuffix(tr(" мм"));
  aCircularForm->addRow(tr("Центр Y:"), myCenterY);
  myCenterZ = new QDoubleSpinBox(myCircularGroup);
  myCenterZ->setRange(-100000.0, 100000.0);
  myCenterZ->setDecimals(3);
  myCenterZ->setValue(0.0);
  myCenterZ->setSuffix(tr(" мм"));
  aCircularForm->addRow(tr("Центр Z:"), myCenterZ);
  aLayout->addWidget(myCircularGroup);

  myButtons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, this);
  aLayout->addWidget(myButtons);

  connect(myModeCombo, QOverload<int>::of(&QComboBox::currentIndexChanged), this,
          [this](int) { updateModeState(); });
  connect(myButtons, &QDialogButtonBox::accepted, this, &QDialog::accept);
  connect(myButtons, &QDialogButtonBox::rejected, this, &QDialog::reject);

  updateModeState();
}

void PatternDialog::updateModeState()
{
  const bool isLinear = myModeCombo->currentData().toString() == QStringLiteral("linear");
  myLinearGroup->setVisible(isLinear);
  myCircularGroup->setVisible(!isLinear);
  adjustSize();
}

PatternDialog::Result PatternDialog::result() const
{
  Result aResult;
  aResult.bodyId = static_cast<occad::Id>(myBodyCombo->currentData().toULongLong());
  aResult.mode = myModeCombo->currentData().toString().toStdString();
  aResult.count = myCount->value();
  aResult.dx = myDx->value();
  aResult.dy = myDy->value();
  aResult.dz = myDz->value();
  aResult.angle = myAngle->value();
  aResult.axis = myAxisCombo->currentData().toString().toStdString();
  aResult.centerX = myCenterX->value();
  aResult.centerY = myCenterY->value();
  aResult.centerZ = myCenterZ->value();
  return aResult;
}
