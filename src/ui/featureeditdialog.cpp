#include "ui/featureeditdialog.h"

#include "core/Body.h"
#include "core/Document.h"
#include "core/Feature.h"
#include "core/features/BooleanFeature.h"
#include "core/features/BoxFeature.h"
#include "core/features/FilletFeature.h"
#include "core/features/PatternFeature.h"

#include <QCheckBox>
#include <QComboBox>
#include <QDialogButtonBox>
#include <QDoubleSpinBox>
#include <QFormLayout>
#include <QGroupBox>
#include <QLabel>
#include <QPushButton>
#include <QSpinBox>
#include <QVBoxLayout>
#include <QVariant>

#include <algorithm>

FeatureEditDialog::FeatureEditDialog(const occad::Document& theDocument,
                                     const occad::Body& theBody,
                                     const occad::Feature& theFeature,
                                     QWidget* theParent)
    : QDialog(theParent)
    , myDocument(theDocument)
    , myBodyId(theBody.id())
    , myParameters(theFeature.parameters())
{
  setMinimumWidth(430);
  auto* aLayout = new QVBoxLayout(this);
  auto* aForm = new QFormLayout();

  if (theFeature.typeId() == occad::BoxFeature::kTypeId)
  {
    myMode = Mode::Box;
    setWindowTitle(tr("Параметры коробки"));

    myDx = new QDoubleSpinBox(this);
    myDx->setRange(0.01, 100000.0);
    myDx->setDecimals(3);
    myDx->setValue(myParameters.number("dx", 80.0));
    myDx->setSuffix(tr(" мм"));
    aForm->addRow(tr("Размер X:"), myDx);

    myDy = new QDoubleSpinBox(this);
    myDy->setRange(0.01, 100000.0);
    myDy->setDecimals(3);
    myDy->setValue(myParameters.number("dy", 80.0));
    myDy->setSuffix(tr(" мм"));
    aForm->addRow(tr("Размер Y:"), myDy);

    myDz = new QDoubleSpinBox(this);
    myDz->setRange(0.01, 100000.0);
    myDz->setDecimals(3);
    myDz->setValue(myParameters.number("dz", 80.0));
    myDz->setSuffix(tr(" мм"));
    aForm->addRow(tr("Размер Z:"), myDz);

    const double aDefaultX = -myParameters.number("dx", 80.0) / 2.0;
    const double aDefaultY = -myParameters.number("dy", 80.0) / 2.0;
    const double aDefaultZ = -myParameters.number("dz", 80.0) / 2.0;
    myBoxPosition = new QCheckBox(tr("Задать положение вручную"), this);
    myBoxPosition->setChecked(myParameters.contains("x")
                              || myParameters.contains("y")
                              || myParameters.contains("z"));
    aForm->addRow(QString(), myBoxPosition);

    myX = new QDoubleSpinBox(this);
    myX->setRange(-100000.0, 100000.0);
    myX->setDecimals(3);
    myX->setValue(myParameters.number("x", aDefaultX));
    myX->setSuffix(tr(" мм"));
    aForm->addRow(tr("Положение X:"), myX);

    myY = new QDoubleSpinBox(this);
    myY->setRange(-100000.0, 100000.0);
    myY->setDecimals(3);
    myY->setValue(myParameters.number("y", aDefaultY));
    myY->setSuffix(tr(" мм"));
    aForm->addRow(tr("Положение Y:"), myY);

    myZ = new QDoubleSpinBox(this);
    myZ->setRange(-100000.0, 100000.0);
    myZ->setDecimals(3);
    myZ->setValue(myParameters.number("z", aDefaultZ));
    myZ->setSuffix(tr(" мм"));
    aForm->addRow(tr("Положение Z:"), myZ);

    const auto updatePositionState = [this](bool theOn)
    {
      myX->setEnabled(theOn);
      myY->setEnabled(theOn);
      myZ->setEnabled(theOn);
    };
    connect(myBoxPosition, &QCheckBox::toggled, this, updatePositionState);
    updatePositionState(myBoxPosition->isChecked());
  }
  else if (theFeature.typeId() == occad::FilletFeature::kTypeId)
  {
    myMode = Mode::Fillet;
    setWindowTitle(tr("Параметры скругления/фаски"));

    myRadius = new QDoubleSpinBox(this);
    myRadius->setRange(0.001, 100000.0);
    myRadius->setDecimals(3);
    myRadius->setValue(myParameters.number("radius", 2.0));
    myRadius->setSuffix(tr(" мм"));
    aForm->addRow(tr("Радиус / расстояние:"), myRadius);

    myChamfer = new QCheckBox(tr("Фаска вместо скругления"), this);
    myChamfer->setChecked(myParameters.boolean("chamfer", false));
    aForm->addRow(QString(), myChamfer);

    const std::string anEdges = myParameters.text("edges");
    myAllEdges = new QCheckBox(tr("Применять ко всем рёбрам"), this);
    myAllEdges->setChecked(anEdges.empty());
    aForm->addRow(QString(), myAllEdges);

    if (!anEdges.empty())
    {
      myHint = new QLabel(tr("Сохранён выбранный набор рёбер."), this);
      myHint->setStyleSheet(QStringLiteral("color: #9aa4b2;"));
      aLayout->addWidget(myHint);
      myHint = nullptr;
    }
  }
  else if (theFeature.typeId() == occad::PatternFeature::kTypeId)
  {
    myMode = Mode::Pattern;
    setWindowTitle(tr("Параметры массива"));

    myPatternMode = new QComboBox(this);
    myPatternMode->addItem(tr("Линейный"), QStringLiteral("linear"));
    myPatternMode->addItem(tr("Круговой"), QStringLiteral("circular"));
    const QString aMode =
        QString::fromStdString(myParameters.text("mode", "linear"));
    const int aModeIndex = myPatternMode->findData(aMode);
    if (aModeIndex >= 0)
    {
      myPatternMode->setCurrentIndex(aModeIndex);
    }
    aForm->addRow(tr("Тип:"), myPatternMode);

    myCount = new QSpinBox(this);
    myCount->setRange(2, 1000);
    myCount->setValue(
        std::max(2, static_cast<int>(myParameters.number("count", 3.0))));
    aForm->addRow(tr("Количество:"), myCount);

    myLinearGroup = new QGroupBox(tr("Шаг линейного массива"), this);
    auto* aLinearForm = new QFormLayout(myLinearGroup);
    myPatternDx = new QDoubleSpinBox(myLinearGroup);
    myPatternDx->setRange(-100000.0, 100000.0);
    myPatternDx->setDecimals(3);
    myPatternDx->setValue(myParameters.number("dx", 20.0));
    myPatternDx->setSuffix(tr(" мм"));
    aLinearForm->addRow(tr("По X:"), myPatternDx);
    myPatternDy = new QDoubleSpinBox(myLinearGroup);
    myPatternDy->setRange(-100000.0, 100000.0);
    myPatternDy->setDecimals(3);
    myPatternDy->setValue(myParameters.number("dy", 0.0));
    myPatternDy->setSuffix(tr(" мм"));
    aLinearForm->addRow(tr("По Y:"), myPatternDy);
    myPatternDz = new QDoubleSpinBox(myLinearGroup);
    myPatternDz->setRange(-100000.0, 100000.0);
    myPatternDz->setDecimals(3);
    myPatternDz->setValue(myParameters.number("dz", 0.0));
    myPatternDz->setSuffix(tr(" мм"));
    aLinearForm->addRow(tr("По Z:"), myPatternDz);
    aLayout->addWidget(myLinearGroup);

    myCircularGroup = new QGroupBox(tr("Круговой массив"), this);
    auto* aCircularForm = new QFormLayout(myCircularGroup);
    myAngle = new QDoubleSpinBox(myCircularGroup);
    myAngle->setRange(-360.0, 360.0);
    myAngle->setDecimals(2);
    myAngle->setValue(myParameters.number("angle", 360.0));
    myAngle->setSuffix(tr(" °"));
    aCircularForm->addRow(tr("Общий угол:"), myAngle);
    myAxis = new QComboBox(myCircularGroup);
    myAxis->addItem(tr("X"), QStringLiteral("x"));
    myAxis->addItem(tr("Y"), QStringLiteral("y"));
    myAxis->addItem(tr("Z"), QStringLiteral("z"));
    const QString anAxis = QString::fromStdString(myParameters.text("axis", "z"));
    const int anAxisIndex = myAxis->findData(anAxis);
    if (anAxisIndex >= 0)
    {
      myAxis->setCurrentIndex(anAxisIndex);
    }
    aCircularForm->addRow(tr("Ось:"), myAxis);
    myCenterX = new QDoubleSpinBox(myCircularGroup);
    myCenterX->setRange(-100000.0, 100000.0);
    myCenterX->setDecimals(3);
    myCenterX->setValue(myParameters.number("centerX", 0.0));
    myCenterX->setSuffix(tr(" мм"));
    aCircularForm->addRow(tr("Центр X:"), myCenterX);
    myCenterY = new QDoubleSpinBox(myCircularGroup);
    myCenterY->setRange(-100000.0, 100000.0);
    myCenterY->setDecimals(3);
    myCenterY->setValue(myParameters.number("centerY", 0.0));
    myCenterY->setSuffix(tr(" мм"));
    aCircularForm->addRow(tr("Центр Y:"), myCenterY);
    myCenterZ = new QDoubleSpinBox(myCircularGroup);
    myCenterZ->setRange(-100000.0, 100000.0);
    myCenterZ->setDecimals(3);
    myCenterZ->setValue(myParameters.number("centerZ", 0.0));
    myCenterZ->setSuffix(tr(" мм"));
    aCircularForm->addRow(tr("Центр Z:"), myCenterZ);
    aLayout->addWidget(myCircularGroup);
  }
  else if (theFeature.typeId() == occad::BooleanFeature::kTypeId)
  {
    myMode = Mode::Boolean;
    setWindowTitle(tr("Параметры булевой операции"));

    myBodyA = new QComboBox(this);
    myBodyB = new QComboBox(this);
    for (const auto& aBody : myDocument.bodies())
    {
      if (aBody->id() == myBodyId)
      {
        continue;
      }
      const QString aLabel = QStringLiteral("%1 (#%2)")
                                 .arg(QString::fromStdString(aBody->name()))
                                 .arg(static_cast<int>(aBody->id()));
      myBodyA->addItem(aLabel, QVariant::fromValue<qulonglong>(aBody->id()));
      myBodyB->addItem(aLabel, QVariant::fromValue<qulonglong>(aBody->id()));
    }
    const auto selectBody = [](QComboBox* theCombo, occad::Id theId)
    {
      const int anIndex = theCombo->findData(QVariant::fromValue<qulonglong>(theId));
      if (anIndex >= 0)
      {
        theCombo->setCurrentIndex(anIndex);
      }
    };
    selectBody(myBodyA, static_cast<occad::Id>(myParameters.number("bodyA", 0.0)));
    selectBody(myBodyB, static_cast<occad::Id>(myParameters.number("bodyB", 0.0)));
    if (myBodyA->count() > 1 && myBodyA->currentIndex() == myBodyB->currentIndex())
    {
      myBodyB->setCurrentIndex((myBodyB->currentIndex() + 1) % myBodyB->count());
    }
    aForm->addRow(tr("Тело A:"), myBodyA);
    aForm->addRow(tr("Тело B:"), myBodyB);

    myBooleanOperation = new QComboBox(this);
    myBooleanOperation->addItem(tr("Объединение"), QStringLiteral("fuse"));
    myBooleanOperation->addItem(tr("Вычитание"), QStringLiteral("cut"));
    myBooleanOperation->addItem(tr("Пересечение"), QStringLiteral("common"));
    const QString anOperation =
        QString::fromStdString(myParameters.text("operation", "fuse"));
    const int anOperationIndex = myBooleanOperation->findData(anOperation);
    if (anOperationIndex >= 0)
    {
      myBooleanOperation->setCurrentIndex(anOperationIndex);
    }
    aForm->addRow(tr("Операция:"), myBooleanOperation);

    myRefine = new QCheckBox(tr("Упрощать результат"), this);
    myRefine->setChecked(myParameters.boolean("refine", true));
    aForm->addRow(QString(), myRefine);

    myHint = new QLabel(tr("Нужны два разных тела-источника."), this);
    myHint->setWordWrap(true);
    myHint->setStyleSheet(QStringLiteral("color: #e0a060;"));
    aLayout->addWidget(myHint);
  }
  else
  {
    setWindowTitle(tr("Параметры операции"));
    myHint = new QLabel(tr("Для этого типа операции редактор не поддерживается."), this);
    myHint->setWordWrap(true);
    aLayout->addWidget(myHint);
  }

  aLayout->addLayout(aForm);

  myButtons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, this);
  aLayout->addWidget(myButtons);

  if (myPatternMode)
  {
    connect(myPatternMode, QOverload<int>::of(&QComboBox::currentIndexChanged), this,
            [this](int) { updatePatternState(); });
  }
  if (myBodyA)
  {
    connect(myBodyA, QOverload<int>::of(&QComboBox::currentIndexChanged), this,
            [this](int) { updateOkState(); });
    connect(myBodyB, QOverload<int>::of(&QComboBox::currentIndexChanged), this,
            [this](int) { updateOkState(); });
  }
  connect(myButtons, &QDialogButtonBox::accepted, this, &QDialog::accept);
  connect(myButtons, &QDialogButtonBox::rejected, this, &QDialog::reject);

  updatePatternState();
  updateOkState();
}

