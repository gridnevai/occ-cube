#include "ui/mainwindow.h"
#include "ui/constraintdialog.h"
#include "ui/exchangesettingsdialog.h"
#include "ui/extrudeeditdialog.h"
#include "ui/featureeditdialog.h"
#include "ui/extrudedialog.h"
#include "ui/patterndialog.h"
#include "ui/occtview.h"

#include "core/Body.h"
#include "core/Document.h"
#include "core/Feature.h"
#include "core/FeatureRegistry.h"
#include "core/RebuildContext.h"
#include "core/ShapeIO.h"
#include "core/SketchPlane.h"
#include "core/TopoNaming.h"
#include "core/Types.h"
#include "core/features/BoxFeature.h"
#include "core/features/BooleanFeature.h"
#include "core/features/ExtrudeFeature.h"
#include "core/features/FilletFeature.h"
#include "core/features/ImportedFeature.h"
#include "core/features/PatternFeature.h"

#include <QAbstractItemView>
#include <QAction>
#include <QActionGroup>
#include <QColor>
#include <QIcon>
#include <QInputDialog>
#include <QStringList>
#include <QVariant>
#include <QComboBox>
#include <QDir>
#include <QDockWidget>
#include <QFileDialog>
#include <BRep_Builder.hxx>
#include <TopoDS_Compound.hxx>
#include <QFileInfo>
#include <QFont>
#include <QHeaderView>
#include <QLabel>
#include <QMenu>
#include <QMenuBar>
#include <QMessageBox>
#include <QStatusBar>
#include <QStyle>
#include <QToolBar>
#include <QTreeWidget>
#include <QTreeWidgetItem>

#include <algorithm>
#include <cmath>
#include <utility>

namespace
{
constexpr int kBodyIdRole = Qt::UserRole + 1;
constexpr int kSketchIdRole = Qt::UserRole;
constexpr int kFeatureIdRole = Qt::UserRole + 2;

QIcon actionIcon(const char* theName)
{
  return QIcon(QStringLiteral(":/icons/%1.svg").arg(QString::fromLatin1(theName)));
}

QString operationWord(int theCount)
{
  const int aLastTwo = theCount % 100;
  const int aLast = theCount % 10;
  if (aLast == 1 && aLastTwo != 11)
  {
    return QStringLiteral("операция");
  }
  if (aLast >= 2 && aLast <= 4 && (aLastTwo < 12 || aLastTwo > 14))
  {
    return QStringLiteral("операции");
  }
  return QStringLiteral("операций");
}

gp_Ax3 sketchPlaneFromIndex(int theIndex)
{
  const gp_Pnt anOrigin(0.0, 0.0, 0.0);
  switch (theIndex)
  {
  case 1: // XZ
    return gp_Ax3(anOrigin, gp_Dir(0.0, -1.0, 0.0), gp_Dir(1.0, 0.0, 0.0));
  case 2: // YZ
    return gp_Ax3(anOrigin, gp_Dir(1.0, 0.0, 0.0), gp_Dir(0.0, 1.0, 0.0));
  case 0:
  default: // XY
    return gp_Ax3(anOrigin, gp_Dir(0.0, 0.0, 1.0), gp_Dir(1.0, 0.0, 0.0));
  }
}
} // namespace

MainWindow::MainWindow(QWidget* theParent)
    : QMainWindow(theParent)
{
  resize(1400, 840);

  myView = new OcctView(this);
  setCentralWidget(myView);

  createDocumentDock();
  createPropertiesDock();
  createToolBar();
  createSketchToolBar();
  createMenus();
  createDocument();

  connect(myView, &OcctView::selectionChanged, this, &MainWindow::updateProperties);
  connect(myView, &OcctView::sketchChanged, this, &MainWindow::updateSketchStatus);
  connect(myView, &OcctView::sketchEditStarted, this,
          [this] { beginUndoStep(tr("Изменение размера")); });
  connect(myView, &OcctView::sketchSelectionChanged, this, [this]
  {
    if (!myView->isSketchMode())
    {
      return;
    }
    occad::Sketch* aSketch = myView->currentSketch();
    const occad::Id aConstraintId = myView->selectedSketchConstraint();
    if (aSketch && aConstraintId != occad::InvalidId
        && aSketch->constraint(aConstraintId))
    {
      statusBar()->showMessage(
          tr("Ограничение выбрано • двойной клик — изменить, Delete — удалить"));
      return;
    }
    updateSketchStatus();
  });
  connect(myView, &OcctView::sketchError, this,
          [this](const QString& theMessage)
          {
            statusBar()->showMessage(tr("Ошибка эскиза: %1").arg(theMessage), 7000);
          });
  connect(myView, &OcctView::snapChanged, this,
          [this](const QString& theMessage)
          {
            if (!theMessage.isEmpty())
            {
              statusBar()->showMessage(theMessage, 1500);
            }
          });
  connect(myTree, &QTreeWidget::itemDoubleClicked, this,
          &MainWindow::editTreeItem);
  connect(myTree, &QTreeWidget::customContextMenuRequested, this,
          &MainWindow::showTreeContextMenu);

  rebuildDocument();
  updateWindowTitle();

  myHintLabel = new QLabel(
      tr("ЛКМ — вращение, СКМ — панорама, ПКМ / колесо — масштаб"), this);
  myHintLabel->setStyleSheet(QStringLiteral("color: #9aa4b2; padding-right: 12px;"));
  statusBar()->addPermanentWidget(myHintLabel);
}

MainWindow::~MainWindow() = default;

void MainWindow::createDocument()
{
  myDocument = std::make_unique<occad::Document>("Куб");
  myUndo.reset();

  occad::Body& aBody = myDocument->addBody("Деталь 1");
  auto aBox = occad::FeatureRegistry::instance().create(occad::BoxFeature::kTypeId,
                                                       myDocument->nextId());
  aBody.addFeature(std::move(aBox));
}

void MainWindow::createDocumentDock()
{
  myTree = new QTreeWidget(this);
  myTree->setColumnCount(2);
  myTree->setHeaderLabels({tr("Операция"), tr("Параметры")});
  myTree->setRootIsDecorated(true);
  myTree->setAlternatingRowColors(true);
  myTree->setSelectionMode(QAbstractItemView::SingleSelection);
  myTree->header()->setSectionResizeMode(0, QHeaderView::ResizeToContents);
  myTree->header()->setSectionResizeMode(1, QHeaderView::Stretch);
  myTree->setContextMenuPolicy(Qt::CustomContextMenu);

  auto* aDock = new QDockWidget(tr("История построения"), this);
  aDock->setObjectName(QStringLiteral("documentDock"));
  aDock->setFeatures(QDockWidget::DockWidgetMovable | QDockWidget::DockWidgetFloatable);
  aDock->setWidget(myTree);
  addDockWidget(Qt::LeftDockWidgetArea, aDock);
  resizeDocks({aDock}, {360}, Qt::Horizontal);
}

void MainWindow::createPropertiesDock()
{
  myProperties = new QTreeWidget(this);
  myProperties->setColumnCount(2);
  myProperties->setHeaderLabels({tr("Свойство"), tr("Значение")});
  myProperties->setRootIsDecorated(false);
  myProperties->setAlternatingRowColors(true);
  myProperties->header()->setSectionResizeMode(0, QHeaderView::ResizeToContents);
  myProperties->header()->setSectionResizeMode(1, QHeaderView::Stretch);

  auto* aDock = new QDockWidget(tr("Свойства"), this);
  aDock->setObjectName(QStringLiteral("propertiesDock"));
  aDock->setFeatures(QDockWidget::DockWidgetMovable | QDockWidget::DockWidgetFloatable);
  aDock->setWidget(myProperties);
  addDockWidget(Qt::RightDockWidgetArea, aDock);
  resizeDocks({aDock}, {260}, Qt::Horizontal);

  updateProperties();
}

void MainWindow::updateProperties()
{
  if (!myProperties)
  {
    return;
  }

  myProperties->clear();
  const auto aRows = myView->selectionProperties();
  if (aRows.isEmpty())
  {
    auto* aPlaceholder = new QTreeWidgetItem(myProperties, {tr("Ничего не выбрано"), QString()});
    aPlaceholder->setFirstColumnSpanned(true);
    aPlaceholder->setForeground(0, QColor(QStringLiteral("#7a8494")));
    return;
  }

  for (const auto& aRow : aRows)
  {
    new QTreeWidgetItem(myProperties, {aRow.first, aRow.second});
  }
}

