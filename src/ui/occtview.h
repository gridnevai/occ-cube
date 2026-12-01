#ifndef OCCTVIEW_H
#define OCCTVIEW_H

#include <QKeyEvent>
#include <QList>
#include <QPoint>
#include <QPair>
#include <QString>
#include <QWidget>

#include <optional>

#include "core/Sketch.h"
#include "core/TopoHistory.h"

#include <AIS_InteractiveContext.hxx>
#include <AIS_Point.hxx>
#include <AIS_Shape.hxx>
#include <AIS_ViewController.hxx>
#include <TopoDS_Edge.hxx>
#include <TopoDS_Face.hxx>
#include <V3d_View.hxx>

//! 3D-вид OpenCASCADE, встроенный в Qt.
//! Рисует напрямую в нативное окно виджета, ввод (вращение, панорама,
//! масштаб, выделение) обрабатывает AIS_ViewController.
class OcctView : public QWidget, protected AIS_ViewController
{
  Q_OBJECT
public:
  //! Что можно выбирать кликом.
  enum class SelectionFilter
  {
    Body,
    Face,
    Edge,
    Vertex,
    Any
  };

  enum class SketchTool
  {
    Select,
    Line,
    Polyline,
    Rectangle,
    Circle,
    Arc,
    Spline
  };

  explicit OcctView(QWidget* theParent = nullptr);
  ~OcctView() override;

  const Handle(AIS_InteractiveContext)& context() const { return myContext; }
  const Handle(V3d_View)& view() const { return myV3dView; }

  struct BodyShape
  {
    occad::Id bodyId = occad::InvalidId;
    TopoDS_Shape shape;
    const occad::TopoNameMap* names = nullptr;
    bool hasColor = false;
    double colorRed = 0.0;
    double colorGreen = 0.0;
    double colorBlue = 0.0;
    QString layers;
  };

  struct SelectedEdge
  {
    occad::Id bodyId = occad::InvalidId;
    TopoDS_Edge edge;
  };

  struct SelectedFace
  {
    occad::Id bodyId = occad::InvalidId;
    TopoDS_Face face;
  };

  //! Показать формы тел документа (заменяет предыдущие).
  void displayShapes(const std::vector<BodyShape>& theShapes);

  //! Выбранные рёбра с привязкой к телам.
  std::vector<SelectedEdge> selectedEdges() const;
  //! Единственная выбранная грань (если выбрано ровно одно лицо).
  std::optional<SelectedFace> selectedFace() const;

  //! Вписать всё содержимое в окно.
  void fitAll();

  //! Стандартные ориентации камеры.
  void setAxo();
  void setFront();
  void setTop();
  void setRight();

  //! Заливка / каркас.
  void setShading(bool theOn);
  //! Оси координат в углу.
  void setTrihedron(bool theOn);
  //! Режим HLR (удаление невидимых линий).
  void setHLR(bool theOn);
  //! Подсветка ближайшей вершины под курсором (привязка).
  void setSnapEnabled(bool theOn);
  //! Ортографическая / перспективная проекция.
  void setPerspective(bool theOn);
  //! Сетка на плоскости XY.
  void setGridVisible(bool theOn);
  //! Базовые плоскости XY / XZ / YZ.
  void setDatumPlanesVisible(bool theOn);
  //! Фильтр выбора (тело, грань, ребро, вершина).
  void setSelectionFilter(SelectionFilter theFilter);

  //! Свойства текущего выбранного элемента для панели «Свойства».
  QList<QPair<QString, QString>> selectionProperties() const;

  //! Выбрать элемент в точке thePos (координаты виджета).
  bool selectAt(const QPoint& thePos);

  //! Сохранить текущий кадр в файл (png/bmp/jpg).
  bool saveImage(const QString& thePath);

  // --- Режим эскиза ------------------------------------------------------
  void enterSketchMode(occad::Sketch* theSketch);
  void exitSketchMode();
  bool isSketchMode() const { return mySketchMode; }
  occad::Sketch* currentSketch() const { return mySketch; }
  void setSketchTool(SketchTool theTool);
  SketchTool sketchTool() const { return myTool; }

  //! Перестроить отображение эскиза из модели.
  void refreshSketch();

  //! Показывать размеры и значки ограничений в режиме эскиза.
  void setSketchAnnotationsVisible(bool theOn);
  bool sketchAnnotationsVisible() const { return mySketchAnnotationsVisible; }

  //! Убрать эскиз и его вспомогательные объекты (перед загрузкой документа).
  void clearSketchPresentation();


  occad::Id selectedSketchLine() const { return mySelectedLine; }
  occad::Id selectedSketchCircle() const { return mySelectedCircle; }
  occad::Id selectedSketchArc() const { return mySelectedArc; }
  occad::Id selectedSketchConstraint() const { return mySelectedConstraint; }
  void selectSketchConstraint(occad::Id theConstraint);
  //! Редактировать значение выбранного размерного ограничения.
  bool editSelectedSketchConstraint();
  //! Удалить выбранное ограничение.
  void deleteSelectedSketchConstraint();


signals:
  void selectionChanged();
  void sketchChanged();
  void sketchSelectionChanged();
  //! Перед изменением ограничения — для точки отката.
  void sketchEditStarted();
  void sketchError(const QString& theMessage);
  void snapChanged(const QString& theMessage);

protected:
  QPaintEngine* paintEngine() const override { return nullptr; }