bool FeatureEditDialog::supports(const occad::Feature& theFeature)
{
  return theFeature.typeId() == occad::BoxFeature::kTypeId
         || theFeature.typeId() == occad::FilletFeature::kTypeId
         || theFeature.typeId() == occad::PatternFeature::kTypeId
         || theFeature.typeId() == occad::BooleanFeature::kTypeId;
}

void FeatureEditDialog::updatePatternState()
{
  if (!myPatternMode)
  {
    return;
  }
  const bool isLinear =
      myPatternMode->currentData().toString() == QStringLiteral("linear");
  if (myLinearGroup)
  {
    myLinearGroup->setVisible(isLinear);
  }
  if (myCircularGroup)
  {
    myCircularGroup->setVisible(!isLinear);
  }
  adjustSize();
}

void FeatureEditDialog::updateOkState()
{
  if (!myButtons)
  {
    return;
  }
  bool isOk = true;
  if (myMode == Mode::Boolean && myBodyA && myBodyB)
  {
    isOk = myBodyA->count() >= 2 && myBodyB->count() >= 2
           && myBodyA->currentData() != myBodyB->currentData();
  }
  myButtons->button(QDialogButtonBox::Ok)->setEnabled(isOk);
  if (myHint)
  {
    myHint->setVisible(!isOk);
  }
}