void MainWindow::createToolBar()
{
  QToolBar* aBar = addToolBar(tr("Инструменты"));
  aBar->setMovable(false);
  aBar->setFloatable(false);
  aBar->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
  aBar->setIconSize(QSize(18, 18));

  QStyle* aStyle = style();

  QAction* aRebuild = aBar->addAction(actionIcon("rebuild"), tr("Перестроить"), this,
                                      &MainWindow::rebuildDocument);
  aRebuild->setShortcut(QKeySequence(Qt::Key_F5));
  aRebuild->setToolTip(tr("Перестроить документ (F5)"));

  myUndoAction = aBar->addAction(actionIcon("undo"), tr("Отменить"), this,
                                 &MainWindow::undo);
  myUndoAction->setShortcut(QKeySequence::Undo);
  myRedoAction = aBar->addAction(actionIcon("redo"), tr("Повторить"), this,
                                 &MainWindow::redo);
  myRedoAction->setShortcut(QKeySequence::Redo);

  QAction* aSketch = aBar->addAction(actionIcon("sketch"), tr("Эскиз"), this,
                                     &MainWindow::startSketch);
  aSketch->setShortcut(QKeySequence(QStringLiteral("Ctrl+E")));
  aSketch->setToolTip(tr("Создать эскиз на плоскости (Ctrl+E)"));

  QAction* aExtrude = aBar->addAction(actionIcon("extrude"), tr("Выдавить…"), this,
                                      &MainWindow::extrudeSketch);
  aExtrude->setShortcut(QKeySequence(QStringLiteral("Ctrl+Shift+E")));
  aExtrude->setToolTip(tr("Выдавить замкнутый контур эскиза (Ctrl+Shift+E)"));

  QAction* aFit = aBar->addAction(actionIcon("fit"), tr("Подогнать"), this,
                                  &MainWindow::fitAll);
  aFit->setShortcut(QKeySequence(Qt::Key_F));
  aFit->setToolTip(tr("Вписать модель в окно (F)"));

  QAction* aAxo = aBar->addAction(actionIcon("iso"), tr("Изометрия"), this,
                                  [this] { myView->setAxo(); });
  aAxo->setShortcut(QKeySequence(QStringLiteral("Ctrl+1")));

  QAction* aFront = aBar->addAction(actionIcon("front"), tr("Спереди"), this,
                                    [this] { myView->setFront(); });
  aFront->setShortcut(QKeySequence(QStringLiteral("Ctrl+2")));

  QAction* aTop = aBar->addAction(actionIcon("top"), tr("Сверху"), this,
                                  [this] { myView->setTop(); });
  aTop->setShortcut(QKeySequence(QStringLiteral("Ctrl+3")));

  QAction* aRight = aBar->addAction(actionIcon("right"), tr("Справа"), this,
                                    [this] { myView->setRight(); });
  aRight->setShortcut(QKeySequence(QStringLiteral("Ctrl+4")));

  aBar->addSeparator();

  QAction* aWireframe = aBar->addAction(actionIcon("wireframe"), tr("Каркас"));
  aWireframe->setCheckable(true);
  aWireframe->setShortcut(QKeySequence(QStringLiteral("Ctrl+W")));
  connect(aWireframe, &QAction::toggled, this,
          [this](bool theOn) { myView->setShading(!theOn); });

  QAction* aTrihedron = aBar->addAction(actionIcon("trihedron"), tr("Триэдр"));
  aTrihedron->setCheckable(true);
  aTrihedron->setChecked(true);
  connect(aTrihedron, &QAction::toggled, this,
          [this](bool theOn) { myView->setTrihedron(theOn); });

  aBar->addSeparator();

  QAction* aShot = aBar->addAction(actionIcon("snapshot"), tr("Снимок…"), this,
                                   &MainWindow::saveImageDialog);
  aShot->setShortcut(QKeySequence(Qt::Key_F12));
  aShot->setToolTip(tr("Сохранить изображение сцены (F12)"));

  // Вторая панель: выбор и вспомогательная геометрия.
  auto* aViewBar = new QToolBar(tr("Выбор и вид"), this);
  aViewBar->setObjectName(QStringLiteral("viewBar"));
  aViewBar->setMovable(false);
  aViewBar->setFloatable(false);
  aViewBar->setIconSize(QSize(18, 18));
  aViewBar->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
  addToolBarBreak(Qt::TopToolBarArea);
  addToolBar(Qt::TopToolBarArea, aViewBar);

  auto* aFilterLabel = new QLabel(tr("Выбор:"), this);
  aFilterLabel->setStyleSheet(QStringLiteral("color: #9aa4b2; padding: 0 4px;"));
  aViewBar->addWidget(aFilterLabel);

  auto* aFilter = new QComboBox(this);
  aFilter->addItem(tr("Грани"), static_cast<int>(OcctView::SelectionFilter::Face));
  aFilter->addItem(tr("Рёбра"), static_cast<int>(OcctView::SelectionFilter::Edge));
  aFilter->addItem(tr("Вершины"), static_cast<int>(OcctView::SelectionFilter::Vertex));
  aFilter->addItem(tr("Тела"), static_cast<int>(OcctView::SelectionFilter::Body));
  aFilter->addItem(tr("Все"), static_cast<int>(OcctView::SelectionFilter::Any));
  aFilter->setCurrentIndex(0);
  aViewBar->addWidget(aFilter);

  connect(aFilter, QOverload<int>::of(&QComboBox::currentIndexChanged), this,
          [this, aFilter](int theIndex)
          {
            myView->setSelectionFilter(
                static_cast<OcctView::SelectionFilter>(aFilter->itemData(theIndex).toInt()));
            updateProperties();
          });

  aViewBar->addSeparator();

  QAction* aGrid = aViewBar->addAction(actionIcon("grid"), tr("Сетка"));
  aGrid->setCheckable(true);
  aGrid->setChecked(true);
  connect(aGrid, &QAction::toggled, this, [this](bool theOn) { myView->setGridVisible(theOn); });

  QAction* aPlanes = aViewBar->addAction(actionIcon("planes"), tr("Плоскости"));
  aPlanes->setCheckable(true);
  connect(aPlanes, &QAction::toggled, this,
          [this](bool theOn) { myView->setDatumPlanesVisible(theOn); });

  QAction* aPerspective = aViewBar->addAction(actionIcon("perspective"), tr("Перспектива"));
  aPerspective->setCheckable(true);
  connect(aPerspective, &QAction::toggled, this,
          [this](bool theOn) { myView->setPerspective(theOn); });

  aViewBar->addSeparator();

  QAction* aSnap = aViewBar->addAction(actionIcon("snap"), tr("Привязки"));
  aSnap->setCheckable(true);
  aSnap->setToolTip(tr("Подсветка ближайшей вершины под курсором"));
  connect(aSnap, &QAction::toggled, this,
          [this](bool theOn) { myView->setSnapEnabled(theOn); });

  QAction* aHLR = aViewBar->addAction(actionIcon("hlr"), tr("HLR"));
  aHLR->setCheckable(true);
  aHLR->setToolTip(tr("Удаление невидимых линий"));
  connect(aHLR, &QAction::toggled, this, [this](bool theOn) { myView->setHLR(theOn); });
}

void MainWindow::createMenus()
{
  QMenu* aFileMenu = menuBar()->addMenu(tr("Файл"));
  QAction* anOpen = aFileMenu->addAction(actionIcon("open"), tr("Открыть…"), this,
                                         &MainWindow::openDocument);
  anOpen->setShortcut(QKeySequence::Open);
  QAction* aSave = aFileMenu->addAction(actionIcon("save"), tr("Сохранить"), this,
                                        &MainWindow::saveDocument);
  aSave->setShortcut(QKeySequence::Save);
  QAction* aSaveAs = aFileMenu->addAction(actionIcon("saveas"), tr("Сохранить как…"),
                                          this, &MainWindow::saveDocumentAs);
  aSaveAs->setShortcut(QKeySequence(QStringLiteral("Ctrl+Shift+S")));
  aFileMenu->addSeparator();
  QAction* anImport = aFileMenu->addAction(actionIcon("import"), tr("Импорт…"), this,
                                           &MainWindow::importFile);
  anImport->setShortcut(QKeySequence(QStringLiteral("Ctrl+I")));
  QMenu* anExportMenu = aFileMenu->addMenu(actionIcon("export"), tr("Экспорт"));
  anExportMenu->addAction(actionIcon("step"), tr("STEP…"), this, &MainWindow::exportStep);
  anExportMenu->addAction(actionIcon("iges"), tr("IGES…"), this, &MainWindow::exportIges);
  anExportMenu->addAction(actionIcon("stl"), tr("STL…"), this, &MainWindow::exportStl);
  anExportMenu->addAction(actionIcon("brep"), tr("BREP…"), this, &MainWindow::exportBrep);
  anExportMenu->addAction(actionIcon("saveas"), tr("OCAF (.xbf)…"), this,
                          &MainWindow::exportOcaf);
  aFileMenu->addSeparator();
  aFileMenu->addAction(actionIcon("exit"), tr("Выход"), this, &QWidget::close);

  QMenu* anEditMenu = menuBar()->addMenu(tr("Правка"));
  if (myUndoAction)
  {
    anEditMenu->addAction(myUndoAction);
  }
  if (myRedoAction)
  {
    anEditMenu->addAction(myRedoAction);
  }

  QMenu* aOperationsMenu = menuBar()->addMenu(tr("Операции"));
  aOperationsMenu->addAction(actionIcon("sketch"), tr("Эскиз…"), this,
                             &MainWindow::startSketch);
  aOperationsMenu->addAction(actionIcon("extrude"), tr("Выдавить…"), this,
                             &MainWindow::extrudeSketch);
  aOperationsMenu->addSeparator();
  aOperationsMenu->addAction(actionIcon("boolean"), tr("Булево…"), this,
                             &MainWindow::booleanOperation);
  aOperationsMenu->addAction(actionIcon("pattern"), tr("Массив…"), this,
                             &MainWindow::patternOperation);
  aOperationsMenu->addAction(actionIcon("fillet"), tr("Скругление…"), this,
                             &MainWindow::applyFillet);
  aOperationsMenu->addAction(actionIcon("chamfer"), tr("Фаска…"), this,
                             &MainWindow::applyChamfer);
  aOperationsMenu->addSeparator();
  aOperationsMenu->addAction(actionIcon("hide"), tr("Скрыть / показать тело"), this,
                             &MainWindow::toggleBodyVisibility);
  aOperationsMenu->addSeparator();
  aOperationsMenu->addAction(actionIcon("rebuild"), tr("Перестроить"), this,
                             &MainWindow::rebuildDocument);
}

