#include "ui/extrudeeditdialog.h"

#include "core/Document.h"
#include "core/Sketch.h"
#include "core/features/ExtrudeFeature.h"

#include <QCheckBox>
#include <QComboBox>
#include <QDialogButtonBox>
#include <QDoubleSpinBox>
#include <QFormLayout>
#include <QLabel>
#include <QPushButton>
#include <QVBoxLayout>

ExtrudeEditDialog::ExtrudeEditDialog(const occad::Document& theDocument,
                                     const occad::ExtrudeFeature& theFeature,
                                     QWidget* theParent)
    : QDialog(theParent)
    , myDocument(theDocument)
{
  setWindowTitle(tr("Параметры выдавливания"));
  setMinimumWidth(480);

  myInitialSketch = static_cast<occad::Id>(
      theFeature.parameters().number("sketchId", 0.0));
  myInitialProfile = theFeature.parameters().text("profile");

  auto* aLayout = new QVBoxLayout(this);
  auto* aForm = new QFormLayout();

  mySketchCombo = new QComboBox(this);
  for (const auto& aSketch : myDocument.sketches())
  {
    const int anIndex = mySketchCombo->count();
    mySketchCombo->addItem(
        QStringLiteral("%1 (#%2)")
            .arg(QString::fromStdString(aSketch->name()))
            .arg(static_cast<int>(aSketch->id())),
        QVariant::fromValue<qulonglong>(aSketch->id()));
    if (aSketch->id() == myInitialSketch)
    {
      mySketchCombo->setCurrentIndex(anIndex);
    }
  }
  aForm->addRow(tr("Эскиз:"), mySketchCombo);

  myProfileCombo = new QComboBox(this);
  aForm->addRow(tr("Контур:"), myProfileCombo);

  myDistance = new QDoubleSpinBox(this);
  myDistance->setRange(0.01, 100000.0);
  myDistance->setDecimals(3);
  myDistance->setValue(theFeature.parameters().number("distance", 20.0));
  myDistance->setSuffix(tr(" мм"));
  aForm->addRow(tr("Глубина:"), myDistance);

  myMidplane = new QCheckBox(tr("В обе стороны от плоскости"), this);
  myMidplane->setChecked(theFeature.parameters().boolean("midplane", false));
  aForm->addRow(QString(), myMidplane);

  myOperation = new QComboBox(this);
  myOperation->addItem(tr("Новое тело"), QStringLiteral("new"));
  myOperation->addItem(tr("Объединить с телом"), QStringLiteral("fuse"));
  myOperation->addItem(tr("Вырезать из тела"), QStringLiteral("cut"));
  const QString anOperation =
      QString::fromStdString(theFeature.parameters().text("operation", "new"));
  const int anOperationIndex = myOperation->findData(anOperation);
  if (anOperationIndex >= 0)
  {
    myOperation->setCurrentIndex(anOperationIndex);
  }
  aForm->addRow(tr("Операция:"), myOperation);

  aLayout->addLayout(aForm);

  myHint = new QLabel(this);
  myHint->setWordWrap(true);
  myHint->setStyleSheet(QStringLiteral("color: #e0a060;"));
  aLayout->addWidget(myHint);

  myButtons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, this);
  aLayout->addWidget(myButtons);

  connect(mySketchCombo, QOverload<int>::of(&QComboBox::currentIndexChanged), this,
          [this](int) { rebuildProfiles(); });
  connect(myButtons, &QDialogButtonBox::accepted, this, &QDialog::accept);
  connect(myButtons, &QDialogButtonBox::rejected, this, &QDialog::reject);

  rebuildProfiles();
}

void ExtrudeEditDialog::rebuildProfiles()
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
  int aSelectedIndex = -1;
  for (const auto& aProfile : aProfiles)
  {
    const QString aKey = QString::fromStdString(aProfile.key);
    myProfileCombo->addItem(aProfile.label, aKey);
    if (aSelectedIndex < 0 && aKey == QString::fromStdString(myInitialProfile))
    {
      aSelectedIndex = myProfileCombo->count() - 1;
    }
  }
  if (aSelectedIndex >= 0)
  {
    myProfileCombo->setCurrentIndex(aSelectedIndex);
  }

  const bool hasProfiles = !aProfiles.empty();
  if (!hasProfiles)
  {
    myHint->setText(tr("В эскизе нет замкнутых контуров."));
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

ExtrudeEditDialog::Result ExtrudeEditDialog::result() const
{
  Result aResult;
  aResult.sketchId =
      static_cast<occad::Id>(mySketchCombo->currentData().toULongLong());
  aResult.profileKey = myProfileCombo->currentData().toString().toStdString();
  aResult.distance = myDistance->value();
  aResult.midplane = myMidplane->isChecked();
  aResult.operation = myOperation->currentData().toString().toStdString();
  return aResult;
}
