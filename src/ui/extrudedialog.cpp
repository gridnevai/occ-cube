#include "ui/extrudedialog.h"

#include "core/Body.h"
#include "core/Document.h"
#include "core/Sketch.h"

#include <QCheckBox>
#include <QComboBox>
#include <QDialogButtonBox>
#include <QDoubleSpinBox>
#include <QFormLayout>
#include <QLabel>
#include <QPushButton>
#include <QVBoxLayout>

ExtrudeDialog::ExtrudeDialog(const occad::Document& theDocument, QWidget* theParent)
    : QDialog(theParent)
    , myDocument(theDocument)
{
  setWindowTitle(tr("Выдавливание"));
  setMinimumWidth(480);

  auto* aLayout = new QVBoxLayout(this);
  auto* aForm = new QFormLayout();

  mySketchCombo = new QComboBox(this);
  for (const auto& aSketch : myDocument.sketches())
  {
    mySketchCombo->addItem(
        QStringLiteral("%1 (#%2)").arg(QString::fromStdString(aSketch->name())).arg(
            static_cast<int>(aSketch->id())),
        QVariant::fromValue<qulonglong>(aSketch->id()));
  }
  aForm->addRow(tr("Эскиз:"), mySketchCombo);

  myProfileCombo = new QComboBox(this);
  aForm->addRow(tr("Контур:"), myProfileCombo);

  myDistance = new QDoubleSpinBox(this);
  myDistance->setRange(0.01, 100000.0);
  myDistance->setDecimals(3);
  myDistance->setValue(20.0);
  myDistance->setSuffix(tr(" мм"));
  aForm->addRow(tr("Глубина:"), myDistance);

  myMidplane = new QCheckBox(tr("В обе стороны от плоскости"), this);
  aForm->addRow(QString(), myMidplane);

  myOperation = new QComboBox(this);
  myOperation->addItem(tr("Новое тело"), QStringLiteral("new"));
  myOperation->addItem(tr("Объединить с телом"), QStringLiteral("fuse"));
  myOperation->addItem(tr("Вырезать из тела"), QStringLiteral("cut"));
  aForm->addRow(tr("Операция:"), myOperation);

  myBodyCombo = new QComboBox(this);
  for (const auto& aBody : myDocument.bodies())
  {
    QString aLabel = QStringLiteral("%1 (#%2)").arg(QString::fromStdString(aBody->name())).arg(
        static_cast<int>(aBody->id()));
    if (!aBody->isVisible())
    {
      aLabel += tr(" (скрыто)");
    }
    myBodyCombo->addItem(aLabel, QVariant::fromValue<qulonglong>(aBody->id()));
  }
  aForm->addRow(tr("Тело:"), myBodyCombo);

  aLayout->addLayout(aForm);

  myHint = new QLabel(this);
  myHint->setWordWrap(true);
  myHint->setStyleSheet(QStringLiteral("color: #e0a060;"));
  aLayout->addWidget(myHint);

  myButtons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, this);
  aLayout->addWidget(myButtons);

  connect(mySketchCombo, QOverload<int>::of(&QComboBox::currentIndexChanged), this,
          [this](int) { rebuildProfiles(); });
  connect(myOperation, QOverload<int>::of(&QComboBox::currentIndexChanged), this,
          [this](int) { updateOperationState(); });
  connect(myButtons, &QDialogButtonBox::accepted, this, &QDialog::accept);
  connect(myButtons, &QDialogButtonBox::rejected, this, &QDialog::reject);

  rebuildProfiles();
  updateOperationState();
}

void ExtrudeDialog::rebuildProfiles()
{
  myProfileCombo->clear();

  const auto anId =
      static_cast<occad::Id>(mySketchCombo->currentData().toULongLong());
  const occad::Sketch* aSketch = myDocument.sketch(anId);
  if (!aSketch)
  {
    myHint->setText(tr("Выберите эскиз"));
    if (myButtons)
    {
      myButtons->button(QDialogButtonBox::Ok)->setEnabled(false);
    }
    return;
  }

  const auto aProfiles = aSketch->closedProfiles();
  for (const auto& aProfile : aProfiles)
  {
    myProfileCombo->addItem(aProfile.label,
                            QString::fromStdString(aProfile.key));
  }

  const bool hasProfiles = !aProfiles.empty();
  if (!hasProfiles)
  {
    myHint->setText(tr("В эскизе нет замкнутых контуров. Нарисуйте замкнутый контур или окружность."));
  }
  else
  {
    myHint->clear();
  }
  if (myButtons)
  {
    myButtons->button(QDialogButtonBox::Ok)->setEnabled(hasProfiles);
  }
}

void ExtrudeDialog::updateOperationState()
{
  const bool isNew = myOperation->currentData().toString() == QStringLiteral("new");
  myBodyCombo->setEnabled(!isNew);
}

bool ExtrudeDialog::hasProfiles() const
{
  return myProfileCombo->count() > 0;
}

ExtrudeDialog::Result ExtrudeDialog::result() const
{
  Result aResult;
  aResult.sketchId = static_cast<occad::Id>(mySketchCombo->currentData().toULongLong());
  aResult.profileKey = myProfileCombo->currentData().toString().toStdString();
  aResult.distance = myDistance->value();
  aResult.midplane = myMidplane->isChecked();
  aResult.operation = myOperation->currentData().toString().toStdString();
  if (aResult.operation != "new")
  {
    aResult.targetBodyId =
        static_cast<occad::Id>(myBodyCombo->currentData().toULongLong());
  }
  return aResult;
}