void MainWindow::createSketchToolBar()
{
  mySketchBar = new QToolBar(tr("Эскиз"), this);
  mySketchBar->setObjectName(QStringLiteral("sketchBar"));
  mySketchBar->setMovable(false);
  mySketchBar->setFloatable(false);
  mySketchBar->setIconSize(QSize(18, 18));
  mySketchBar->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
  addToolBarBreak(Qt::TopToolBarArea);
  addToolBar(Qt::TopToolBarArea, mySketchBar);

  mySketchTools = new QActionGroup(this);
  mySketchTools->setExclusive(true);

  const auto addTool = [this](const QString& theText, const char* theIcon,
                              OcctView::SketchTool theTool, bool theChecked)
  {
    QAction* anAction = mySketchBar->addAction(actionIcon(theIcon), theText);
    anAction->setCheckable(true);
    anAction->setChecked(theChecked);
    mySketchTools->addAction(anAction);
    connect(anAction, &QAction::triggered, this,
            [this, theTool] { myView->setSketchTool(theTool); });
    return anAction;
  };

  addTool(tr("Выбор / тянуть"), "select", OcctView::SketchTool::Select, true);
  addTool(tr("Линия"), "line", OcctView::SketchTool::Line, false);
  addTool(tr("Полилиния"), "polyline", OcctView::SketchTool::Polyline, false);
  addTool(tr("Прямоугольник"), "rectangle", OcctView::SketchTool::Rectangle, false);
  addTool(tr("Окружность"), "circle", OcctView::SketchTool::Circle, false);
  addTool(tr("Дуга"), "arc", OcctView::SketchTool::Arc, false);
  addTool(tr("Сплайн"), "spline", OcctView::SketchTool::Spline, false);

  mySketchBar->addSeparator();

  QAction* aHorizontal = mySketchBar->addAction(actionIcon("horizontal"), tr("Горизонталь"));
  connect(aHorizontal, &QAction::triggered, this,
          [this] { applySketchConstraint(true); });

  QAction* aVertical = mySketchBar->addAction(actionIcon("vertical"), tr("Вертикаль"));
  connect(aVertical, &QAction::triggered, this,
          [this] { applySketchConstraint(false); });

  QAction* aDimension = mySketchBar->addAction(actionIcon("dimension"), tr("Размер…"));
  connect(aDimension, &QAction::triggered, this, &MainWindow::applySketchDimension);

  QAction* aConstraint = mySketchBar->addAction(actionIcon("constraint"), tr("Ограничение…"));
  connect(aConstraint, &QAction::triggered, this,
          &MainWindow::applySketchConstraintDialog);

  QAction* aShowAnnotations =
      mySketchBar->addAction(actionIcon("dimension"), tr("Размеры и связи"));
  aShowAnnotations->setCheckable(true);
  aShowAnnotations->setChecked(myView->sketchAnnotationsVisible());
  aShowAnnotations->setToolTip(tr("Показывать размеры и ограничения на эскизе"));
  connect(aShowAnnotations, &QAction::toggled, this,
          [this](bool theOn) { myView->setSketchAnnotationsVisible(theOn); });

  mySketchBar->addSeparator();

  QAction* aDone = mySketchBar->addAction(actionIcon("done"), tr("Готово"));
  connect(aDone, &QAction::triggered, this, &MainWindow::finishSketch);

  mySketchBar->setVisible(false);
}

void MainWindow::startSketch()
{
  if (!myDocument)
  {
    return;
  }
  if (myView->isSketchMode())
  {
    finishSketch();
    return;
  }

  gp_Ax3 aSketchPlane;
  bool isFacePlane = false;
  occad::Id aFaceBodyId = occad::InvalidId;
  std::string aFaceName;
  std::string aFaceFallback;
  if (const std::optional<OcctView::SelectedFace> aSelectedFace =
          myView->selectedFace())
  {
    QString anError;
    const std::optional<gp_Ax3> aPlane =
        occad::sketchPlaneFromFace(aSelectedFace->face, &anError);
    if (!aPlane)
    {
      QMessageBox::warning(
          this, tr("Новый эскиз"),
          anError.isEmpty() ? tr("Не удалось построить плоскость по грани") : anError);
      return;
    }
    aSketchPlane = *aPlane;
    isFacePlane = true;
    aFaceBodyId = aSelectedFace->bodyId;
    if (occad::Body* aBody = myDocument->body(aFaceBodyId))
    {
      aFaceName = aBody->topoNames().nameOf(aSelectedFace->face);
      aFaceFallback =
          occad::TopoNaming::describe(aBody->shape(), aSelectedFace->face).toStdString();
    }
  }
  else
  {
    const QStringList aPlanes{tr("XY — сверху"), tr("XZ — спереди"),
                              tr("YZ — справа")};
    bool isOk = false;
    const QString aChoice = QInputDialog::getItem(
        this, tr("Новый эскиз"), tr("Плоскость эскиза:"), aPlanes, 0, false, &isOk);
    if (!isOk)
    {
      return;
    }
    const int anIndex = std::max(0, static_cast<int>(aPlanes.indexOf(aChoice)));
    aSketchPlane = sketchPlaneFromIndex(anIndex);
  }

  beginUndoStep(tr("Создание эскиза"));
  const int aNumber = static_cast<int>(myDocument->sketches().size()) + 1;
  occad::Sketch& aSketch = myDocument->addSketch(
      QStringLiteral("Эскиз %1").arg(aNumber).toStdString(), aSketchPlane);
  if (isFacePlane && aFaceBodyId != occad::InvalidId)
  {
    myDocument->bindSketchToFace(aSketch.id(), aFaceBodyId, aFaceName, aFaceFallback);
  }

  myView->enterSketchMode(&aSketch);
  if (mySketchBar)
  {
    mySketchBar->setVisible(true);
  }
  if (mySketchTools && !mySketchTools->actions().isEmpty())
  {
    mySketchTools->actions().first()->setChecked(true);
  }
  refreshTree();
  updateSketchStatus();
  updateUndoActions();
  if (isFacePlane)
  {
    statusBar()->showMessage(tr("Эскиз построен на выбранной грани"), 4000);
  }
}

void MainWindow::finishSketch()
{
  if (!myView->isSketchMode())
  {
    return;
  }

  solveSketch();
  myView->exitSketchMode();
  if (mySketchBar)
  {
    mySketchBar->setVisible(false);
  }
  myHintLabel->setText(
      tr("ЛКМ — вращение, СКМ — панорама, ПКМ / колесо — масштаб"));
  rebuildDocument();
  updateUndoActions();
  statusBar()->showMessage(tr("Эскиз завершён"), 4000);
}

void MainWindow::extrudeSketch()
{
  if (!myDocument)
  {
    return;
  }
  if (myView->isSketchMode())
  {
    finishSketch();
  }
  if (myDocument->sketches().empty())
  {
    statusBar()->showMessage(tr("Сначала создайте эскиз"), 5000);
    return;
  }

  ExtrudeDialog aDialog(*myDocument, this);
  if (aDialog.exec() != QDialog::Accepted || !aDialog.hasProfiles())
  {
    return;
  }

  const ExtrudeDialog::Result aOptions = aDialog.result();
  occad::Sketch* aSketch = myDocument->sketch(aOptions.sketchId);
  if (!aSketch)
  {
    return;
  }

  occad::Body* aTargetBody = nullptr;
  if (aOptions.operation != "new")
  {
    aTargetBody = myDocument->body(aOptions.targetBodyId);
    if (!aTargetBody)
    {
      QMessageBox::warning(this, tr("Выдавливание"),
                           tr("Не выбрано тело для операции"));
      return;
    }
  }
  else
  {
    const int aBodyNumber = static_cast<int>(myDocument->bodies().size()) + 1;
    aTargetBody = &myDocument->addBody(
        QStringLiteral("Деталь %1").arg(aBodyNumber).toStdString());
  }

  auto aFeature = occad::FeatureRegistry::instance().create(
      occad::ExtrudeFeature::kTypeId, myDocument->nextId());
  aFeature->parameters().set("sketchId", static_cast<double>(aSketch->id()));
  aFeature->parameters().set("profile", aOptions.profileKey);
  aFeature->parameters().set("distance", aOptions.distance);
  aFeature->parameters().set("midplane", aOptions.midplane);
  aFeature->parameters().set("operation", aOptions.operation);
  aFeature->setName(aOptions.operation == "cut"    ? "Вырезание"
                    : aOptions.operation == "fuse" ? "Объединение"
                                                   : "Выдавливание");
  aTargetBody->addFeature(std::move(aFeature));
  aTargetBody->setVisible(true);

  rebuildDocument();
  myView->setAxo();
  myView->fitAll();
  statusBar()->showMessage(
      tr("Выдавливание: %1 мм%2, тело «%3»")
          .arg(QString::number(aOptions.distance, 'g', 6))
          .arg(aOptions.midplane ? tr(" (в обе стороны)") : QString())
          .arg(QString::fromStdString(aTargetBody->name())),
      6000);
}

int MainWindow::chooseBodyIndex(const QString& theTitle, int theExclude)
{
  if (!myDocument)
  {
    return -1;
  }

  QStringList aLabels;
  std::vector<int> anIndices;
  for (int i = 0; i < static_cast<int>(myDocument->bodies().size()); ++i)
  {
    if (i == theExclude)
    {
      continue;
    }
    const occad::Body& aBody = *myDocument->bodies()[static_cast<std::size_t>(i)];
    QString aLabel = QStringLiteral("%1 — #%2")
                         .arg(QString::fromStdString(aBody.name()))
                         .arg(static_cast<int>(aBody.id()));
    if (!aBody.isVisible())
    {
      aLabel += tr(" (скрыто)");
    }
    aLabels << aLabel;
    anIndices.push_back(i);
  }
  if (aLabels.isEmpty())
  {
    return -1;
  }
  if (aLabels.size() == 1)
  {
    return anIndices.front();
  }

  bool isOk = false;
  const QString aChoice = QInputDialog::getItem(this, theTitle, tr("Тело:"), aLabels, 0,
                                                false, &isOk);
  if (!isOk)
  {
    return -1;
  }
  const int anIndex = static_cast<int>(aLabels.indexOf(aChoice));
  return anIndex >= 0 ? anIndices[static_cast<std::size_t>(anIndex)] : -1;
}