  void paintEvent(QPaintEvent* theEvent) override;
  void resizeEvent(QResizeEvent* theEvent) override;
  void mousePressEvent(QMouseEvent* theEvent) override;
  void mouseDoubleClickEvent(QMouseEvent* theEvent) override;
  void mouseReleaseEvent(QMouseEvent* theEvent) override;
  void mouseMoveEvent(QMouseEvent* theEvent) override;
  void wheelEvent(QWheelEvent* theEvent) override;
  void keyPressEvent(QKeyEvent* theEvent) override;
  void leaveEvent(QEvent* theEvent) override;

  void OnSelectionChanged(const Handle(AIS_InteractiveContext)& theContext,
                          const Handle(V3d_View)& theView) override;

private:
  void initialize();
  void redraw();
  void applySelectionModes(const Handle(AIS_Shape)& theShape);
  void ensureGrid();
  void ensureDatumPlanes();

  void rebuildSketchShape();
  void rebuildSketchSelection();
  void rebuildSketchAnnotations();
  void clearSketchAnnotations();
  occad::Id findConstraintNear(const QPoint& thePos) const;
  QPointF projectToWidget(const gp_Pnt& thePoint) const;
  double sketchAnnotationScale() const;
  void rebuildSketchGrid(const gp_Ax3& thePlane);
  void clearSketchPreview();
  void updateSketchPreview(const gp_Pnt2d& thePoint);
  void handleSketchPress(const QPoint& thePos);
  void handleSketchMove(const QPoint& thePos);
  void handleSketchRelease(const QPoint& thePos);
  void cancelSketchOperation();
  bool solveSketch(QString* theError = nullptr);
  std::optional<gp_Pnt2d> screenToSketch(const QPoint& thePos) const;
  double sketchPickTolerance(const QPoint& thePos) const;
  occad::Id findPointNear(const gp_Pnt2d& thePoint, double theTolerance) const;
  occad::Id findLineNear(const gp_Pnt2d& thePoint, double theTolerance) const;
  occad::Id findCircleNear(const gp_Pnt2d& thePoint, double theTolerance) const;
  occad::Id findArcNear(const gp_Pnt2d& thePoint, double theTolerance) const;
  void finishSplineOperation();
  void updateSnap(const QPoint& thePos);
  void hideSnap();

  Handle(AIS_InteractiveContext) myContext;
  Handle(V3d_View) myV3dView;
  struct BodyPresentation
  {
    occad::Id bodyId = occad::InvalidId;
    Handle(AIS_Shape) presentation;
    const occad::TopoNameMap* names = nullptr;
    QString layers;
  };
  std::vector<BodyPresentation> myBodyShapes;

  Handle(AIS_Shape) myGridShape;
  Handle(AIS_Shape) myPlaneXY;
  Handle(AIS_Shape) myPlaneXZ;
  Handle(AIS_Shape) myPlaneYZ;

  // Эскиз
  occad::Sketch* mySketch = nullptr;
  bool mySketchMode = false;
  SketchTool myTool = SketchTool::Select;
  Handle(AIS_Shape) mySketchShape;
  Handle(AIS_Shape) mySketchGridShape;
  Handle(AIS_Shape) myPreviewShape;
  Handle(AIS_Shape) mySketchSelectionShape;
  Handle(AIS_Shape) myConstraintHighlight;
  struct ConstraintHit
  {
    occad::Id constraintId = occad::InvalidId;
    gp_Pnt position;
    double pixelRadius = 14.0;
  };
  std::vector<Handle(AIS_InteractiveObject)> mySketchAnnotations;
  std::vector<ConstraintHit> myConstraintHits;
  occad::Id mySelectedConstraint = occad::InvalidId;
  bool mySketchAnnotationsVisible = true;
  bool myFloorGridWasVisible = true;
  bool myHasFirstPoint = false;
  occad::Id myFirstPoint = occad::InvalidId;
  occad::Id mySecondPoint = occad::InvalidId;
  occad::Id myDraggingPoint = occad::InvalidId;
  occad::Id mySelectedLine = occad::InvalidId;
  occad::Id mySelectedCircle = occad::InvalidId;
  occad::Id mySelectedArc = occad::InvalidId;
  std::vector<occad::Id> mySplinePoints;
  gp_Pnt2d myFirstPoint2d;
  gp_Pnt2d mySecondPoint2d;

  Handle(AIS_Point) mySnapPoint;
  bool mySnapEnabled = false;
  bool myHLR = false;

  SelectionFilter myFilter = SelectionFilter::Face;
  bool myTrihedron = true;
  bool myGridVisible = true;
  bool myPlanesVisible = false;
};

#endif // OCCTVIEW_H