occad::Parameters FeatureEditDialog::parameters() const
{
  occad::Parameters aParameters = myParameters;
  switch (myMode)
  {
  case Mode::Box:
    if (myDx)
    {
      aParameters.set("dx", myDx->value());
      aParameters.set("dy", myDy->value());
      aParameters.set("dz", myDz->value());
      if (myBoxPosition && myBoxPosition->isChecked())
      {
        aParameters.set("x", myX->value());
        aParameters.set("y", myY->value());
        aParameters.set("z", myZ->value());
      }
      else
      {
        aParameters.remove("x");
        aParameters.remove("y");
        aParameters.remove("z");
      }
    }
    break;
  case Mode::Fillet:
    if (myRadius)
    {
      aParameters.set("radius", myRadius->value());
      aParameters.set("chamfer", myChamfer->isChecked());
      if (myAllEdges->isChecked())
      {
        aParameters.set("edges", std::string{});
      }
    }
    break;
  case Mode::Pattern:
    if (myPatternMode)
    {
      aParameters.set("mode", myPatternMode->currentData().toString().toStdString());
      aParameters.set("count", static_cast<double>(myCount->value()));
      aParameters.set("dx", myPatternDx->value());
      aParameters.set("dy", myPatternDy->value());
      aParameters.set("dz", myPatternDz->value());
      aParameters.set("angle", myAngle->value());
      aParameters.set("axis", myAxis->currentData().toString().toStdString());
      aParameters.set("centerX", myCenterX->value());
      aParameters.set("centerY", myCenterY->value());
      aParameters.set("centerZ", myCenterZ->value());
    }
    break;
  case Mode::Boolean:
    if (myBodyA)
    {
      aParameters.set(
          "bodyA", static_cast<double>(myBodyA->currentData().toULongLong()));
      aParameters.set(
          "bodyB", static_cast<double>(myBodyB->currentData().toULongLong()));
      aParameters.set("operation",
                      myBooleanOperation->currentData().toString().toStdString());
      aParameters.set("refine", myRefine->isChecked());
    }
    break;
  case Mode::Unsupported:
    break;
  }
  return aParameters;
}