occad::Id MainWindow::selectedBodyId() const
{
  QTreeWidgetItem* anItem = myTree ? myTree->currentItem() : nullptr;
  while (anItem)
  {
    const auto anId = static_cast<occad::Id>(anItem->data(0, kBodyIdRole).toULongLong());
    if (anId != occad::InvalidId)
    {
      return anId;
    }
    anItem = anItem->parent();
  }
  return occad::InvalidId;
}

void MainWindow::booleanOperation()
{
  if (!myDocument || myDocument->bodies().size() < 2)
  {
    statusBar()->showMessage(tr("Для булевой операции нужно минимум два тела"), 5000);
    return;
  }

  const int anIndexA = chooseBodyIndex(tr("Булево: тело A"));
  if (anIndexA < 0)
  {
    return;
  }
  const int anIndexB = chooseBodyIndex(tr("Булево: тело B"), anIndexA);
  if (anIndexB < 0)
  {
    return;
  }

  const QStringList anOperations{tr("Объединение (A ∪ B)"), tr("Вычитание (A − B)"),
                                 tr("Пересечение (A ∩ B)")};
  bool isOk = false;
  const QString anOperation = QInputDialog::getItem(
      this, tr("Булево"), tr("Операция:"), anOperations, 0, false, &isOk);
  if (!isOk)
  {
    return;
  }
  const int anOperationIndex = static_cast<int>(anOperations.indexOf(anOperation));
  const std::string anOperationId =
      anOperationIndex == 1 ? "cut" : (anOperationIndex == 2 ? "common" : "fuse");

  occad::Body& aBodyA = *myDocument->bodies()[static_cast<std::size_t>(anIndexA)];
  occad::Body& aBodyB = *myDocument->bodies()[static_cast<std::size_t>(anIndexB)];

  beginUndoStep(tr("Булева операция"));
  const int aBodyNumber = static_cast<int>(myDocument->bodies().size()) + 1;
  occad::Body& aResult = myDocument->addBody(
      QStringLiteral("Результат %1").arg(aBodyNumber).toStdString());
  auto aFeature = occad::FeatureRegistry::instance().create(
      occad::BooleanFeature::kTypeId, myDocument->nextId());
  aFeature->parameters().set("bodyA", static_cast<double>(aBodyA.id()));
  aFeature->parameters().set("bodyB", static_cast<double>(aBodyB.id()));
  aFeature->parameters().set("operation", anOperationId);
  aFeature->setName(anOperationId == "cut"      ? "Вычитание"
                    : anOperationId == "common" ? "Пересечение"
                                                : "Объединение");
  aResult.addFeature(std::move(aFeature));

  // Исходные тела остаются в документе, но скрываются.
  aBodyA.setVisible(false);
  aBodyB.setVisible(false);

  rebuildDocument();
  myView->setAxo();
  myView->fitAll();
  statusBar()->showMessage(tr("Булева операция выполнена: %1").arg(anOperation), 6000);
}

void MainWindow::applyFillet()
{
  addFillet(false);
}

void MainWindow::applyChamfer()
{
  addFillet(true);
}

void MainWindow::patternOperation()
{
  if (!myDocument || myDocument->bodies().empty())
  {
    statusBar()->showMessage(tr("В документе нет тел"), 5000);
    return;
  }

  PatternDialog aDialog(*myDocument, selectedBodyId(), this);
  if (aDialog.exec() != QDialog::Accepted)
  {
    return;
  }

  const PatternDialog::Result anOptions = aDialog.result();
  occad::Body* aBody = myDocument->body(anOptions.bodyId);
  if (!aBody)
  {
    QMessageBox::warning(this, tr("Массив"), tr("Тело для массива не найдено"));
    return;
  }
  if (!aBody->isValid() || aBody->shape().IsNull())
  {
    QMessageBox::warning(this, tr("Массив"),
                         tr("Сначала постройте тело без ошибок"));
    return;
  }

  auto aFeature = occad::FeatureRegistry::instance().create(
      occad::PatternFeature::kTypeId, myDocument->nextId());
  if (!aFeature)
  {
    return;
  }
  aFeature->parameters().set("mode", anOptions.mode);
  aFeature->parameters().set("count", static_cast<double>(anOptions.count));
  aFeature->parameters().set("dx", anOptions.dx);
  aFeature->parameters().set("dy", anOptions.dy);
  aFeature->parameters().set("dz", anOptions.dz);
  aFeature->parameters().set("angle", anOptions.angle);
  aFeature->parameters().set("axis", anOptions.axis);
  aFeature->parameters().set("centerX", anOptions.centerX);
  aFeature->parameters().set("centerY", anOptions.centerY);
  aFeature->parameters().set("centerZ", anOptions.centerZ);
  aFeature->setName(anOptions.mode == "circular" ? "Круговой массив"
                                                 : "Линейный массив");
  beginUndoStep(tr("Массив"));
  aBody->addFeature(std::move(aFeature));
  aBody->setVisible(true);

  rebuildDocument();
  myView->setAxo();
  myView->fitAll();
  statusBar()->showMessage(
      tr("%1: экземпляров %2")
          .arg(anOptions.mode == "circular" ? tr("Круговой массив")
                                            : tr("Линейный массив"))
          .arg(anOptions.count),
      6000);
}

void MainWindow::addFillet(bool theChamfer)
{
  if (!myDocument || myDocument->bodies().empty())
  {
    statusBar()->showMessage(tr("В документе нет тел"), 5000);
    return;
  }

  // Рёбра, выбранные в 3D (фильтр «Рёбра»).
  const auto aSelectedEdges = myView->selectedEdges();
  occad::Id anEdgeBodyId = occad::InvalidId;
  std::vector<TopoDS_Edge> anEdges;
  for (const auto& aSelected : aSelectedEdges)
  {
    if (aSelected.bodyId == occad::InvalidId)
    {
      continue;
    }
    if (anEdgeBodyId == occad::InvalidId)
    {
      anEdgeBodyId = aSelected.bodyId;
    }
    else if (anEdgeBodyId != aSelected.bodyId)
    {
      statusBar()->showMessage(tr("Выберите рёбра только одного тела"), 5000);
      return;
    }
    anEdges.push_back(aSelected.edge);
  }

  int anIndex = -1;
  if (anEdgeBodyId != occad::InvalidId)
  {
    for (int i = 0; i < static_cast<int>(myDocument->bodies().size()); ++i)
    {
      if (myDocument->bodies()[static_cast<std::size_t>(i)]->id() == anEdgeBodyId)
      {
        anIndex = i;
        break;
      }
    }
  }

  if (anIndex < 0)
  {
    const occad::Id aSelectedId = selectedBodyId();
    if (aSelectedId != occad::InvalidId)
    {
      for (int i = 0; i < static_cast<int>(myDocument->bodies().size()); ++i)
      {
        if (myDocument->bodies()[static_cast<std::size_t>(i)]->id() == aSelectedId)
        {
          anIndex = i;
          break;
        }
      }
    }
  }
  if (anIndex < 0)
  {
    anIndex = chooseBodyIndex(theChamfer ? tr("Фаска") : tr("Скругление"));
  }
  if (anIndex < 0)
  {
    return;
  }

  bool isOk = false;
  const double aRadius = QInputDialog::getDouble(
      this, theChamfer ? tr("Фаска") : tr("Скругление"),
      theChamfer ? tr("Расстояние фаски, мм:") : tr("Радиус скругления, мм:"),
      2.0, 0.01, 1000.0, 3, &isOk);
  if (!isOk)
  {
    return;
  }

  occad::Body& aBody = *myDocument->bodies()[static_cast<std::size_t>(anIndex)];
  auto aFeature = occad::FeatureRegistry::instance().create(
      occad::FilletFeature::kTypeId, myDocument->nextId());
  aFeature->parameters().set("radius", aRadius);
  aFeature->parameters().set("chamfer", theChamfer);
  if (!anEdges.empty())
  {
    aFeature->parameters().set(
        "edges", occad::FilletFeature::encodeEdges(aBody.topoNames(), aBody.shape(),
                                                   anEdges));
  }
  aFeature->setName(theChamfer ? "Фаска" : "Скругление");
  beginUndoStep(theChamfer ? tr("Фаска") : tr("Скругление"));
  aBody.addFeature(std::move(aFeature));
  aBody.setVisible(true);

  rebuildDocument();
  myView->setAxo();
  myView->fitAll();
  statusBar()->showMessage(
      tr("%1 %2 мм, %3")
          .arg(theChamfer ? tr("Фаска") : tr("Скругление"))
          .arg(QString::number(aRadius, 'g', 6))
          .arg(anEdges.empty() ? tr("все рёбра")
                               : tr("рёбер: %1").arg(static_cast<int>(anEdges.size()))),
      6000);
}

void MainWindow::toggleBodyVisibility()
{
  if (!myDocument)
  {
    return;
  }
  occad::Id anId = selectedBodyId();
  occad::Body* aBody = anId != occad::InvalidId ? myDocument->body(anId) : nullptr;
  if (!aBody)
  {
    const int anIndex = chooseBodyIndex(tr("Видимость тела"));
    if (anIndex < 0)
    {
      return;
    }
    aBody = myDocument->bodies()[static_cast<std::size_t>(anIndex)].get();
  }

  beginUndoStep(tr("Видимость тела"));
  aBody->setVisible(!aBody->isVisible());
  rebuildDocument();
  statusBar()->showMessage(
      tr("Тело «%1» %2")
          .arg(QString::fromStdString(aBody->name()))
          .arg(aBody->isVisible() ? tr("показано") : tr("скрыто")),
      4000);
}

