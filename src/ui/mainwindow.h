#ifndef OCCAD_MAINWINDOW_H
#define OCCAD_MAINWINDOW_H

#include <QMainWindow>

#include "core/OcafUndo.h"
#include "core/Types.h"

#include <TopoDS_Shape.hxx>

#include <memory>

namespace occad
{
class Document;
struct ImportedShapeInfo;
}

class OcctView;
class QActionGroup;
class QLabel;
class QToolBar;
class QTreeWidget;
class QTreeWidgetItem;

//! Главное окно: панель инструментов, дерево документа и 3D-вид.
class MainWindow : public QMainWindow
{
  Q_OBJECT
public:
  explicit MainWindow(QWidget* theParent = nullptr);
  ~MainWindow() override;

  OcctView* view() const { return myView; }

  void fitAll();
  bool saveImage(const QString& thePath) const;











private:
  void createDocument();
  void createToolBar();
  void createDocumentDock();
  void createPropertiesDock();
  void createMenus();
  void createSketchToolBar();
  void rebuildDocument();
  void undo();
  void redo();
  void beginUndoStep(const QString& theLabel);
  void updateUndoActions();
  void refreshTree();
  void showTreeContextMenu(const QPoint& thePos);
  void updateProperties();
  void saveImageDialog();

  void startSketch();
  void finishSketch();
  void extrudeSketch();
  void booleanOperation();
  void patternOperation();
  void applyFillet();
  void applyChamfer();
  void toggleBodyVisibility();

  void openDocument();
  void saveDocument();
  void saveDocumentAs();
  void updateWindowTitle();
  bool loadDocumentFile(const QString& thePath);

  void importFile();
  void exportStep();
  void exportIges();
  void exportStl();
  void exportBrep();
  void exportOcaf();
  using ShapeWriter = bool (*)(const TopoDS_Shape&, const QString&, QString*);
  void exportShape(const QString& theTitle, const QString& theFilter,
                   const QString& theSuffix, ShapeWriter theWriter);
  QString exportPath(const QString& theTitle, const QString& theFilter,
                     const QString& theSuffix);
  TopoDS_Shape visibleCompound() const;
  void addImportedShape(const TopoDS_Shape& theShape, const QString& theFormat,
                        const QString& theSource,
                        const occad::ImportedShapeInfo* theInfo = nullptr);

  void solveSketch();
  void applySketchConstraint(bool theHorizontal);
  void applySketchConstraintDialog();
  void applySketchDimension();
  void updateSketchStatus();
  void editTreeItem(QTreeWidgetItem* theItem, int theColumn);
  void addFillet(bool theChamfer);
  int chooseBodyIndex(const QString& theTitle, int theExclude = -1);
  occad::Id selectedBodyId() const;

  std::unique_ptr<occad::Document> myDocument;
  QString myFilePath;
  OcctView* myView = nullptr;
  QTreeWidget* myTree = nullptr;
  QTreeWidget* myProperties = nullptr;
  QLabel* myHintLabel = nullptr;
  QToolBar* mySketchBar = nullptr;
  QActionGroup* mySketchTools = nullptr;
  QAction* myUndoAction = nullptr;
  QAction* myRedoAction = nullptr;
  occad::OcafUndo myUndo;
};

#endif // OCCAD_MAINWINDOW_H