void MainWindow::solveSketch()
{
  occad::Sketch* aSketch = myView->currentSketch();
  if (!aSketch)
  {
    return;
  }

  QString anError;
  const auto aStatus = aSketch->solve(&anError);
  if (aStatus == occad::Sketch::SolveStatus::Failed)
  {
    statusBar()->showMessage(tr("Ошибка эскиза: %1").arg(anError), 8000);
    return;
  }

  myView->refreshSketch();
  updateSketchStatus();
}

void MainWindow::applySketchConstraint(bool theHorizontal)
{
  occad::Sketch* aSketch = myView->currentSketch();
  if (!aSketch)
  {
    return;
  }

  const occad::Id aLineId = myView->selectedSketchLine();
  if (aLineId == occad::InvalidId)
  {
    statusBar()->showMessage(tr("Сначала выберите линию инструментом «Выбор»"), 5000);
    return;
  }

  for (const auto& aConstraint : aSketch->constraints())
  {
    if (aConstraint.a == aLineId
        && aConstraint.type
               == (theHorizontal ? occad::Sketch::ConstraintType::Horizontal
                                : occad::Sketch::ConstraintType::Vertical))
    {
      statusBar()->showMessage(tr("У линии уже есть это ограничение"), 4000);
      return;
    }
  }

  if (theHorizontal)
  {
    aSketch->addHorizontal(aLineId);
  }
  else
  {
    aSketch->addVertical(aLineId);
  }
  solveSketch();
}

void MainWindow::applySketchConstraintDialog()
{
  occad::Sketch* aSketch = myView->currentSketch();
  if (!aSketch)
  {
    return;
  }

  ConstraintDialog aDialog(*aSketch, this);
  if (aDialog.exec() != QDialog::Accepted)
  {
    return;
  }

  QString anError;
  if (!aDialog.apply(*aSketch, &anError))
  {
    statusBar()->showMessage(anError, 7000);
    return;
  }
  solveSketch();
}

void MainWindow::applySketchDimension()
{
  occad::Sketch* aSketch = myView->currentSketch();
  if (!aSketch)
  {
    return;
  }

  const occad::Id aLineId = myView->selectedSketchLine();
  const occad::Id aCircleId = myView->selectedSketchCircle();
  const occad::Id anArcId = myView->selectedSketchArc();
  bool isOk = false;

  if (aLineId != occad::InvalidId)
  {
    const auto* aLine = aSketch->line(aLineId);
    const auto* aP1 = aLine ? aSketch->point(aLine->p1) : nullptr;
    const auto* aP2 = aLine ? aSketch->point(aLine->p2) : nullptr;
    if (!aP1 || !aP2)
    {
      return;
    }
    const double aCurrent = std::hypot(aP2->x - aP1->x, aP2->y - aP1->y);
    const double aValue = QInputDialog::getDouble(
        this, tr("Размер"), tr("Длина, мм:"), aCurrent, 0.01, 100000.0, 3, &isOk);
    if (isOk)
    {
      aSketch->addDistance(aLine->p1, aLine->p2, aValue);
      solveSketch();
    }
    return;
  }

  if (aCircleId != occad::InvalidId)
  {
    const auto* aCircle = aSketch->circle(aCircleId);
    if (!aCircle)
    {
      return;
    }
    const double aValue = QInputDialog::getDouble(
        this, tr("Размер"), tr("Радиус, мм:"), aCircle->radius, 0.01, 100000.0, 3, &isOk);
    if (isOk)
    {
      aSketch->addRadius(aCircleId, aValue);
      solveSketch();
    }
    return;
  }

  if (anArcId != occad::InvalidId)
  {
    const double aCurrent = aSketch->arcRadius(anArcId);
    const double aValue = QInputDialog::getDouble(
        this, tr("Размер"), tr("Радиус дуги, мм:"), aCurrent, 0.01, 100000.0, 3, &isOk);
    if (isOk)
    {
      aSketch->addRadius(anArcId, aValue);
      solveSketch();
    }
    return;
  }

  statusBar()->showMessage(
      tr("Выберите линию, окружность или дугу инструментом «Выбор»"), 5000);
}

void MainWindow::updateSketchStatus()
{
  if (!myView->isSketchMode())
  {
    return;
  }
  occad::Sketch* aSketch = myView->currentSketch();
  if (!aSketch)
  {
    return;
  }

  const int aDof = aSketch->degreesOfFreedom();
  statusBar()->showMessage(
      tr("Эскиз «%1» • элементов: %2 • ограничений: %3 • степеней свободы: %4")
          .arg(QString::fromStdString(aSketch->name()))
          .arg(static_cast<int>(aSketch->geometryCount()))
          .arg(static_cast<int>(aSketch->constraints().size()))
          .arg(aDof >= 0 ? QString::number(aDof) : QStringLiteral("?")));
}

void MainWindow::editTreeItem(QTreeWidgetItem* theItem, int theColumn)
{
  if (!theItem || theColumn != 0 || !myDocument)
  {
    return;
  }

  const auto aFeatureId =
      static_cast<occad::Id>(theItem->data(0, kFeatureIdRole).toULongLong());
  if (aFeatureId != occad::InvalidId)
  {
    const auto aBodyId =
        static_cast<occad::Id>(theItem->data(0, kBodyIdRole).toULongLong());
    occad::Body* aBody =
        aBodyId != occad::InvalidId ? myDocument->body(aBodyId) : nullptr;
    occad::Feature* aFeature =
        aBody ? aBody->feature(aFeatureId) : nullptr;
    auto* anExtrude = dynamic_cast<occad::ExtrudeFeature*>(aFeature);
    if (anExtrude)
    {
      ExtrudeEditDialog aDialog(*myDocument, *anExtrude, this);
      if (aDialog.exec() != QDialog::Accepted)
      {
        return;
      }
      const ExtrudeEditDialog::Result anOptions = aDialog.result();
      beginUndoStep(tr("Изменение выдавливания"));
      anExtrude->parameters().set("sketchId", static_cast<double>(anOptions.sketchId));
      anExtrude->parameters().set("profile", anOptions.profileKey);
      anExtrude->parameters().set("distance", anOptions.distance);
      anExtrude->parameters().set("midplane", anOptions.midplane);
      anExtrude->parameters().set("operation", anOptions.operation);
      rebuildDocument();
      return;
    }

    if (aFeature && aBody && FeatureEditDialog::supports(*aFeature))
    {
      FeatureEditDialog aDialog(*myDocument, *aBody, *aFeature, this);
      if (aDialog.exec() != QDialog::Accepted)
      {
        return;
      }
      beginUndoStep(tr("Изменение операции"));
      aFeature->parameters() = aDialog.parameters();
      rebuildDocument();
      return;
    }

    statusBar()->showMessage(
        tr("Редактирование этого типа операции пока не поддерживается"), 5000);
    return;
  }

  const auto anId = static_cast<occad::Id>(theItem->data(0, kSketchIdRole).toULongLong());
  if (anId == occad::InvalidId)
  {
    return;
  }
  occad::Sketch* aSketch = myDocument->sketch(anId);
  if (!aSketch)
  {
    return;
  }

  if (myView->isSketchMode())
  {
    finishSketch();
  }
  beginUndoStep(tr("Редактирование эскиза"));
  myView->enterSketchMode(aSketch);
  if (mySketchBar)
  {
    mySketchBar->setVisible(true);
  }
  if (mySketchTools && !mySketchTools->actions().isEmpty())
  {
    mySketchTools->actions().first()->setChecked(true);
  }
  myHintLabel->setText(
      tr("ЛКМ — рисование / перетаскивание, СКМ — панорама, колесо — масштаб"));
  refreshTree();
  updateSketchStatus();
  updateUndoActions();
}

void MainWindow::openDocument()
{
  if (!myDocument)
  {
    return;
  }
  if (myView->isSketchMode())
  {
    finishSketch();
  }

  const QString aStart = myFilePath.isEmpty() ? QDir::homePath()
                                              : QFileInfo(myFilePath).path();
  const QString aFile = QFileDialog::getOpenFileName(
      this, tr("Открыть документ"), aStart,
      tr("OccCAD (*.occcad *.json *.xbf);;OCAF (*.xbf);;Все файлы (*)"));
  if (aFile.isEmpty())
  {
    return;
  }

  loadDocumentFile(aFile);
}

bool MainWindow::loadDocumentFile(const QString& thePath)
{
  QString anError;
  std::unique_ptr<occad::Document> aLoaded = occad::Document::load(thePath, &anError);
  if (!aLoaded)
  {
    QMessageBox::critical(this, tr("Ошибка открытия"),
                          tr("Не удалось открыть документ:\n%1").arg(anError));
    return false;
  }

  myView->clearSketchPresentation();
  if (mySketchBar)
  {
    mySketchBar->setVisible(false);
  }
  if (myHintLabel)
  {
    myHintLabel->setText(
        tr("ЛКМ — вращение, СКМ — панорама, ПКМ / колесо — масштаб"));
  }

  myDocument = std::move(aLoaded);
  myUndo.reset();
  myFilePath = thePath;
  updateWindowTitle();
  rebuildDocument();
  myView->setAxo();
  myView->fitAll();
  statusBar()->showMessage(tr("Открыт документ: %1").arg(thePath), 5000);
  return true;
}

void MainWindow::saveDocument()
{
  if (!myDocument)
  {
    return;
  }
  if (myFilePath.isEmpty())
  {
    saveDocumentAs();
    return;
  }

  QString anError;
  if (!myDocument->save(myFilePath, &anError))
  {
    QMessageBox::critical(this, tr("Ошибка сохранения"),
                          tr("Не удалось сохранить документ:\n%1").arg(anError));
    return;
  }
  statusBar()->showMessage(tr("Сохранено: %1").arg(myFilePath), 5000);
  updateWindowTitle();
}

void MainWindow::saveDocumentAs()
{
  if (!myDocument)
  {
    return;
  }

  QString aStart = myFilePath;
  if (aStart.isEmpty())
  {
    aStart = QDir::homePath() + QStringLiteral("/model.occcad");
  }
  QString aFile = QFileDialog::getSaveFileName(
      this, tr("Сохранить документ"), aStart,
      tr("OccCAD (*.occcad);;JSON (*.json)"));
  if (aFile.isEmpty())
  {
    return;
  }
  if (!aFile.endsWith(QStringLiteral(".occcad"), Qt::CaseInsensitive)
      && !aFile.endsWith(QStringLiteral(".json"), Qt::CaseInsensitive))
  {
    aFile += QStringLiteral(".occcad");
  }

  myFilePath = aFile;
  saveDocument();
}

void MainWindow::updateWindowTitle()
{
  QString aTitle = tr("Куб — Qt 6 + OpenCASCADE");
  if (!myFilePath.isEmpty())
  {
    aTitle = QFileInfo(myFilePath).fileName() + QStringLiteral(" — ") + aTitle;
  }
  setWindowTitle(aTitle);
}

void MainWindow::importFile()
{
  if (!myDocument)
  {
    return;
  }
  if (myView->isSketchMode())
  {
    finishSketch();
  }

  const QString aStart = myFilePath.isEmpty() ? QDir::homePath()
                                              : QFileInfo(myFilePath).path();
  const QString aFile = QFileDialog::getOpenFileName(
      this, tr("Импорт модели"), aStart,
      tr("CAD (*.step *.stp *.iges *.igs *.brep *.stl);;"
         "STEP (*.step *.stp);;IGES (*.iges *.igs);;"
         "BREP (*.brep);;STL (*.stl);;Все файлы (*)"));
  if (aFile.isEmpty())
  {
    return;
  }

  const QString aSuffix = QFileInfo(aFile).suffix().toLower();
  if (aSuffix != QStringLiteral("step") && aSuffix != QStringLiteral("stp")
      && aSuffix != QStringLiteral("iges") && aSuffix != QStringLiteral("igs")
      && aSuffix != QStringLiteral("brep") && aSuffix != QStringLiteral("stl"))
  {
    statusBar()->showMessage(tr("Неподдерживаемый формат: %1").arg(aSuffix), 6000);
    return;
  }

  occad::ImportOptions anImport;
  if (aSuffix != QStringLiteral("brep"))
  {
    ExchangeSettingsDialog aDialog(ExchangeSettingsDialog::Mode::Import, this);
    if (aDialog.exec() != QDialog::Accepted)
    {
      return;
    }
    const ExchangeSettingsDialog::Result anOptions = aDialog.result();
    anImport.overrideUnit = !anOptions.autoUnit;
    anImport.unit = anOptions.unit;
    anImport.mergeRoots = anOptions.mergeRoots;
    anImport.sew = anOptions.sew;
    anImport.sewingTolerance = anOptions.sewingTolerance;
  }

  std::vector<TopoDS_Shape> aShapes;
  std::vector<occad::ImportedShapeInfo> aInfos;
  QString anError;

  if (aSuffix == QStringLiteral("step") || aSuffix == QStringLiteral("stp"))
  {
    aInfos = occad::readStepWithMetadata(aFile, anImport, &anError);
  }
  else if (aSuffix == QStringLiteral("iges") || aSuffix == QStringLiteral("igs"))
  {
    aShapes = occad::readIges(aFile, anImport, &anError);
  }
  else if (aSuffix == QStringLiteral("brep"))
  {
    const TopoDS_Shape aShape = occad::readBrep(aFile, &anError);
    if (!aShape.IsNull())
    {
      aShapes.push_back(aShape);
    }
  }
  else if (aSuffix == QStringLiteral("stl"))
  {
    const TopoDS_Shape aShape = occad::readStl(aFile, anImport, &anError);
    if (!aShape.IsNull())
    {
      aShapes.push_back(aShape);
    }
  }

  const int aCount = static_cast<int>(aShapes.size() + aInfos.size());
  if (aCount == 0)
  {
    QMessageBox::critical(this, tr("Ошибка импорта"),
                          tr("Не удалось прочитать файл:\n%1").arg(anError));
    return;
  }

  beginUndoStep(tr("Импорт"));
  for (const occad::ImportedShapeInfo& anInfo : aInfos)
  {
    if (!anInfo.shape.IsNull())
    {
      addImportedShape(anInfo.shape, aSuffix, aFile, &anInfo);
    }
  }
  for (const TopoDS_Shape& aShape : aShapes)
  {
    if (!aShape.IsNull())
    {
      addImportedShape(aShape, aSuffix, aFile);
    }
  }
  rebuildDocument();
  myView->setAxo();
  myView->fitAll();
  statusBar()->showMessage(
      tr("Импортировано тел: %1 из %2").arg(aCount).arg(aFile), 6000);
}

void MainWindow::addImportedShape(const TopoDS_Shape& theShape,
                                  const QString& theFormat,
                                  const QString& theSource,
                                  const occad::ImportedShapeInfo* theInfo)
{
  if (!myDocument || theShape.IsNull())
  {
    return;
  }

  const int aBodyNumber = static_cast<int>(myDocument->bodies().size()) + 1;
  occad::Body& aBody = myDocument->addBody(
      QStringLiteral("Импорт %1").arg(aBodyNumber).toStdString());
  auto aFeature = occad::FeatureRegistry::instance().create(
      occad::ImportedFeature::kTypeId, myDocument->nextId());
  aFeature->parameters().set("bodyId", static_cast<double>(aBody.id()));
  aFeature->parameters().set("format", theFormat.toStdString());
  aFeature->parameters().set("source", theSource.toStdString());
  aFeature->setName(tr("Импорт %1").arg(theFormat.toUpper()).toStdString());
  aBody.addFeature(std::move(aFeature));
  aBody.setCachedShape(theShape);
  if (theInfo)
  {
    if (theInfo->hasColor)
    {
      aBody.setColor(theInfo->red, theInfo->green, theInfo->blue);
    }
    if (!theInfo->layers.empty())
    {
      aBody.setLayers(theInfo->layers);
    }
  }
}

TopoDS_Shape MainWindow::visibleCompound() const
{
  if (!myDocument)
  {
    return {};
  }
  TopoDS_Compound aCompound;
  BRep_Builder aBuilder;
  aBuilder.MakeCompound(aCompound);
  bool hasShapes = false;
  for (const auto& aBody : myDocument->bodies())
  {
    if (aBody->isVisible() && aBody->isValid() && !aBody->shape().IsNull())
    {
      aBuilder.Add(aCompound, aBody->shape());
      hasShapes = true;
    }
  }
  return hasShapes ? TopoDS_Shape(aCompound) : TopoDS_Shape();
}

void MainWindow::exportShape(const QString& theTitle, const QString& theFilter,
                             const QString& theSuffix, ShapeWriter theWriter)
{
  const TopoDS_Shape aCompound = visibleCompound();
  if (aCompound.IsNull())
  {
    statusBar()->showMessage(tr("Нет видимых тел для экспорта"), 5000);
    return;
  }

  const QString aFile = exportPath(theTitle, theFilter, theSuffix);
  if (aFile.isEmpty())
  {
    return;
  }

  QString anError;
  if (!theWriter(aCompound, aFile, &anError))
  {
    QMessageBox::critical(this, theTitle,
                          tr("Не удалось экспортировать:\n%1").arg(anError));
    return;
  }
  statusBar()->showMessage(tr("Экспортировано: %1").arg(aFile), 5000);
}

QString MainWindow::exportPath(const QString& theTitle, const QString& theFilter,
                              const QString& theSuffix)
{
  QString aStart;
  if (!myFilePath.isEmpty())
  {
    aStart = QFileInfo(myFilePath).path() + QStringLiteral("/")
             + QFileInfo(myFilePath).completeBaseName() + QStringLiteral(".") + theSuffix;
  }
  else
  {
    aStart = QDir::homePath() + QStringLiteral("/model.") + theSuffix;
  }

  QString aFile = QFileDialog::getSaveFileName(this, theTitle, aStart, theFilter);
  if (aFile.isEmpty())
  {
    return {};
  }
  if (!aFile.endsWith(QStringLiteral(".") + theSuffix, Qt::CaseInsensitive))
  {
    aFile += QStringLiteral(".") + theSuffix;
  }
  return aFile;
}

void MainWindow::exportStep()
{
  const TopoDS_Shape aCompound = visibleCompound();
  if (aCompound.IsNull())
  {
    statusBar()->showMessage(tr("Нет видимых тел для экспорта"), 5000);
    return;
  }
  const QString aPath = exportPath(tr("Экспорт STEP"), tr("STEP (*.step *.stp)"),
                                   QStringLiteral("step"));
  if (aPath.isEmpty())
  {
    return;
  }

  ExchangeSettingsDialog aDialog(ExchangeSettingsDialog::Mode::StepExport, this);
  if (aDialog.exec() != QDialog::Accepted)
  {
    return;
  }
  const ExchangeSettingsDialog::Result anOptions = aDialog.result();
  occad::StepExportOptions aWriterOptions;
  aWriterOptions.unit = anOptions.unit;
  aWriterOptions.schema = anOptions.stepSchema;

  QString anError;
  if (!occad::writeStep(aCompound, aPath, aWriterOptions, &anError))
  {
    QMessageBox::critical(this, tr("Экспорт STEP"),
                          tr("Не удалось экспортировать:\n%1").arg(anError));
    return;
  }
  statusBar()->showMessage(tr("Экспортировано: %1").arg(aPath), 5000);
}

void MainWindow::exportIges()
{
  const TopoDS_Shape aCompound = visibleCompound();
  if (aCompound.IsNull())
  {
    statusBar()->showMessage(tr("Нет видимых тел для экспорта"), 5000);
    return;
  }
  const QString aPath = exportPath(tr("Экспорт IGES"), tr("IGES (*.iges *.igs)"),
                                   QStringLiteral("iges"));
  if (aPath.isEmpty())
  {
    return;
  }

  ExchangeSettingsDialog aDialog(ExchangeSettingsDialog::Mode::IgesExport, this);
  if (aDialog.exec() != QDialog::Accepted)
  {
    return;
  }
  const ExchangeSettingsDialog::Result anOptions = aDialog.result();
  occad::IgesExportOptions aWriterOptions;
  aWriterOptions.unit = anOptions.unit;

  QString anError;
  if (!occad::writeIges(aCompound, aPath, aWriterOptions, &anError))
  {
    QMessageBox::critical(this, tr("Экспорт IGES"),
                          tr("Не удалось экспортировать:\n%1").arg(anError));
    return;
  }
  statusBar()->showMessage(tr("Экспортировано: %1").arg(aPath), 5000);
}

void MainWindow::exportStl()
{
  const TopoDS_Shape aCompound = visibleCompound();
  if (aCompound.IsNull())
  {
    statusBar()->showMessage(tr("Нет видимых тел для экспорта"), 5000);
    return;
  }
  const QString aPath = exportPath(tr("Экспорт STL"), tr("STL (*.stl)"),
                                   QStringLiteral("stl"));
  if (aPath.isEmpty())
  {
    return;
  }

  ExchangeSettingsDialog aDialog(ExchangeSettingsDialog::Mode::StlExport, this);
  if (aDialog.exec() != QDialog::Accepted)
  {
    return;
  }
  const ExchangeSettingsDialog::Result anOptions = aDialog.result();
  occad::StlExportOptions aWriterOptions;
  aWriterOptions.unit = anOptions.unit;
  aWriterOptions.ascii = anOptions.stlAscii;
  aWriterOptions.linearDeflection = anOptions.stlLinearDeflection;
  aWriterOptions.angularDeflectionDegrees = anOptions.stlAngularDeflection;

  QString anError;
  if (!occad::writeStl(aCompound, aPath, aWriterOptions, &anError))
  {
    QMessageBox::critical(this, tr("Экспорт STL"),
                          tr("Не удалось экспортировать:\n%1").arg(anError));
    return;
  }
  statusBar()->showMessage(tr("Экспортировано: %1").arg(aPath), 5000);
}

void MainWindow::exportBrep()
{
  exportShape(tr("Экспорт BREP"), tr("BREP (*.brep)"), QStringLiteral("brep"),
              &occad::writeBrep);
}

void MainWindow::exportOcaf()
{
  if (!myDocument)
  {
    return;
  }
  const QString aPath = exportPath(tr("Экспорт OCAF"), tr("OCAF (*.xbf)"),
                                   QStringLiteral("xbf"));
  if (aPath.isEmpty())
  {
    return;
  }
  QString anError;
  if (!myDocument->saveOcaf(aPath, &anError))
  {
    QMessageBox::critical(this, tr("Экспорт OCAF"),
                          tr("Не удалось сохранить OCAF:\n%1").arg(anError));
    return;
  }
  statusBar()->showMessage(tr("OCAF сохранён: %1").arg(aPath), 5000);
}

void MainWindow::rebuildDocument()
{
  if (!myDocument)
  {
    return;
  }
  if (myView->isSketchMode())
  {
    solveSketch();
    myView->exitSketchMode();
    if (mySketchBar)
    {
      mySketchBar->setVisible(false);
    }
    myHintLabel->setText(
        tr("ЛКМ — вращение, СКМ — панорама, ПКМ / колесо — масштаб"));
  }

  occad::RebuildContext aContext;
  const occad::RebuildResult aResult = myDocument->rebuild(aContext);
  if (!aResult)
  {
    const QString aMessage = QString::fromStdString(aResult.error);
    statusBar()->showMessage(tr("Ошибка перестроения: %1").arg(aMessage), 8000);
    refreshTree();
    QMessageBox::critical(this, tr("Ошибка перестроения"), aMessage);
    return;
  }

  std::vector<OcctView::BodyShape> aShapes;
  aShapes.reserve(myDocument->bodies().size());
  for (const auto& aBody : myDocument->bodies())
  {
    if (aBody->isVisible() && aBody->isValid() && !aBody->shape().IsNull())
    {
      OcctView::BodyShape aShape;
      aShape.bodyId = aBody->id();
      aShape.shape = aBody->shape();
      aShape.names = &aBody->topoNames();
      aShape.hasColor = aBody->hasColor();
      aShape.colorRed = aBody->colorRed();
      aShape.colorGreen = aBody->colorGreen();
      aShape.colorBlue = aBody->colorBlue();
      QStringList aLayerNames;
      for (const std::string& aLayer : aBody->layers())
      {
        aLayerNames.append(QString::fromStdString(aLayer));
      }
      aShape.layers = aLayerNames.join(QStringLiteral(", "));
      aShapes.push_back(std::move(aShape));
    }
  }
  myView->displayShapes(aShapes);
  myView->view()->Redraw();
  refreshTree();
  updateProperties();

  updateUndoActions();
  statusBar()->showMessage(
      tr("Документ «%1» • тел: %2 • операций: %3")
          .arg(QString::fromStdString(myDocument->name()))
          .arg(static_cast<int>(myDocument->bodies().size()))
          .arg(static_cast<int>(myDocument->featureCount())));
}

void MainWindow::beginUndoStep(const QString& theLabel)
{
  if (myDocument)
  {
    myUndo.push(*myDocument, theLabel);
    updateUndoActions();
  }
}

void MainWindow::undo()
{
  if (!myDocument)
  {
    return;
  }
  if (myView->isSketchMode())
  {
    statusBar()->showMessage(tr("Сначала завершите эскиз"), 4000);
    return;
  }
  QString aLabel;
  QString anError;
  std::unique_ptr<occad::Document> aDocument =
      myUndo.undo(*myDocument, &aLabel, &anError);
  if (!aDocument)
  {
    statusBar()->showMessage(anError.isEmpty() ? tr("Нечего отменять") : anError, 4000);
    return;
  }
  myDocument = std::move(aDocument);
  rebuildDocument();
  statusBar()->showMessage(tr("Отменено: %1").arg(aLabel), 5000);
}

void MainWindow::redo()
{
  if (!myDocument)
  {
    return;
  }
  if (myView->isSketchMode())
  {
    statusBar()->showMessage(tr("Сначала завершите эскиз"), 4000);
    return;
  }
  QString aLabel;
  QString anError;
  std::unique_ptr<occad::Document> aDocument =
      myUndo.redo(*myDocument, &aLabel, &anError);
  if (!aDocument)
  {
    statusBar()->showMessage(anError.isEmpty() ? tr("Нечего повторять") : anError, 4000);
    return;
  }
  myDocument = std::move(aDocument);
  rebuildDocument();
  statusBar()->showMessage(tr("Повторено: %1").arg(aLabel), 5000);
}

void MainWindow::updateUndoActions()
{
  if (!myUndoAction || !myRedoAction)
  {
    return;
  }
  const bool isEnabled = myDocument && !myView->isSketchMode();
  myUndoAction->setEnabled(isEnabled && myUndo.canUndo());
  myRedoAction->setEnabled(isEnabled && myUndo.canRedo());
  myUndoAction->setText(
      myUndo.canUndo() ? tr("Отменить: %1").arg(myUndo.undoLabel()) : tr("Отменить"));
  myRedoAction->setText(
      myUndo.canRedo() ? tr("Повторить: %1").arg(myUndo.redoLabel()) : tr("Повторить"));
}

void MainWindow::refreshTree()
{
  myTree->clear();
  if (!myDocument)
  {
    return;
  }

  auto* aDocumentItem = new QTreeWidgetItem(
      myTree, {QString::fromStdString(myDocument->name()),
               tr("%1 тел. • %2 оп. • %3 эск.")
                   .arg(static_cast<int>(myDocument->bodies().size()))
                   .arg(static_cast<int>(myDocument->featureCount()))
                   .arg(static_cast<int>(myDocument->sketches().size()))});
  QFont aBold = aDocumentItem->font(0);
  aBold.setBold(true);
  aDocumentItem->setFont(0, aBold);
  aDocumentItem->setExpanded(true);

  const auto addSketchReference = [this](QTreeWidgetItem* theParent,
                                         occad::Id theSketchId)
  {
    const occad::Sketch* aSketch =
        theSketchId != occad::InvalidId ? myDocument->sketch(theSketchId) : nullptr;
    if (!aSketch)
    {
      return;
    }
    QString aReferenceSummary = tr("эскиз • %1 эл., %2 огр.")
                                    .arg(static_cast<int>(aSketch->geometryCount()))
                                    .arg(static_cast<int>(aSketch->constraints().size()));
    if (aSketch->hasFaceBinding())
    {
      aReferenceSummary += tr(" • на грани");
    }
    auto* aReference = new QTreeWidgetItem(
        theParent, {tr("↳ %1").arg(QString::fromStdString(aSketch->name())),
                    aReferenceSummary});
    aReference->setForeground(0, QColor(QStringLiteral("#e8b45a")));
    aReference->setForeground(1, QColor(QStringLiteral("#b08a45")));
    aReference->setData(0, kSketchIdRole,
                        QVariant::fromValue<qulonglong>(theSketchId));
  };

  for (const auto& aBody : myDocument->bodies())
  {
    QString aBodyName = QString::fromStdString(aBody->name());
    const int aFeatureCount = static_cast<int>(aBody->features().size());
    QString aBodySummary = QStringLiteral("%1 %2").arg(aFeatureCount).arg(
        operationWord(aFeatureCount));
    if (!aBody->isVisible())
    {
      aBodyName += tr(" (скрыто)");
    }
    if (!aBody->isValid())
    {
      aBodySummary += tr(" • ошибка");
    }
    auto* aBodyItem = new QTreeWidgetItem(aDocumentItem, {aBodyName, aBodySummary});
    aBodyItem->setData(0, kBodyIdRole, QVariant::fromValue<qulonglong>(aBody->id()));
    QFont aBodyFont = aBodyItem->font(0);
    aBodyFont.setBold(true);
    aBodyItem->setFont(0, aBodyFont);
    aBodyItem->setExpanded(true);
    if (!aBody->isVisible())
    {
      aBodyItem->setForeground(0, QColor(QStringLiteral("#7a8494")));
      aBodyItem->setForeground(1, QColor(QStringLiteral("#7a8494")));
    }
    else if (!aBody->isValid())
    {
      aBodyItem->setForeground(0, QColor(QStringLiteral("#e06c75")));
      aBodyItem->setForeground(1, QColor(QStringLiteral("#e06c75")));
    }

    int aStep = 0;
    for (const auto& aFeature : aBody->features())
    {
      ++aStep;
      QString aFeatureName = QStringLiteral("%1. %2")
                                 .arg(aStep)
                                 .arg(QString::fromStdString(aFeature->name()));
      QString aFeatureSummary = aFeature->summary();
      if (aFeature->isSuppressed())
      {
        aFeatureName += tr(" (подавлена)");
        if (!aFeatureSummary.isEmpty())
        {
          aFeatureSummary += QStringLiteral(" • ");
        }
        aFeatureSummary += tr("не выполняется");
      }
      auto* aFeatureItem =
          new QTreeWidgetItem(aBodyItem, {aFeatureName, aFeatureSummary});
      aFeatureItem->setData(0, kBodyIdRole,
                            QVariant::fromValue<qulonglong>(aBody->id()));
      aFeatureItem->setData(0, kFeatureIdRole,
                            QVariant::fromValue<qulonglong>(aFeature->id()));
      if (aFeature->isSuppressed() || !aBody->isVisible())
      {
        aFeatureItem->setForeground(0, QColor(QStringLiteral("#7a8494")));
        aFeatureItem->setForeground(1, QColor(QStringLiteral("#7a8494")));
      }
      else
      {
        aFeatureItem->setForeground(1, QColor(QStringLiteral("#9aa4b2")));
      }

      const auto aSketchId = static_cast<occad::Id>(
          aFeature->parameters().number("sketchId", 0.0));
      if (aSketchId != occad::InvalidId)
      {
        addSketchReference(aFeatureItem, aSketchId);
      }
    }
  }

  if (!myDocument->sketches().empty())
  {
    auto* aSketchesItem = new QTreeWidgetItem(
        aDocumentItem,
        {tr("Эскизы"), tr("%1").arg(static_cast<int>(myDocument->sketches().size()))});
    aSketchesItem->setExpanded(true);
    for (const auto& aSketch : myDocument->sketches())
    {
      QString aSketchSummary = tr("%1 эл., %2 огр.")
                                  .arg(static_cast<int>(aSketch->geometryCount()))
                                  .arg(static_cast<int>(aSketch->constraints().size()));
      if (aSketch->hasFaceBinding())
      {
        aSketchSummary += tr(" • на грани");
      }
      auto* aSketchItem = new QTreeWidgetItem(
          aSketchesItem, {QString::fromStdString(aSketch->name()), aSketchSummary});
      aSketchItem->setForeground(0, QColor(QStringLiteral("#e8b45a")));
      aSketchItem->setData(0, kSketchIdRole,
                           QVariant::fromValue<qulonglong>(aSketch->id()));
    }
  }
}

void MainWindow::showTreeContextMenu(const QPoint& thePos)
{
  if (!myTree || !myDocument)
  {
    return;
  }
  QTreeWidgetItem* anItem = myTree->itemAt(thePos);
  if (!anItem)
  {
    QMenu aMenu(this);
    aMenu.addAction(actionIcon("rebuild"), tr("Перестроить"), this,
                    &MainWindow::rebuildDocument);
    aMenu.exec(myTree->viewport()->mapToGlobal(thePos));
    return;
  }

  const auto aBodyId =
      static_cast<occad::Id>(anItem->data(0, kBodyIdRole).toULongLong());
  const auto aFeatureId =
      static_cast<occad::Id>(anItem->data(0, kFeatureIdRole).toULongLong());
  const auto aSketchId =
      static_cast<occad::Id>(anItem->data(0, kSketchIdRole).toULongLong());

  occad::Body* aBody = aBodyId != occad::InvalidId ? myDocument->body(aBodyId) : nullptr;
  occad::Feature* aFeature =
      aBody && aFeatureId != occad::InvalidId ? aBody->feature(aFeatureId) : nullptr;
  occad::Sketch* aSketch =
      aSketchId != occad::InvalidId ? myDocument->sketch(aSketchId) : nullptr;

  QMenu aMenu(this);
  QAction* aToggleFeature = nullptr;
  QAction* aEditFeature = nullptr;
  QAction* aEditSketch = nullptr;
  QAction* aRename = nullptr;
  QAction* aToggleBody = nullptr;
  if (aFeature
      && (dynamic_cast<occad::ExtrudeFeature*>(aFeature)
          || FeatureEditDialog::supports(*aFeature)))
  {
    aEditFeature = aMenu.addAction(actionIcon("edit"), tr("Редактировать операцию…"));
  }
  if (aFeature)
  {
    aToggleFeature = aMenu.addAction(
        aFeature->isSuppressed() ? actionIcon("show") : actionIcon("hide"),
        aFeature->isSuppressed() ? tr("Включить операцию") : tr("Подавить операцию"));
  }
  if (aSketch)
  {
    aEditSketch = aMenu.addAction(actionIcon("sketch"), tr("Редактировать эскиз"));
  }
  if (aFeature || aSketch)
  {
    aRename = aMenu.addAction(actionIcon("rename"), tr("Переименовать…"));
  }
  if (aBody)
  {
    if (aToggleFeature || aEditSketch || aRename)
    {
      aMenu.addSeparator();
    }
    aToggleBody = aMenu.addAction(
        aBody->isVisible() ? actionIcon("hide") : actionIcon("show"),
        aBody->isVisible() ? tr("Скрыть тело") : tr("Показать тело"));
  }
  if (aMenu.isEmpty())
  {
    aMenu.addAction(actionIcon("rebuild"), tr("Перестроить"), this,
                    &MainWindow::rebuildDocument);
  }

  QAction* aChosen = aMenu.exec(myTree->viewport()->mapToGlobal(thePos));
  if (!aChosen)
  {
    return;
  }
  if (aChosen == aEditFeature && aFeature)
  {
    editTreeItem(anItem, 0);
  }
  else if (aChosen == aToggleFeature && aFeature)
  {
    beginUndoStep(tr("Подавление операции"));
    aFeature->setSuppressed(!aFeature->isSuppressed());
    rebuildDocument();
  }
  else if (aChosen == aToggleBody && aBody)
  {
    beginUndoStep(tr("Видимость тела"));
    aBody->setVisible(!aBody->isVisible());
    rebuildDocument();
  }
  else if (aChosen == aEditSketch && aSketch)
  {
    editTreeItem(anItem, 0);
  }
  else if (aChosen == aRename)
  {
    const QString aCurrent = aFeature ? QString::fromStdString(aFeature->name())
                             : aSketch ? QString::fromStdString(aSketch->name())
                                       : QString();
    bool isOk = false;
    const QString aName = QInputDialog::getText(
        this, tr("Переименовать"), tr("Новое имя:"), QLineEdit::Normal, aCurrent,
        &isOk);
    if (isOk && !aName.trimmed().isEmpty())
    {
      beginUndoStep(tr("Переименование"));
      if (aFeature)
      {
        aFeature->setName(aName.trimmed().toStdString());
      }
      else if (aSketch)
      {
        aSketch->setName(aName.trimmed().toStdString());
      }
      refreshTree();
    }
  }
}

void MainWindow::fitAll()
{
  if (myView)
  {
    myView->fitAll();
  }
}

bool MainWindow::saveImage(const QString& thePath) const
{
  return myView && myView->saveImage(thePath);
}

void MainWindow::saveImageDialog()
{
  const QString aDir = QDir::homePath() + QStringLiteral("/cube.png");
  const QString aFile = QFileDialog::getSaveFileName(
      this, tr("Сохранить изображение"), aDir,
      tr("PNG (*.png);;JPEG (*.jpg);;BMP (*.bmp)"));

  if (aFile.isEmpty())
  {
    return;
  }

  if (saveImage(aFile))
  {
    statusBar()->showMessage(tr("Сохранено: %1").arg(aFile), 5000);
  }
  else
  {
    QMessageBox::warning(this, tr("Ошибка"),
                         tr("Не удалось сохранить изображение:\n%1").arg(aFile));
  }
}
