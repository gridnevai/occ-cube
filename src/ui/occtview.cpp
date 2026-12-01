#include "occtview.h"
#include "occtwindow.h"

#include "core/Log.h"
#include "core/Measure.h"
#include "core/TopoNaming.h"

#include <QImage>
#include <QInputDialog>
#include <QKeyEvent>
#include <QMouseEvent>
#include <QWheelEvent>

#include <algorithm>
#include <cmath>
#include <map>

#include <BRepBuilderAPI_Transform.hxx>
#include <Font_FontAspect.hxx>
#include <StdPrs_BRepFont.hxx>
#include <StdPrs_BRepTextBuilder.hxx>

#include <Aspect_DisplayConnection.hxx>
#include <Aspect_TypeOfMarker.hxx>
#include <Geom_CartesianPoint.hxx>
#include <Aspect_ScrollDelta.hxx>
#include <Aspect_TypeOfLine.hxx>
#include <BRepAdaptor_Curve.hxx>
#include <BRepBuilderAPI_MakeEdge.hxx>
#include <BRep_Builder.hxx>
#include <BRepAdaptor_Surface.hxx>
#include <BRepBuilderAPI_MakeFace.hxx>
#include <BRepGProp.hxx>
#include <BRep_Builder.hxx>
#include <BRepBuilderAPI_MakeEdge.hxx>
#include <BRepBndLib.hxx>
#include <BRep_Tool.hxx>
#include <Bnd_Box.hxx>
#include <GeomAbs_CurveType.hxx>
#include <GeomAbs_SurfaceType.hxx>
#include <GProp_GProps.hxx>
#include <GC_MakeArcOfCircle.hxx>
#include <Graphic3d_Camera.hxx>
#include <Graphic3d_ZLayerId.hxx>
#include <Image_PixMap.hxx>
#include <OpenGl_GraphicDriver.hxx>
#include <Prs3d_Drawer.hxx>
#include <Prs3d_LineAspect.hxx>
#include <Quantity_Color.hxx>
#include <TopExp.hxx>
#include <TopExp_Explorer.hxx>
#include <TopTools_IndexedMapOfShape.hxx>
#include <TopoDS.hxx>
#include <TopoDS_Compound.hxx>
#include <TopoDS_Edge.hxx>
#include <V3d_AmbientLight.hxx>
#include <V3d_DirectionalLight.hxx>
#include <V3d_ImageDumpOptions.hxx>
#include <V3d_Viewer.hxx>
#include <gp_Ax2.hxx>
#include <gp_Ax3.hxx>
#include <gp_Circ.hxx>
#include <gp_Dir.hxx>
#include <gp_Pln.hxx>
#include <gp_Pnt.hxx>

namespace
{
//! Кнопки Qt -> виртуальные кнопки OCCT.
Aspect_VKeyMouse qtButtons2VKeys(Qt::MouseButtons theButtons)
{
  Aspect_VKeyMouse aButtons = Aspect_VKeyMouse_NONE;
  if (theButtons & Qt::LeftButton)
    aButtons |= Aspect_VKeyMouse_LeftButton;
  if (theButtons & Qt::MiddleButton)
    aButtons |= Aspect_VKeyMouse_MiddleButton;
  if (theButtons & Qt::RightButton)
    aButtons |= Aspect_VKeyMouse_RightButton;
  return aButtons;
}

//! Модификаторы Qt -> виртуальные модификаторы OCCT.
Aspect_VKeyFlags qtModifiers2VKeys(Qt::KeyboardModifiers theModifiers)
{
  Aspect_VKeyFlags aFlags = Aspect_VKeyFlags_NONE;
  if (theModifiers & Qt::ShiftModifier)
    aFlags |= Aspect_VKeyFlags_SHIFT;
  if (theModifiers & Qt::ControlModifier)
    aFlags |= Aspect_VKeyFlags_CTRL;
  if (theModifiers & Qt::AltModifier)
    aFlags |= Aspect_VKeyFlags_ALT;
  return aFlags;
}

QString formatNumber(double theValue)
{
  if (std::abs(theValue) < 1.0e-12)
  {
    return QStringLiteral("0");
  }
  QString aText = QString::number(theValue, 'f', 3);
  while (aText.endsWith('0'))
  {
    aText.chop(1);
  }
  if (aText.endsWith('.'))
  {
    aText.chop(1);
  }
  return aText.isEmpty() ? QStringLiteral("0") : aText;
}

QString formatPoint(const gp_Pnt& thePoint)
{
  return QStringLiteral("(%1; %2; %3)")
      .arg(formatNumber(thePoint.X()), formatNumber(thePoint.Y()), formatNumber(thePoint.Z()));
}

QString formatDirection(const gp_Dir& theDirection)
{
  return QStringLiteral("(%1; %2; %3)")
      .arg(formatNumber(theDirection.X()), formatNumber(theDirection.Y()),
           formatNumber(theDirection.Z()));
}

gp_Pnt2d point2d(double theX, double theY)
{
  return gp_Pnt2d(theX, theY);
}

gp_Pnt2d point2d(const occad::Sketch::Point& thePoint)
{
  return gp_Pnt2d(thePoint.x, thePoint.y);
}

gp_Pnt2d add(const gp_Pnt2d& thePoint, const gp_Pnt2d& theDir, double theScale)
{
  return gp_Pnt2d(thePoint.X() + theDir.X() * theScale,
                  thePoint.Y() + theDir.Y() * theScale);
}

double dot(const gp_Pnt2d& theA, const gp_Pnt2d& theB)
{
  return theA.X() * theB.X() + theA.Y() * theB.Y();
}

double length(const gp_Pnt2d& theVector)
{
  return std::hypot(theVector.X(), theVector.Y());
}

gp_Pnt2d normalized(const gp_Pnt2d& theVector)
{
  const double aLength = length(theVector);
  if (aLength < 1.0e-12)
  {
    return gp_Pnt2d(1.0, 0.0);
  }
  return gp_Pnt2d(theVector.X() / aLength, theVector.Y() / aLength);
}

gp_Pnt2d direction2d(const gp_Pnt2d& theFrom, const gp_Pnt2d& theTo)
{
  return normalized(gp_Pnt2d(theTo.X() - theFrom.X(), theTo.Y() - theFrom.Y()));
}

//! Центр и радиус дуги по трём точкам.
bool arcGeometry(const occad::Sketch& theSketch, const occad::Sketch::Arc& theArc,
                 gp_Pnt2d& theCenter, double& theRadius)
{
  const auto* a = theSketch.point(theArc.start);
  const auto* b = theSketch.point(theArc.mid);
  const auto* c = theSketch.point(theArc.end);
  if (!a || !b || !c)
  {
    return false;
  }
  const double d = 2.0 * (a->x * (b->y - c->y) + b->x * (c->y - a->y)
                          + c->x * (a->y - b->y));
  if (std::abs(d) < 1.0e-12)
  {
    return false;
  }
  const double cx = ((a->x * a->x + a->y * a->y) * (b->y - c->y)
                     + (b->x * b->x + b->y * b->y) * (c->y - a->y)
                     + (c->x * c->x + c->y * c->y) * (a->y - b->y))
                    / d;
  const double cy = ((a->x * a->x + a->y * a->y) * (c->x - b->x)
                     + (b->x * b->x + b->y * b->y) * (a->x - c->x)
                     + (c->x * c->x + c->y * c->y) * (b->x - a->x))
                    / d;
  theCenter = gp_Pnt2d(cx, cy);
  theRadius = std::hypot(a->x - cx, a->y - cy);
  return theRadius > 1.0e-9;
}

//! Пересечение двух прямых, заданных точкой и направлением.
bool lineIntersection(const gp_Pnt2d& thePoint1, const gp_Pnt2d& theDir1,
                      const gp_Pnt2d& thePoint2, const gp_Pnt2d& theDir2,
                      gp_Pnt2d& theIntersection)
{
  const double aCross = theDir1.X() * theDir2.Y() - theDir1.Y() * theDir2.X();
  if (std::abs(aCross) < 1.0e-9)
  {
    return false;
  }
  const gp_Pnt2d aDelta(thePoint2.X() - thePoint1.X(), thePoint2.Y() - thePoint1.Y());
  const double t = (aDelta.X() * theDir2.Y() - aDelta.Y() * theDir2.X()) / aCross;
  theIntersection = add(thePoint1, theDir1, t);
  return true;
}

//! Добавить текст как настоящую 3D-геометрию в плоскости эскиза.
bool appendTextShape(TopoDS_Compound& theCompound, BRep_Builder& theBuilder,
                     const QString& theText, const gp_Ax3& thePlane,
                     const gp_Pnt2d& thePosition, double theHeight,
                     bool theCentered, bool& theHasShape)
{
  if (theText.isEmpty() || theHeight <= 1.0e-9)
  {
    return false;
  }

  static StdPrs_BRepFont aFont;
  static bool isFontChecked = false;
  static bool isFontReady = false;
  if (!isFontChecked)
  {
    isFontChecked = true;
    const char* aFontNames[] = {"Arial", "DejaVu Sans", "Liberation Sans", ""};
    for (const char* aName : aFontNames)
    {
      if (aFont.Init(NCollection_String(aName), Font_FontAspect_Regular, 10.0))
      {
        isFontReady = true;
        break;
      }
    }
  }
  if (!isFontReady)
  {
    return false;
  }

  try
  {
    const QByteArray aUtf8 = theText.toUtf8();
    const gp_Pnt aTarget =
        thePlane.Location().Translated(gp_Vec(thePlane.XDirection()) * thePosition.X()
                                       + gp_Vec(thePlane.YDirection()) * thePosition.Y());
    const gp_Ax3 aPen(aTarget, thePlane.Direction(), thePlane.XDirection());
    StdPrs_BRepTextBuilder aTextBuilder;
    TopoDS_Shape aShape = aTextBuilder.Perform(
        aFont, NCollection_String(aUtf8.constData()), aPen,
        theCentered ? Graphic3d_HTA_CENTER : Graphic3d_HTA_LEFT,
        Graphic3d_VTA_CENTER);
    if (aShape.IsNull())
    {
      return false;
    }

    gp_Trsf aScale;
    aScale.SetScale(aTarget, theHeight / 10.0);
    const TopoDS_Shape aScaled =
        BRepBuilderAPI_Transform(aShape, aScale, Standard_True).Shape();
    if (aScaled.IsNull())
    {
      return false;
    }

    // Добавляем только рёбра глифов — они не зависят от ориентации
    // граней и не пропадают при смене вида.
    for (TopExp_Explorer anEdge(aScaled, TopAbs_EDGE); anEdge.More();
         anEdge.Next())
    {
      theBuilder.Add(theCompound, anEdge.Current());
    }
    theHasShape = true;
    return true;
  }
  catch (const Standard_Failure&)
  {
    return false;
  }
}

} // namespace

OcctView::OcctView(QWidget* theParent)
    : QWidget(theParent)
{
  setAttribute(Qt::WA_PaintOnScreen);
  setAttribute(Qt::WA_NoSystemBackground);
  setAttribute(Qt::WA_OpaquePaintEvent);
  setAutoFillBackground(false);
  setBackgroundRole(QPalette::NoRole);
  setMouseTracking(true);
  setFocusPolicy(Qt::StrongFocus);
  setMinimumSize(480, 360);

  // ЛКМ — вращение, СКМ — панорама, ПКМ — масштаб.
  myMouseGestureMap.Clear();
  myMouseGestureMap.Bind(Aspect_VKeyMouse_LeftButton, AIS_MouseGesture_RotateOrbit);
  myMouseGestureMap.Bind(Aspect_VKeyMouse_MiddleButton, AIS_MouseGesture_Pan);
  myMouseGestureMap.Bind(Aspect_VKeyMouse_RightButton, AIS_MouseGesture_Zoom);

  initialize();
}

OcctView::~OcctView()
{
  if (!myV3dView.IsNull())
  {
    myV3dView->Remove();
  }
}

void OcctView::initialize()
{
  Handle(Aspect_DisplayConnection) aDisplay = new Aspect_DisplayConnection();
  Handle(OpenGl_GraphicDriver) aDriver = new OpenGl_GraphicDriver(aDisplay);

  Handle(V3d_Viewer) aViewer = new V3d_Viewer(aDriver);

  // Мягкий заполняющий свет + направленный ключевой: грани куба
  // получают разную освещённость и объём читается.
  Handle(V3d_AmbientLight) anAmbient = new V3d_AmbientLight(
      Quantity_Color(0.30, 0.30, 0.30, Quantity_TOC_RGB));
  Handle(V3d_DirectionalLight) aKey = new V3d_DirectionalLight(
      gp_Dir(-0.8, 0.35, -0.45), Quantity_NOC_WHITE, Standard_False);
  aViewer->AddLight(anAmbient);
  aViewer->SetLightOn(anAmbient);
  aViewer->AddLight(aKey);
  aViewer->SetLightOn(aKey);

  myContext = new AIS_InteractiveContext(aViewer);
  myContext->SetAutomaticHilight(Standard_True);
  myV3dView = aViewer->CreateView();
  myV3dView->SetWindow(new OcctWindow(this));

  // Тёмный градиентный фон.
  myV3dView->SetBgGradientColors(
      Quantity_Color(0.16, 0.19, 0.24, Quantity_TOC_sRGB),
      Quantity_Color(0.05, 0.06, 0.08, Quantity_TOC_sRGB),
      Aspect_GFM_VER, Standard_False);

  Graphic3d_RenderingParams& aParams = myV3dView->ChangeRenderingParams();
  aParams.IsAntialiasingEnabled = true;
  aParams.NbMsaaSamples = 4;
  aParams.ShadingModel = Graphic3d_TOSM_FRAGMENT;

  mySnapPoint = new AIS_Point(new Geom_CartesianPoint(gp_Pnt(0.0, 0.0, 0.0)));
  mySnapPoint->SetColor(Quantity_Color(1.0, 0.85, 0.20, Quantity_TOC_sRGB));
  mySnapPoint->SetMarker(Aspect_TOM_PLUS);
  mySnapPoint->SetZLayer(Graphic3d_ZLayerId_Topmost);

  myV3dView->SetProj(V3d_XposYnegZpos);
  myV3dView->TriedronDisplay(Aspect_TOTP_LEFT_LOWER, Quantity_NOC_WHITE, 0.075, V3d_ZBUFFER);

  myV3dView->MustBeResized();
  ensureGrid();
}

void OcctView::paintEvent(QPaintEvent*)
{
  if (myV3dView.IsNull())
    return;

  myV3dView->InvalidateImmediate();
  FlushViewEvents(myContext, myV3dView, true);
}

void OcctView::resizeEvent(QResizeEvent* theEvent)
{
  QWidget::resizeEvent(theEvent);
  if (!myV3dView.IsNull())
  {
    myV3dView->MustBeResized();
    // Держим модель в кадре при изменении размера окна.
    fitAll();
  }
}

void OcctView::mousePressEvent(QMouseEvent* theEvent)
{
  hideSnap();
  if (mySketchMode)
  {
    if (theEvent->button() == Qt::LeftButton)
    {
      handleSketchPress(theEvent->position().toPoint());
      return;
    }
    if (theEvent->button() == Qt::RightButton)
    {
      if (myTool == SketchTool::Spline && mySplinePoints.size() >= 3)
      {
        finishSplineOperation();
        return;
      }
      if (myHasFirstPoint || myDraggingPoint != occad::InvalidId)
      {
        cancelSketchOperation();
        return;
      }
    }
  }

  const qreal aDpr = devicePixelRatioF();
  const Graphic3d_Vec2i aPos(qRound(theEvent->position().x() * aDpr),
                             qRound(theEvent->position().y() * aDpr));
  if (!myV3dView.IsNull()
      && UpdateMouseButtons(aPos, qtButtons2VKeys(theEvent->buttons()),
                            qtModifiers2VKeys(theEvent->modifiers()), false))
  {
    update();
  }
}

void OcctView::mouseDoubleClickEvent(QMouseEvent* theEvent)
{
  if (mySketchMode && theEvent->button() == Qt::LeftButton)
  {
    const occad::Id aConstraintId =
        findConstraintNear(theEvent->position().toPoint());
    if (aConstraintId != occad::InvalidId)
    {
      mySelectedConstraint = aConstraintId;
      myDraggingPoint = occad::InvalidId;
      mySelectedLine = occad::InvalidId;
      mySelectedCircle = occad::InvalidId;
      mySelectedArc = occad::InvalidId;
      rebuildSketchSelection();
      myContext->UpdateCurrentViewer();
      editSelectedSketchConstraint();
      return;
    }
  }
  QWidget::mouseDoubleClickEvent(theEvent);
}

void OcctView::mouseReleaseEvent(QMouseEvent* theEvent)
{
  if (mySketchMode && theEvent->button() == Qt::LeftButton)
  {
    handleSketchRelease(theEvent->position().toPoint());
    return;
  }

  const qreal aDpr = devicePixelRatioF();
  const Graphic3d_Vec2i aPos(qRound(theEvent->position().x() * aDpr),
                             qRound(theEvent->position().y() * aDpr));
  if (!myV3dView.IsNull()
      && UpdateMouseButtons(aPos, qtButtons2VKeys(theEvent->buttons()),
                            qtModifiers2VKeys(theEvent->modifiers()), false))
  {
    update();
  }
}

void OcctView::mouseMoveEvent(QMouseEvent* theEvent)
{
  if (mySketchMode
      && (theEvent->buttons() & (Qt::MiddleButton | Qt::RightButton)) == 0)
  {
    handleSketchMove(theEvent->position().toPoint());
    return;
  }

  if (mySnapEnabled && theEvent->buttons() == Qt::NoButton)
  {
    updateSnap(theEvent->position().toPoint());
  }
  else
  {
    hideSnap();
  }

  const qreal aDpr = devicePixelRatioF();
  const Graphic3d_Vec2i aPos(qRound(theEvent->position().x() * aDpr),
                             qRound(theEvent->position().y() * aDpr));
  if (!myV3dView.IsNull()
      && UpdateMousePosition(aPos, qtButtons2VKeys(theEvent->buttons()),
                             qtModifiers2VKeys(theEvent->modifiers()), false))
  {
    update();
  }
}

void OcctView::finishSplineOperation()
{
  if (!mySketch || mySplinePoints.size() < 3)
  {
    cancelSketchOperation();
    return;
  }
  const occad::Id aSplineId = mySketch->addSpline(mySplinePoints);
  mySplinePoints.clear();
  myHasFirstPoint = false;
  myFirstPoint = occad::InvalidId;
  clearSketchPreview();
  if (aSplineId != occad::InvalidId)
  {
    solveSketch();
  }
}

void OcctView::leaveEvent(QEvent* theEvent)
{
  hideSnap();
  QWidget::leaveEvent(theEvent);
}

void OcctView::keyPressEvent(QKeyEvent* theEvent)
{
  if (mySketchMode)
  {
    if ((theEvent->key() == Qt::Key_Delete
         || theEvent->key() == Qt::Key_Backspace)
        && mySelectedConstraint != occad::InvalidId)
    {
      deleteSelectedSketchConstraint();
      return;
    }
    if ((theEvent->key() == Qt::Key_Return
         || theEvent->key() == Qt::Key_Enter)
        && mySelectedConstraint != occad::InvalidId && !myHasFirstPoint
        && mySplinePoints.empty())
    {
      editSelectedSketchConstraint();
      return;
    }
    if (theEvent->key() == Qt::Key_Escape)
    {
      if (mySelectedConstraint != occad::InvalidId)
      {
        mySelectedConstraint = occad::InvalidId;
        rebuildSketchSelection();
        myContext->UpdateCurrentViewer();
        emit sketchSelectionChanged();
        return;
      }
      if (myTool == SketchTool::Spline)
      {
        finishSplineOperation();
      }
      else
      {
        cancelSketchOperation();
      }
      return;
    }
    if (theEvent->key() == Qt::Key_Return
        || theEvent->key() == Qt::Key_Enter)
    {
      if (myTool == SketchTool::Spline)
      {
        finishSplineOperation();
      }
      else
      {
        cancelSketchOperation();
      }
      return;
    }
  }
  QWidget::keyPressEvent(theEvent);
}

void OcctView::wheelEvent(QWheelEvent* theEvent)
{
  const qreal aDpr = devicePixelRatioF();
  const Graphic3d_Vec2i aPos(qRound(theEvent->position().x() * aDpr),
                             qRound(theEvent->position().y() * aDpr));
  if (!myV3dView.IsNull()
      && UpdateZoom(Aspect_ScrollDelta(aPos, theEvent->angleDelta().y() / 8)))
  {
    update();
  }
}

void OcctView::displayShapes(const std::vector<BodyShape>& theShapes)
{
  if (myContext.IsNull())
  {
    return;
  }

  for (const auto& aBodyShape : myBodyShapes)
  {
    if (!aBodyShape.presentation.IsNull())
    {
      myContext->Remove(aBodyShape.presentation, Standard_False);
    }
  }
  myBodyShapes.clear();

  static const Quantity_Color aPalette[] = {
      Quantity_Color(0.34, 0.58, 0.86, Quantity_TOC_sRGB),
      Quantity_Color(0.35, 0.72, 0.48, Quantity_TOC_sRGB),
      Quantity_Color(0.85, 0.55, 0.25, Quantity_TOC_sRGB),
      Quantity_Color(0.62, 0.45, 0.82, Quantity_TOC_sRGB)};
  constexpr int aPaletteSize = static_cast<int>(sizeof(aPalette) / sizeof(aPalette[0]));

  int anIndex = 0;
  for (const auto& aBodyShape : theShapes)
  {
    if (aBodyShape.shape.IsNull())
    {
      continue;
    }

    Handle(AIS_Shape) anAisShape = new AIS_Shape(aBodyShape.shape);
    if (aBodyShape.hasColor)
    {
      anAisShape->SetColor(Quantity_Color(aBodyShape.colorRed, aBodyShape.colorGreen,
                                          aBodyShape.colorBlue, Quantity_TOC_sRGB));
    }
    else
    {
      anAisShape->SetColor(aPalette[anIndex % aPaletteSize]);
    }
    anAisShape->SetDisplayMode(AIS_Shaded);

    // Тёмный контур на гранях, чтобы рёбра читались на заливке.
    anAisShape->Attributes()->SetFaceBoundaryDraw(true);
    anAisShape->Attributes()->SetFaceBoundaryAspect(new Prs3d_LineAspect(
        Quantity_Color(0.05, 0.08, 0.13, Quantity_TOC_sRGB), Aspect_TOL_SOLID, 2.0));
    anAisShape->Attributes()->SetSeenLineAspect(new Prs3d_LineAspect(
        Quantity_Color(0.88, 0.92, 1.0, Quantity_TOC_sRGB), Aspect_TOL_SOLID, 1.5));
    anAisShape->Attributes()->SetHiddenLineAspect(new Prs3d_LineAspect(
        Quantity_Color(0.45, 0.50, 0.58, Quantity_TOC_RGB), Aspect_TOL_DASH, 1.0));

    myContext->Display(anAisShape, AIS_Shaded, 0, Standard_False);
    applySelectionModes(anAisShape);
    myBodyShapes.push_back(
        {aBodyShape.bodyId, anAisShape, aBodyShape.names, aBodyShape.layers});
    ++anIndex;
  }
  myContext->UpdateCurrentViewer();
  emit selectionChanged();
}

std::vector<OcctView::SelectedEdge> OcctView::selectedEdges() const
{
  std::vector<SelectedEdge> anEdges;
  if (myContext.IsNull())
  {
    return anEdges;
  }

  for (myContext->InitSelected(); myContext->MoreSelected(); myContext->NextSelected())
  {
    const TopoDS_Shape aShape = myContext->SelectedShape();
    if (aShape.IsNull() || aShape.ShapeType() != TopAbs_EDGE)
    {
      continue;
    }

    const Handle(AIS_InteractiveObject) anOwner = myContext->SelectedInteractive();
    occad::Id aBodyId = occad::InvalidId;
    for (const auto& aBodyShape : myBodyShapes)
    {
      if (aBodyShape.presentation == anOwner)
      {
        aBodyId = aBodyShape.bodyId;
        break;
      }
    }
    anEdges.push_back({aBodyId, TopoDS::Edge(aShape)});
  }
  return anEdges;
}

std::optional<OcctView::SelectedFace> OcctView::selectedFace() const
{
  if (myContext.IsNull())
  {
    return std::nullopt;
  }

  std::optional<SelectedFace> aResult;
  for (myContext->InitSelected(); myContext->MoreSelected(); myContext->NextSelected())
  {
    const TopoDS_Shape aShape = myContext->SelectedShape();
    if (aShape.IsNull() || aShape.ShapeType() != TopAbs_FACE)
    {
      continue;
    }
    if (aResult)
    {
      return std::nullopt;
    }

    SelectedFace aFace;
    aFace.face = TopoDS::Face(aShape);
    const Handle(AIS_InteractiveObject) anOwner = myContext->SelectedInteractive();
    for (const auto& aBodyShape : myBodyShapes)
    {
      if (aBodyShape.presentation == anOwner)
      {
        aFace.bodyId = aBodyShape.bodyId;
        break;
      }
    }
    aResult = aFace;
  }
  return aResult;
}

void OcctView::OnSelectionChanged(const Handle(AIS_InteractiveContext)&,
                                  const Handle(V3d_View)&)
{
  emit selectionChanged();
}

void OcctView::applySelectionModes(const Handle(AIS_Shape)& theShape)
{
  if (myContext.IsNull() || theShape.IsNull())
  {
    return;
  }

  switch (myFilter)
  {
  case SelectionFilter::Body:
    myContext->Activate(theShape, AIS_Shape::SelectionMode(TopAbs_SOLID));
    break;
  case SelectionFilter::Face:
    myContext->Activate(theShape, AIS_Shape::SelectionMode(TopAbs_FACE));
    break;
  case SelectionFilter::Edge:
    myContext->Activate(theShape, AIS_Shape::SelectionMode(TopAbs_EDGE));
    break;
  case SelectionFilter::Vertex:
    myContext->Activate(theShape, AIS_Shape::SelectionMode(TopAbs_VERTEX));
    break;
  case SelectionFilter::Any:
    myContext->Activate(theShape, AIS_Shape::SelectionMode(TopAbs_VERTEX));
    myContext->Activate(theShape, AIS_Shape::SelectionMode(TopAbs_EDGE));
    myContext->Activate(theShape, AIS_Shape::SelectionMode(TopAbs_FACE));
    break;
  }
}

void OcctView::setSelectionFilter(SelectionFilter theFilter)
{
  myFilter = theFilter;
  if (myContext.IsNull())
  {
    return;
  }

  myContext->Deactivate();
  myContext->ClearSelected(Standard_False);
  for (const auto& aBodyShape : myBodyShapes)
  {
    applySelectionModes(aBodyShape.presentation);
  }
  update();
}

void OcctView::redraw()
{
  if (myV3dView.IsNull())
    return;
  myV3dView->Redraw();
}

void OcctView::fitAll()
{
  if (myV3dView.IsNull())
    return;

  // В режиме эскиза вписываем сам эскиз, а не скрытые тела.
  if (mySketchMode && mySketch)
  {
    Bnd_Box aSketchBox;
    if (!mySketchShape.IsNull())
    {
      BRepBndLib::Add(mySketchShape->Shape(), aSketchBox);
    }
    if (!aSketchBox.IsVoid())
    {
      myV3dView->FitAll(aSketchBox, 0.18, false);
      myV3dView->ZFitAll();
      redraw();
      return;
    }
  }

  // Вписываем только деталь: сетка и базовые плоскости не должны
  // увеличивать кадр.
  Bnd_Box aBox;
  for (const auto& aBodyShape : myBodyShapes)
  {
    if (!aBodyShape.presentation.IsNull())
    {
      BRepBndLib::Add(aBodyShape.presentation->Shape(), aBox);
    }
  }
  if (!aBox.IsVoid())
  {
    myV3dView->FitAll(aBox, 0.12, false);
    myV3dView->ZFitAll();
    redraw();
    return;
  }

  myV3dView->FitAll(0.12, false);
  myV3dView->ZFitAll();
  redraw();
}

void OcctView::setAxo()
{
  if (myV3dView.IsNull())
    return;
  myV3dView->SetProj(V3d_XposYnegZpos);
  redraw();
}

void OcctView::setFront()
{
  if (myV3dView.IsNull())
    return;
  myV3dView->SetProj(V3d_Yneg);
  redraw();
}

void OcctView::setTop()
{
  if (myV3dView.IsNull())
    return;
  myV3dView->SetProj(V3d_Zpos);
  redraw();
}

void OcctView::setRight()
{
  if (myV3dView.IsNull())
    return;
  myV3dView->SetProj(V3d_Xpos);
  redraw();
}

void OcctView::setPerspective(bool theOn)
{
  if (myV3dView.IsNull())
    return;
  myV3dView->Camera()->SetProjectionType(
      theOn ? Graphic3d_Camera::Projection_Perspective
            : Graphic3d_Camera::Projection_Orthographic);
  // Перспективная камера иначе показывает модель слишком крупно.
  fitAll();
}

void OcctView::ensureGrid()
{
  if (!myGridShape.IsNull() || myContext.IsNull())
  {
    return;
  }

  constexpr double aHalf = 200.0;
  constexpr double aStep = 10.0;

  TopoDS_Compound aCompound;
  BRep_Builder aBuilder;
  aBuilder.MakeCompound(aCompound);

  for (double aCoord = -aHalf; aCoord <= aHalf + 0.1; aCoord += aStep)
  {
    aBuilder.Add(aCompound, BRepBuilderAPI_MakeEdge(
                                gp_Pnt(aCoord, -aHalf, -50.0), gp_Pnt(aCoord, aHalf, -50.0))
                                .Edge());
    aBuilder.Add(aCompound, BRepBuilderAPI_MakeEdge(
                                gp_Pnt(-aHalf, aCoord, -50.0), gp_Pnt(aHalf, aCoord, -50.0))
                                .Edge());
  }

  myGridShape = new AIS_Shape(aCompound);
  myGridShape->SetColor(Quantity_Color(0.32, 0.37, 0.44, Quantity_TOC_RGB));
  myGridShape->SetDisplayMode(AIS_WireFrame);
  myGridShape->Attributes()->SetLineAspect(
      new Prs3d_LineAspect(Quantity_Color(0.32, 0.37, 0.44, Quantity_TOC_RGB),
                           Aspect_TOL_SOLID, 1.0));

  // -1: сетка не участвует в выборе.
  myContext->Display(myGridShape, AIS_WireFrame, -1, false);
  if (!myGridVisible)
  {
    myContext->Erase(myGridShape, Standard_False);
  }
}

void OcctView::setGridVisible(bool theOn)
{
  myGridVisible = theOn;
  if (myContext.IsNull())
  {
    return;
  }

  ensureGrid();
  if (theOn)
  {
    myContext->Display(myGridShape, Standard_False);
  }
  else
  {
    myContext->Erase(myGridShape, Standard_False);
  }
  myContext->UpdateCurrentViewer();
}

void OcctView::ensureDatumPlanes()
{
  if (!myPlaneXY.IsNull() || myContext.IsNull())
  {
    return;
  }

  const auto makePlane = [](const gp_Pln& thePlane, const Quantity_Color& theColor)
  {
    BRepBuilderAPI_MakeFace aFace(thePlane, -60.0, 60.0, -60.0, 60.0);
    Handle(AIS_Shape) aShape = new AIS_Shape(aFace.Face());
    aShape->SetColor(theColor);
    aShape->SetTransparency(0.88);
    aShape->SetDisplayMode(AIS_Shaded);
    aShape->Attributes()->SetFaceBoundaryDraw(true);
    aShape->Attributes()->SetFaceBoundaryAspect(
        new Prs3d_LineAspect(theColor, Aspect_TOL_SOLID, 1.5));
    return aShape;
  };

  myPlaneXY = makePlane(gp_Pln(gp_Pnt(0.0, 0.0, 0.0), gp_Dir(0.0, 0.0, 1.0)),
                        Quantity_Color(0.25, 0.50, 0.95, Quantity_TOC_sRGB));
  myPlaneXZ = makePlane(gp_Pln(gp_Pnt(0.0, 0.0, 0.0), gp_Dir(0.0, 1.0, 0.0)),
                        Quantity_Color(0.30, 0.80, 0.45, Quantity_TOC_sRGB));
  myPlaneYZ = makePlane(gp_Pln(gp_Pnt(0.0, 0.0, 0.0), gp_Dir(1.0, 0.0, 0.0)),
                        Quantity_Color(0.90, 0.35, 0.30, Quantity_TOC_sRGB));

  for (const auto& aPlane : {myPlaneXY, myPlaneXZ, myPlaneYZ})
  {
    // -1: плоскость показывается, но не участвует в выборе.
    myContext->Display(aPlane, AIS_Shaded, -1, false);
  }
}

void OcctView::setDatumPlanesVisible(bool theOn)
{
  myPlanesVisible = theOn;
  if (myContext.IsNull())
    return;

  ensureDatumPlanes();
  for (const auto& aPlane : {myPlaneXY, myPlaneXZ, myPlaneYZ})
  {
    if (theOn)
    {
      myContext->Display(aPlane, Standard_False);
    }
    else
    {
      myContext->Erase(aPlane, Standard_False);
    }
  }
  myContext->UpdateCurrentViewer();
}

void OcctView::enterSketchMode(occad::Sketch* theSketch)
{
  if (!theSketch || myContext.IsNull())
  {
    return;
  }

  mySketch = theSketch;
  mySketchMode = true;
  myTool = SketchTool::Select;
  myHasFirstPoint = false;
  myFirstPoint = occad::InvalidId;
  mySecondPoint = occad::InvalidId;
  myDraggingPoint = occad::InvalidId;
  mySelectedLine = occad::InvalidId;
  mySelectedCircle = occad::InvalidId;
  mySelectedArc = occad::InvalidId;
  mySplinePoints.clear();

  myContext->Deactivate();
  for (const auto& aBodyShape : myBodyShapes)
  {
    myContext->Erase(aBodyShape.presentation, Standard_False);
  }
  if (myPlanesVisible)
  {
    for (const auto& aPlane : {myPlaneXY, myPlaneXZ, myPlaneYZ})
    {
      myContext->Erase(aPlane, Standard_False);
    }
  }
  myFloorGridWasVisible = myGridVisible;
  if (!myGridShape.IsNull())
  {
    myContext->Erase(myGridShape, Standard_False);
  }

  rebuildSketchGrid(mySketch->plane());
  rebuildSketchShape();

  const gp_Dir aNormal = mySketch->plane().Direction();
  myV3dView->Camera()->SetProjectionType(Graphic3d_Camera::Projection_Orthographic);
  myV3dView->SetProj(aNormal.X(), aNormal.Y(), aNormal.Z());
  fitAll();
  myV3dView->Redraw();
  emit sketchSelectionChanged();
}

void OcctView::exitSketchMode()
{
  if (!mySketchMode)
  {
    return;
  }

  cancelSketchOperation();
  clearSketchAnnotations();
  mySketchMode = false;
  mySketch = nullptr;
  mySelectedLine = occad::InvalidId;
  mySelectedCircle = occad::InvalidId;
  mySelectedArc = occad::InvalidId;
  mySplinePoints.clear();
  if (!mySketchSelectionShape.IsNull())
  {
    myContext->Remove(mySketchSelectionShape, Standard_False);
    mySketchSelectionShape.Nullify();
  }

  if (!mySketchGridShape.IsNull())
  {
    myContext->Remove(mySketchGridShape, Standard_False);
    mySketchGridShape.Nullify();
  }
  if (myFloorGridWasVisible && !myGridShape.IsNull())
  {
    myContext->Display(myGridShape, Standard_False);
  }

  myContext->Deactivate();
  for (const auto& aBodyShape : myBodyShapes)
  {
    myContext->Display(aBodyShape.presentation, Standard_False);
    applySelectionModes(aBodyShape.presentation);
  }
  if (myPlanesVisible)
  {
    for (const auto& aPlane : {myPlaneXY, myPlaneXZ, myPlaneYZ})
    {
      myContext->Display(aPlane, Standard_False);
    }
  }
  myContext->UpdateCurrentViewer();
  emit sketchSelectionChanged();
}

void OcctView::setSketchTool(SketchTool theTool)
{
  cancelSketchOperation();
  mySelectedLine = occad::InvalidId;
  mySelectedCircle = occad::InvalidId;
  mySelectedArc = occad::InvalidId;
  rebuildSketchSelection();
  myTool = theTool;
}

void OcctView::refreshSketch()
{
  rebuildSketchShape();
  myContext->UpdateCurrentViewer();
}

void OcctView::clearSketchPresentation()
{
  if (mySketchMode)
  {
    exitSketchMode();
  }
  cancelSketchOperation();

  if (!mySketchSelectionShape.IsNull())
  {
    myContext->Remove(mySketchSelectionShape, Standard_False);
    mySketchSelectionShape.Nullify();
  }
  if (!mySketchShape.IsNull())
  {
    myContext->Remove(mySketchShape, Standard_False);
    mySketchShape.Nullify();
  }
  mySketch = nullptr;
  if (!myContext.IsNull())
  {
    myContext->UpdateCurrentViewer();
  }
}

void OcctView::rebuildSketchShape()
{
  if (!mySketchShape.IsNull())
  {
    myContext->Remove(mySketchShape, Standard_False);
    mySketchShape.Nullify();
  }
  if (!mySketch)
  {
    return;
  }
  if (mySketch->geometryCount() == 0 && mySketch->points().empty())
  {
    return;
  }

  // Геометрия эскиза плюс маркеры точек (чтобы было видно, что можно тянуть).
  TopoDS_Compound aCompound;
  BRep_Builder aBuilder;
  aBuilder.MakeCompound(aCompound);
  const TopoDS_Shape aGeometry = mySketch->toShape();
  if (!aGeometry.IsNull())
  {
    aBuilder.Add(aCompound, aGeometry);
  }

  const gp_Dir aNormal = mySketch->plane().Direction();
  const gp_Dir anXDirection = mySketch->plane().XDirection();
  for (const auto& aPoint : mySketch->points())
  {
    try
    {
      const gp_Pnt aCenter = mySketch->to3d(gp_Pnt2d(aPoint.x, aPoint.y));
      const gp_Ax2 anAxes(aCenter, aNormal, anXDirection);
      TopoDS_Edge aMarker = BRepBuilderAPI_MakeEdge(gp_Circ(anAxes, 1.0)).Edge();
      aBuilder.Add(aCompound, aMarker);
    }
    catch (const Standard_Failure&)
    {
      continue;
    }
  }

  mySketchShape = new AIS_Shape(aCompound);
  mySketchShape->SetColor(Quantity_Color(0.98, 0.67, 0.18, Quantity_TOC_sRGB));
  mySketchShape->SetDisplayMode(AIS_WireFrame);
  mySketchShape->SetZLayer(Graphic3d_ZLayerId_Topmost);
  mySketchShape->Attributes()->SetLineAspect(
      new Prs3d_LineAspect(Quantity_Color(0.98, 0.67, 0.18, Quantity_TOC_sRGB),
                           Aspect_TOL_SOLID, 2.5));

  // -1: эскиз не участвует в стандартном выборе OCCT, попадание считаем сами.
  myContext->Display(mySketchShape, AIS_WireFrame, -1, Standard_False);
  rebuildSketchAnnotations();
  rebuildSketchSelection();
}

void OcctView::rebuildSketchSelection()
{
  if (!myConstraintHighlight.IsNull())
  {
    myContext->Remove(myConstraintHighlight, Standard_False);
    myConstraintHighlight.Nullify();
  }
  if (!mySketchSelectionShape.IsNull())
  {
    myContext->Remove(mySketchSelectionShape, Standard_False);
    mySketchSelectionShape.Nullify();
  }
  if (!mySketch)
  {
    return;
  }

  TopoDS_Compound aCompound;
  BRep_Builder aBuilder;
  aBuilder.MakeCompound(aCompound);
  bool hasShape = false;

  try
  {
    if (mySelectedLine != occad::InvalidId)
    {
      const auto* aLine = mySketch->line(mySelectedLine);
      const auto* aP1 = aLine ? mySketch->point(aLine->p1) : nullptr;
      const auto* aP2 = aLine ? mySketch->point(aLine->p2) : nullptr;
      if (aP1 && aP2)
      {
        TopoDS_Edge anEdge =
            BRepBuilderAPI_MakeEdge(mySketch->to3d(gp_Pnt2d(aP1->x, aP1->y)),
                                    mySketch->to3d(gp_Pnt2d(aP2->x, aP2->y)))
                .Edge();
        aBuilder.Add(aCompound, anEdge);
        hasShape = true;
      }
    }
    else if (mySelectedCircle != occad::InvalidId)
    {
      const auto* aCircle = mySketch->circle(mySelectedCircle);
      const auto* aCenter = aCircle ? mySketch->point(aCircle->center) : nullptr;
      if (aCircle && aCenter)
      {
        const gp_Ax2 anAxes(mySketch->to3d(gp_Pnt2d(aCenter->x, aCenter->y)),
                            mySketch->plane().Direction(),
                            mySketch->plane().XDirection());
        TopoDS_Edge anEdge =
            BRepBuilderAPI_MakeEdge(gp_Circ(anAxes, aCircle->radius)).Edge();
        aBuilder.Add(aCompound, anEdge);
        hasShape = true;
      }
    }
    else if (mySelectedArc != occad::InvalidId)
    {
      const auto* anArc = mySketch->arc(mySelectedArc);
      const auto* a = anArc ? mySketch->point(anArc->start) : nullptr;
      const auto* b = anArc ? mySketch->point(anArc->mid) : nullptr;
      const auto* c = anArc ? mySketch->point(anArc->end) : nullptr;
      if (a && b && c)
      {
        GC_MakeArcOfCircle aMaker(mySketch->to3d(gp_Pnt2d(a->x, a->y)),
                                  mySketch->to3d(gp_Pnt2d(b->x, b->y)),
                                  mySketch->to3d(gp_Pnt2d(c->x, c->y)));
        if (aMaker.IsDone())
        {
          TopoDS_Edge anEdge = BRepBuilderAPI_MakeEdge(aMaker.Value()).Edge();
          aBuilder.Add(aCompound, anEdge);
          hasShape = true;
        }
      }
    }
  }
  catch (const Standard_Failure&)
  {
    hasShape = false;
  }

  if (hasShape)
  {
    mySketchSelectionShape = new AIS_Shape(aCompound);
    mySketchSelectionShape->SetColor(
        Quantity_Color(0.20, 0.90, 1.0, Quantity_TOC_sRGB));
    mySketchSelectionShape->SetDisplayMode(AIS_WireFrame);
    mySketchSelectionShape->SetZLayer(Graphic3d_ZLayerId_Topmost);
    mySketchSelectionShape->Attributes()->SetLineAspect(
        new Prs3d_LineAspect(Quantity_Color(0.20, 0.90, 1.0, Quantity_TOC_sRGB),
                             Aspect_TOL_SOLID, 4.0));
    myContext->Display(mySketchSelectionShape, AIS_WireFrame, -1,
                       Standard_False);
  }

  if (mySelectedConstraint == occad::InvalidId)
  {
    return;
  }

  const ConstraintHit* aHit = nullptr;
  for (const ConstraintHit& aCandidate : myConstraintHits)
  {
    if (aCandidate.constraintId == mySelectedConstraint)
    {
      aHit = &aCandidate;
      break;
    }
  }
  if (!aHit)
  {
    return;
  }

  const gp_Pnt2d aCenter = mySketch->to2d(aHit->position);
  const double aRadius = sketchAnnotationScale() * 2.2 + 0.5;
  TopoDS_Compound aHighlight;
  BRep_Builder aHighlightBuilder;
  aHighlightBuilder.MakeCompound(aHighlight);
  constexpr int aSegments = 40;
  std::vector<gp_Pnt2d> aPoints;
  for (int i = 0; i <= aSegments; ++i)
  {
    const double anAngle = 2.0 * 3.14159265358979323846 * i / aSegments;
    aPoints.push_back(add(aCenter,
                          gp_Pnt2d(std::cos(anAngle), std::sin(anAngle)),
                          aRadius));
  }
  try
  {
    for (std::size_t i = 1; i < aPoints.size(); ++i)
    {
      aHighlightBuilder.Add(
          aHighlight,
          BRepBuilderAPI_MakeEdge(mySketch->to3d(aPoints[i - 1]),
                                  mySketch->to3d(aPoints[i]))
              .Edge());
    }
  }
  catch (const Standard_Failure&)
  {
    return;
  }

  myConstraintHighlight = new AIS_Shape(aHighlight);
  const Quantity_Color aHighlightColor(1.0, 0.85, 0.20, Quantity_TOC_sRGB);
  myConstraintHighlight->SetColor(aHighlightColor);
  myConstraintHighlight->SetDisplayMode(AIS_WireFrame);
  myConstraintHighlight->SetZLayer(Graphic3d_ZLayerId_Topmost);
  myConstraintHighlight->Attributes()->SetLineAspect(
      new Prs3d_LineAspect(aHighlightColor, Aspect_TOL_SOLID, 3.0));
  myContext->Display(myConstraintHighlight, AIS_WireFrame, -1, Standard_False);
}

void OcctView::setSketchAnnotationsVisible(bool theOn)
{
  mySketchAnnotationsVisible = theOn;
  if (!mySketchMode || myContext.IsNull())
  {
    return;
  }
  rebuildSketchAnnotations();
  myContext->UpdateCurrentViewer();
}

void OcctView::clearSketchAnnotations()
{
  if (!myContext.IsNull())
  {
    for (auto& anObject : mySketchAnnotations)
    {
      if (!anObject.IsNull())
      {
        myContext->Remove(anObject, Standard_False);
      }
    }
  }
  mySketchAnnotations.clear();
}

double OcctView::sketchAnnotationScale() const
{
  if (!mySketch)
  {
    return 2.5;
  }

  double aMinX = 1.0e300;
  double aMinY = 1.0e300;
  double aMaxX = -1.0e300;
  double aMaxY = -1.0e300;
  bool hasExtent = false;
  const auto include = [&](double theX, double theY)
  {
    aMinX = std::min(aMinX, theX);
    aMinY = std::min(aMinY, theY);
    aMaxX = std::max(aMaxX, theX);
    aMaxY = std::max(aMaxY, theY);
    hasExtent = true;
  };

  for (const auto& aPoint : mySketch->points())
  {
    include(aPoint.x, aPoint.y);
  }
  for (const auto& aCircle : mySketch->circles())
  {
    const auto* aCenter = mySketch->point(aCircle.center);
    if (!aCenter)
    {
      continue;
    }
    include(aCenter->x - aCircle.radius, aCenter->y - aCircle.radius);
    include(aCenter->x + aCircle.radius, aCenter->y + aCircle.radius);
  }
  if (!hasExtent)
  {
    return 2.5;
  }

  const double anExtent = std::max(aMaxX - aMinX, aMaxY - aMinY);
  return std::clamp(anExtent / 45.0, 0.05, 50.0);
}

void OcctView::rebuildSketchAnnotations()
{
  clearSketchAnnotations();
  myConstraintHits.clear();
  if (!mySketch || !mySketchAnnotationsVisible || myContext.IsNull()
      || mySketch->constraints().empty())
  {
    return;
  }

  const double aScale = sketchAnnotationScale();
  const double aTextHeight = aScale;
  const double aGlyphHeight = aScale * 0.9;
  const double anOffset = aScale * 3.0;
  const double anArrow = aScale * 0.9;
  const Quantity_Color aDimensionColor(0.15, 0.85, 1.0, Quantity_TOC_sRGB);
  const Quantity_Color aConstraintColor(1.0, 0.45, 0.85, Quantity_TOC_sRGB);

  TopoDS_Compound aDimensions;
  BRep_Builder aDimensionBuilder;
  aDimensionBuilder.MakeCompound(aDimensions);
  TopoDS_Compound aGlyphs;
  BRep_Builder aGlyphBuilder;
  aGlyphBuilder.MakeCompound(aGlyphs);
  bool hasDimensions = false;
  bool hasGlyphs = false;

  const auto addSegment = [&](const gp_Pnt2d& theA, const gp_Pnt2d& theB)
  {
    try
    {
      aDimensionBuilder.Add(
          aDimensions,
          BRepBuilderAPI_MakeEdge(mySketch->to3d(theA), mySketch->to3d(theB)).Edge());
      hasDimensions = true;
    }
    catch (const Standard_Failure&)
    {
    }
  };

  const auto addGlyphSegment = [&](const gp_Pnt2d& theA, const gp_Pnt2d& theB)
  {
    try
    {
      aGlyphBuilder.Add(
          aGlyphs,
          BRepBuilderAPI_MakeEdge(mySketch->to3d(theA), mySketch->to3d(theB)).Edge());
      hasGlyphs = true;
    }
    catch (const Standard_Failure&)
    {
    }
  };

  const auto addPolyline = [&](const std::vector<gp_Pnt2d>& thePoints)
  {
    for (std::size_t i = 1; i < thePoints.size(); ++i)
    {
      addSegment(thePoints[i - 1], thePoints[i]);
    }
  };

  const auto addGlyphPolyline = [&](const std::vector<gp_Pnt2d>& thePoints)
  {
    for (std::size_t i = 1; i < thePoints.size(); ++i)
    {
      addGlyphSegment(thePoints[i - 1], thePoints[i]);
    }
  };

  const auto addArrow = [&](const gp_Pnt2d& theTip, const gp_Pnt2d& theDirection)
  {
    const gp_Pnt2d aDir = normalized(theDirection);
    const gp_Pnt2d aNormal(-aDir.Y(), aDir.X());
    const gp_Pnt2d aBase = add(theTip, aDir, -anArrow);
    addSegment(theTip, add(aBase, aNormal, anArrow * 0.42));
    addSegment(theTip, add(aBase, aNormal, -anArrow * 0.42));
  };

  const auto arcMidpoint = [&](const occad::Sketch::Arc& theArc, gp_Pnt2d& thePoint)
  {
    const auto* aMid = mySketch->point(theArc.mid);
    if (!aMid)
    {
      return false;
    }
    thePoint = point2d(*aMid);
    return true;
  };

  const auto lineMidpoint = [&](occad::Id theLine, gp_Pnt2d& thePoint)
  {
    const auto* aLine = mySketch->line(theLine);
    const auto* aP1 = aLine ? mySketch->point(aLine->p1) : nullptr;
    const auto* aP2 = aLine ? mySketch->point(aLine->p2) : nullptr;
    if (!aP1 || !aP2)
    {
      return false;
    }
    thePoint = gp_Pnt2d((aP1->x + aP2->x) * 0.5, (aP1->y + aP2->y) * 0.5);
    return true;
  };

  const auto entityAnchor = [&](occad::Id theId, gp_Pnt2d& thePoint)
  {
    if (const auto* aPoint = mySketch->point(theId))
    {
      thePoint = point2d(*aPoint);
      return true;
    }
    if (lineMidpoint(theId, thePoint))
    {
      return true;
    }
    if (const auto* aCircle = mySketch->circle(theId))
    {
      const auto* aCenter = mySketch->point(aCircle->center);
      if (aCenter)
      {
        thePoint = point2d(*aCenter);
        return true;
      }
    }
    if (const auto* anArc = mySketch->arc(theId))
    {
      return arcMidpoint(*anArc, thePoint);
    }
    if (const auto* aSpline = mySketch->spline(theId))
    {
      if (!aSpline->points.empty())
      {
        if (const auto* aPoint = mySketch->point(aSpline->points.front()))
        {
          thePoint = point2d(*aPoint);
          return true;
        }
      }
    }
    return false;
  };

  const auto betweenAnchors = [&](occad::Id theA, occad::Id theB,
                                  gp_Pnt2d& thePoint)
  {
    gp_Pnt2d aFirst;
    gp_Pnt2d aSecond;
    if (!entityAnchor(theA, aFirst) || !entityAnchor(theB, aSecond))
    {
      return false;
    }
    thePoint = gp_Pnt2d((aFirst.X() + aSecond.X()) * 0.5,
                        (aFirst.Y() + aSecond.Y()) * 0.5);
    return true;
  };

  const auto splineEndPoint = [&](const occad::Sketch::Spline& theSpline,
                                  int theEnd, gp_Pnt2d& thePoint)
  {
    if (theSpline.points.empty())
    {
      return false;
    }
    const occad::Id anId = theEnd == 0 ? theSpline.points.front()
                                       : theSpline.points.back();
    const auto* aPoint = mySketch->point(anId);
    if (!aPoint)
    {
      return false;
    }
    thePoint = point2d(*aPoint);
    return true;
  };

  std::map<long long, int> aSlotCounts;
  const auto nextSlot = [&](const gp_Pnt2d& theAnchor)
  {
    const long long aKey =
        static_cast<long long>(std::llround(theAnchor.X() * 100.0)) * 1000000LL
        + static_cast<long long>(std::llround(theAnchor.Y() * 100.0));
    return aSlotCounts[aKey]++;
  };

  for (const auto& aConstraint : mySketch->constraints())
  {
    switch (aConstraint.type)
    {
      case occad::Sketch::ConstraintType::Distance:
      {
        const auto* aP1 = mySketch->point(aConstraint.a);
        const auto* aP2 = mySketch->point(aConstraint.b);
        if (!aP1 || !aP2)
        {
          continue;
        }
        const gp_Pnt2d a = point2d(*aP1);
        const gp_Pnt2d b = point2d(*aP2);
        if (length(gp_Pnt2d(b.X() - a.X(), b.Y() - a.Y())) < 1.0e-9)
        {
          continue;
        }
        const gp_Pnt2d aDir = direction2d(a, b);
        gp_Pnt2d aNormal(-aDir.Y(), aDir.X());
        const gp_Pnt2d aMid((a.X() + b.X()) * 0.5, (a.Y() + b.Y()) * 0.5);
        if (dot(aNormal, aMid) < 0.0)
        {
          aNormal = gp_Pnt2d(-aNormal.X(), -aNormal.Y());
        }
        const double aDistance = anOffset * 1.4;
        const gp_Pnt2d aStart = add(a, aNormal, aDistance);
        const gp_Pnt2d anEnd = add(b, aNormal, aDistance);
        addSegment(a, add(a, aNormal, aDistance + aScale * 0.8));
        addSegment(b, add(b, aNormal, aDistance + aScale * 0.8));
        addSegment(aStart, anEnd);
        addArrow(aStart, gp_Pnt2d(-aDir.X(), -aDir.Y()));
        addArrow(anEnd, aDir);
        const gp_Pnt2d aTextPosition =
            add(aMid, aNormal, aDistance + aScale * 1.1);
        appendTextShape(aDimensions, aDimensionBuilder,
                        formatNumber(aConstraint.value), mySketch->plane(),
                        aTextPosition, aTextHeight, true, hasDimensions);
        myConstraintHits.push_back(
            {aConstraint.id, mySketch->to3d(aTextPosition), 16.0});
        continue;
      }
      case occad::Sketch::ConstraintType::Radius:
      case occad::Sketch::ConstraintType::Diameter:
      {
        gp_Pnt2d aCenter;
        double aRadius = 0.0;
        if (const auto* aCircle = mySketch->circle(aConstraint.a))
        {
          const auto* aPoint = mySketch->point(aCircle->center);
          if (!aPoint)
          {
            continue;
          }
          aCenter = point2d(*aPoint);
          aRadius = aCircle->radius;
        }
        else if (const auto* anArc = mySketch->arc(aConstraint.a))
        {
          if (!arcGeometry(*mySketch, *anArc, aCenter, aRadius))
          {
            continue;
          }
        }
        else
        {
          continue;
        }

        const gp_Pnt2d aDir(0.7071067811865476, 0.7071067811865476);
        const gp_Pnt2d aOnCircle = add(aCenter, aDir, aRadius);
        const gp_Pnt2d anElbow = add(aCenter, aDir, aRadius + anOffset * 1.4);
        const gp_Pnt2d aTail = add(anElbow, gp_Pnt2d(1.0, 0.0), aScale * 2.2);
        addSegment(aOnCircle, anElbow);
        addSegment(anElbow, aTail);

        QString aText;
        if (aConstraint.type == occad::Sketch::ConstraintType::Radius)
        {
          addSegment(aCenter, aOnCircle);
          addArrow(aOnCircle, gp_Pnt2d(-aDir.X(), -aDir.Y()));
          aText = QStringLiteral("R") + formatNumber(aRadius);
        }
        else
        {
          addSegment(add(aCenter, aDir, -aRadius), aOnCircle);
          addArrow(add(aCenter, aDir, -aRadius), gp_Pnt2d(-aDir.X(), -aDir.Y()));
          addArrow(aOnCircle, aDir);
          aText = QStringLiteral("Ø") + formatNumber(aRadius * 2.0);
        }
        const gp_Pnt2d aTextPosition =
            add(anElbow, gp_Pnt2d(1.0, 0.55), aScale * 1.6);
        appendTextShape(aDimensions, aDimensionBuilder, aText, mySketch->plane(),
                        aTextPosition, aTextHeight, true, hasDimensions);
        myConstraintHits.push_back(
            {aConstraint.id, mySketch->to3d(aTextPosition), 16.0});
        continue;
      }
      case occad::Sketch::ConstraintType::Angle:
      {
        const auto* aLine1 = mySketch->line(aConstraint.a);
        const auto* aLine2 = mySketch->line(aConstraint.b);
        const auto* aP1 = aLine1 ? mySketch->point(aLine1->p1) : nullptr;
        const auto* aP2 = aLine1 ? mySketch->point(aLine1->p2) : nullptr;
        const auto* aP3 = aLine2 ? mySketch->point(aLine2->p1) : nullptr;
        const auto* aP4 = aLine2 ? mySketch->point(aLine2->p2) : nullptr;
        if (!aP1 || !aP2 || !aP3 || !aP4)
        {
          continue;
        }
        gp_Pnt2d aDir1 = direction2d(point2d(*aP1), point2d(*aP2));
        gp_Pnt2d aDir2 = direction2d(point2d(*aP3), point2d(*aP4));
        gp_Pnt2d anOrigin;
        if (!lineIntersection(point2d(*aP1), aDir1, point2d(*aP3), aDir2,
                              anOrigin))
        {
          continue;
        }
        if (dot(aDir1, gp_Pnt2d(aP1->x - anOrigin.X(), aP1->y - anOrigin.Y())) < 0.0)
        {
          aDir1 = gp_Pnt2d(-aDir1.X(), -aDir1.Y());
        }
        if (dot(aDir2, gp_Pnt2d(aP3->x - anOrigin.X(), aP3->y - anOrigin.Y())) < 0.0)
        {
          aDir2 = gp_Pnt2d(-aDir2.X(), -aDir2.Y());
        }
        const double aCross =
            aDir1.X() * aDir2.Y() - aDir1.Y() * aDir2.X();
        const double aSign = aCross >= 0.0 ? 1.0 : -1.0;
        const double aSweep = aSign * aConstraint.value;
        if (std::abs(aSweep) < 1.0e-6)
        {
          continue;
        }
        const double aStartAngle = std::atan2(aDir1.Y(), aDir1.X());
        const double anArcRadius = anOffset * 1.6;
        std::vector<gp_Pnt2d> anArcPoints;
        constexpr int aSegments = 32;
        for (int i = 0; i <= aSegments; ++i)
        {
          const double anAngle =
              aStartAngle + aSweep * static_cast<double>(i) / aSegments;
          anArcPoints.push_back(add(anOrigin,
                                    gp_Pnt2d(std::cos(anAngle), std::sin(anAngle)),
                                    anArcRadius));
        }
        addPolyline(anArcPoints);
        const double aMidAngle = aStartAngle + aSweep * 0.5;
        const QString aText =
            formatNumber(aConstraint.value * 180.0 / 3.14159265358979323846)
            + QStringLiteral("°");
        const gp_Pnt2d aTextPosition =
            add(anOrigin, gp_Pnt2d(std::cos(aMidAngle), std::sin(aMidAngle)),
                anArcRadius + aScale * 0.9);
        appendTextShape(aDimensions, aDimensionBuilder, aText, mySketch->plane(),
                        aTextPosition, aTextHeight, true, hasDimensions);
        myConstraintHits.push_back(
            {aConstraint.id, mySketch->to3d(aTextPosition), 16.0});
        continue;
      }
      default:
        break;
    }

    QString aGlyph;
    gp_Pnt2d anAnchor;
    bool hasAnchor = false;
    switch (aConstraint.type)
    {
      case occad::Sketch::ConstraintType::Coincident:
      {
        const auto* aPoint = mySketch->point(aConstraint.a);
        if (aPoint)
        {
          const gp_Pnt2d aCenter = point2d(*aPoint);
          std::vector<gp_Pnt2d> aCirclePoints;
          constexpr int aSegments = 16;
          for (int i = 0; i <= aSegments; ++i)
          {
            const double anAngle =
                2.0 * 3.14159265358979323846 * i / aSegments;
            aCirclePoints.push_back(
                add(aCenter, gp_Pnt2d(std::cos(anAngle), std::sin(anAngle)),
                    aScale * 0.55));
          }
          addGlyphPolyline(aCirclePoints);
          myConstraintHits.push_back(
              {aConstraint.id, mySketch->to3d(aCenter), 10.0});
        }
        continue;
      }
      case occad::Sketch::ConstraintType::Horizontal:
        aGlyph = QStringLiteral("H");
        hasAnchor = lineMidpoint(aConstraint.a, anAnchor);
        break;
      case occad::Sketch::ConstraintType::Vertical:
        aGlyph = QStringLiteral("V");
        hasAnchor = lineMidpoint(aConstraint.a, anAnchor);
        break;
      case occad::Sketch::ConstraintType::Parallel:
        aGlyph = QStringLiteral("||");
        hasAnchor = betweenAnchors(aConstraint.a, aConstraint.b, anAnchor);
        break;
      case occad::Sketch::ConstraintType::Perpendicular:
        aGlyph = QStringLiteral("L");
        hasAnchor = betweenAnchors(aConstraint.a, aConstraint.b, anAnchor);
        break;
      case occad::Sketch::ConstraintType::EqualLength:
        aGlyph = QStringLiteral("=");
        hasAnchor = betweenAnchors(aConstraint.a, aConstraint.b, anAnchor);
        break;
      case occad::Sketch::ConstraintType::EqualRadius:
        aGlyph = QStringLiteral("=R");
        hasAnchor = betweenAnchors(aConstraint.a, aConstraint.b, anAnchor);
        break;
      case occad::Sketch::ConstraintType::Fixed:
        aGlyph = QStringLiteral("F");
        if (const auto* aPoint = mySketch->point(aConstraint.a))
        {
          anAnchor = point2d(*aPoint);
          hasAnchor = true;
        }
        break;
      case occad::Sketch::ConstraintType::Symmetric:
        aGlyph = QStringLiteral("S");
        hasAnchor = betweenAnchors(aConstraint.a, aConstraint.b, anAnchor);
        break;
      case occad::Sketch::ConstraintType::PointOnLine:
      case occad::Sketch::ConstraintType::PointOnCircle:
      case occad::Sketch::ConstraintType::PointOnArc:
      case occad::Sketch::ConstraintType::PointOnSpline:
        aGlyph = QStringLiteral("P");
        if (const auto* aPoint = mySketch->point(aConstraint.a))
        {
          anAnchor = point2d(*aPoint);
          hasAnchor = true;
        }
        break;
      case occad::Sketch::ConstraintType::TangentLineCircle:
      case occad::Sketch::ConstraintType::TangentLineArc:
      case occad::Sketch::ConstraintType::TangentLineSpline:
      case occad::Sketch::ConstraintType::TangentLineSplineEnd:
        aGlyph = QStringLiteral("T");
        hasAnchor = betweenAnchors(aConstraint.a, aConstraint.b, anAnchor);
        break;
      case occad::Sketch::ConstraintType::TangentArcArc:
        aGlyph = QStringLiteral("T");
        hasAnchor = betweenAnchors(aConstraint.a, aConstraint.b, anAnchor);
        break;
      case occad::Sketch::ConstraintType::SplineG1:
      case occad::Sketch::ConstraintType::SplineG2:
      {
        aGlyph = aConstraint.type == occad::Sketch::ConstraintType::SplineG1
                     ? QStringLiteral("G1")
                     : QStringLiteral("G2");
        const auto* aFirst = mySketch->spline(aConstraint.a);
        if (aFirst)
        {
          const int aCode = static_cast<int>(std::llround(aConstraint.value));
          hasAnchor = splineEndPoint(*aFirst, aCode / 2, anAnchor);
        }
        break;
      }
      default:
        break;
    }

    if (!hasAnchor || aGlyph.isEmpty())
    {
      continue;
    }
    const int aSlot = nextSlot(anAnchor);
    const gp_Pnt2d aGlyphPosition =
        add(anAnchor, gp_Pnt2d(0.0, 1.0), aScale * (1.2 + aSlot * 1.5));
    appendTextShape(aGlyphs, aGlyphBuilder, aGlyph, mySketch->plane(),
                    aGlyphPosition, aGlyphHeight, true, hasGlyphs);
    myConstraintHits.push_back(
        {aConstraint.id, mySketch->to3d(aGlyphPosition), 14.0});
  }

  const auto displayCompound = [&](const TopoDS_Compound& theCompound,
                                   const Quantity_Color& theColor,
                                   bool theHasShape)
  {
    if (!theHasShape)
    {
      return;
    }
    Handle(AIS_Shape) anAnnotations = new AIS_Shape(theCompound);
    anAnnotations->SetColor(theColor);
    anAnnotations->SetDisplayMode(AIS_WireFrame);
    anAnnotations->SetZLayer(Graphic3d_ZLayerId_Topmost);
    anAnnotations->Attributes()->SetLineAspect(
        new Prs3d_LineAspect(theColor, Aspect_TOL_SOLID, 1.4));
    myContext->Display(anAnnotations, AIS_WireFrame, -1, Standard_False);
    mySketchAnnotations.push_back(anAnnotations);
  };
  displayCompound(aDimensions, aDimensionColor, hasDimensions);
  displayCompound(aGlyphs, aConstraintColor, hasGlyphs);
}

QPointF OcctView::projectToWidget(const gp_Pnt& thePoint) const
{
  if (myV3dView.IsNull())
  {
    return {};
  }
  Standard_Integer anX = 0;
  Standard_Integer anY = 0;
  myV3dView->Convert(thePoint.X(), thePoint.Y(), thePoint.Z(), anX, anY);
  const qreal aDpr = devicePixelRatioF();
  return QPointF(anX / aDpr, anY / aDpr);
}

occad::Id OcctView::findConstraintNear(const QPoint& thePos) const
{
  if (!mySketch || myV3dView.IsNull())
  {
    return occad::InvalidId;
  }
  occad::Id aBest = occad::InvalidId;
  double aBestDistance = 1.0e9;
  for (const ConstraintHit& aHit : myConstraintHits)
  {
    const QPointF aPoint = projectToWidget(aHit.position);
    const double aDistance = std::hypot(aPoint.x() - thePos.x(),
                                        aPoint.y() - thePos.y());
    if (aDistance <= aHit.pixelRadius && aDistance < aBestDistance)
    {
      aBest = aHit.constraintId;
      aBestDistance = aDistance;
    }
  }
  return aBest;
}

void OcctView::selectSketchConstraint(occad::Id theConstraint)
{
  mySelectedConstraint = theConstraint;
  myDraggingPoint = occad::InvalidId;
  mySelectedLine = occad::InvalidId;
  mySelectedCircle = occad::InvalidId;
  mySelectedArc = occad::InvalidId;
  rebuildSketchSelection();
  myContext->UpdateCurrentViewer();
  emit sketchSelectionChanged();
}

bool OcctView::editSelectedSketchConstraint()
{
  if (!mySketch)
  {
    return false;
  }
  occad::Sketch::Constraint* aConstraint =
      mySketch->constraint(mySelectedConstraint);
  if (!aConstraint
      || !occad::Sketch::isDimensionConstraint(aConstraint->type))
  {
    return false;
  }

  bool isOk = false;
  double aValue = aConstraint->value;
  QString aTitle;
  QString aLabel;
  double aMinimum = 0.001;
  double aMaximum = 1.0e6;
  constexpr double aPi = 3.14159265358979323846;
  switch (aConstraint->type)
  {
    case occad::Sketch::ConstraintType::Distance:
      aTitle = tr("Линейный размер");
      aLabel = tr("Расстояние, мм:");
      break;
    case occad::Sketch::ConstraintType::Radius:
      aTitle = tr("Радиус");
      aLabel = tr("Радиус, мм:");
      break;
    case occad::Sketch::ConstraintType::Diameter:
      aTitle = tr("Диаметр");
      aLabel = tr("Диаметр, мм:");
      break;
    case occad::Sketch::ConstraintType::Angle:
      aTitle = tr("Угловой размер");
      aLabel = tr("Угол, °:");
      aValue = aConstraint->value * 180.0 / aPi;
      aMinimum = 0.1;
      aMaximum = 359.9;
      break;
    default:
      return false;
  }

  double aNewValue = QInputDialog::getDouble(
      this, aTitle, aLabel, aValue, aMinimum, aMaximum, 3, &isOk);
  if (!isOk)
  {
    return false;
  }
  if (aConstraint->type == occad::Sketch::ConstraintType::Angle)
  {
    aNewValue = aNewValue * aPi / 180.0;
  }

  emit sketchEditStarted();
  const double anOldValue = aConstraint->value;
  if (!mySketch->setConstraintValue(mySelectedConstraint, aNewValue))
  {
    return false;
  }

  QString anError;
  if (mySketch->solve(&anError) == occad::Sketch::SolveStatus::Failed)
  {
    aConstraint->value = anOldValue;
    mySketch->solve();
    emit sketchError(anError);
    rebuildSketchShape();
    myContext->UpdateCurrentViewer();
    return false;
  }

  rebuildSketchShape();
  myContext->UpdateCurrentViewer();
  emit sketchChanged();
  return true;
}

void OcctView::deleteSelectedSketchConstraint()
{
  if (!mySketch || mySelectedConstraint == occad::InvalidId)
  {
    return;
  }
  if (!mySketch->constraint(mySelectedConstraint))
  {
    mySelectedConstraint = occad::InvalidId;
    return;
  }

  emit sketchEditStarted();
  mySketch->removeConstraint(mySelectedConstraint);
  mySelectedConstraint = occad::InvalidId;
  solveSketch();
}

void OcctView::rebuildSketchGrid(const gp_Ax3& thePlane)
{
  if (!mySketchGridShape.IsNull())
  {
    myContext->Remove(mySketchGridShape, Standard_False);
    mySketchGridShape.Nullify();
  }

  constexpr double aHalf = 200.0;
  constexpr double aStep = 10.0;
  const gp_Pnt anOrigin = thePlane.Location();
  const gp_Vec aWx(thePlane.XDirection());
  const gp_Vec aWy(thePlane.YDirection());
  const auto to3d = [&anOrigin, &aWx, &aWy](double theX, double theY)
  { return anOrigin.Translated(aWx * theX + aWy * theY); };

  TopoDS_Compound aCompound;
  BRep_Builder aBuilder;
  aBuilder.MakeCompound(aCompound);

  for (double aCoord = -aHalf; aCoord <= aHalf + 0.1; aCoord += aStep)
  {
    TopoDS_Edge aVertical = BRepBuilderAPI_MakeEdge(
                                to3d(aCoord, -aHalf), to3d(aCoord, aHalf))
                                .Edge();
    TopoDS_Edge aHorizontal = BRepBuilderAPI_MakeEdge(
                                  to3d(-aHalf, aCoord), to3d(aHalf, aCoord))
                                  .Edge();
    aBuilder.Add(aCompound, aVertical);
    aBuilder.Add(aCompound, aHorizontal);
  }

  mySketchGridShape = new AIS_Shape(aCompound);
  mySketchGridShape->SetColor(Quantity_Color(0.38, 0.43, 0.52, Quantity_TOC_RGB));
  mySketchGridShape->SetDisplayMode(AIS_WireFrame);
  mySketchGridShape->SetZLayer(Graphic3d_ZLayerId_Top);
  mySketchGridShape->Attributes()->SetLineAspect(
      new Prs3d_LineAspect(Quantity_Color(0.38, 0.43, 0.52, Quantity_TOC_RGB),
                           Aspect_TOL_SOLID, 1.0));
  myContext->Display(mySketchGridShape, AIS_WireFrame, -1, Standard_False);
}

void OcctView::clearSketchPreview()
{
  if (!myPreviewShape.IsNull())
  {
    myContext->Remove(myPreviewShape, Standard_False);
    myPreviewShape.Nullify();
  }
}

void OcctView::updateSketchPreview(const gp_Pnt2d& thePoint)
{
  clearSketchPreview();
  if (!mySketch || !myHasFirstPoint)
  {
    return;
  }

  const auto to3d = [this](double theX, double theY)
  { return mySketch->to3d(gp_Pnt2d(theX, theY)); };

  TopoDS_Compound aCompound;
  BRep_Builder aBuilder;
  aBuilder.MakeCompound(aCompound);

  try
  {
    if (myTool == SketchTool::Line || myTool == SketchTool::Polyline)
    {
      if (myFirstPoint2d.Distance(thePoint) <= occad::units::Tolerance)
      {
        return;
      }
      TopoDS_Edge anEdge =
          BRepBuilderAPI_MakeEdge(to3d(myFirstPoint2d.X(), myFirstPoint2d.Y()),
                                  to3d(thePoint.X(), thePoint.Y()))
              .Edge();
      aBuilder.Add(aCompound, anEdge);
    }
    else if (myTool == SketchTool::Spline)
    {
      if (mySplinePoints.empty())
      {
        return;
      }
      std::vector<gp_Pnt> aSplinePoints;
      for (const occad::Id aPointId : mySplinePoints)
      {
        if (const auto* aPoint = mySketch->point(aPointId))
        {
          aSplinePoints.push_back(mySketch->to3d(gp_Pnt2d(aPoint->x, aPoint->y)));
        }
      }
      if (aSplinePoints.empty()
          || aSplinePoints.back().Distance(mySketch->to3d(thePoint))
                 <= occad::units::Tolerance)
      {
        return;
      }
      aSplinePoints.push_back(mySketch->to3d(thePoint));
      for (std::size_t i = 1; i < aSplinePoints.size(); ++i)
      {
        TopoDS_Edge anEdge =
            BRepBuilderAPI_MakeEdge(aSplinePoints[i - 1], aSplinePoints[i]).Edge();
        aBuilder.Add(aCompound, anEdge);
      }
    }
    else if (myTool == SketchTool::Arc)
    {
      if (mySecondPoint == occad::InvalidId)
      {
        if (myFirstPoint2d.Distance(thePoint) > occad::units::Tolerance)
        {
          TopoDS_Edge anEdge =
              BRepBuilderAPI_MakeEdge(to3d(myFirstPoint2d.X(), myFirstPoint2d.Y()),
                                      to3d(thePoint.X(), thePoint.Y()))
                  .Edge();
          aBuilder.Add(aCompound, anEdge);
        }
      }
      else if (const occad::Sketch::Point* aMidPoint = mySketch->point(mySecondPoint))
      {
        bool isArcBuilt = false;
        try
        {
          GC_MakeArcOfCircle aMaker(
              mySketch->to3d(gp_Pnt2d(myFirstPoint2d.X(), myFirstPoint2d.Y())),
              mySketch->to3d(gp_Pnt2d(aMidPoint->x, aMidPoint->y)),
              mySketch->to3d(gp_Pnt2d(thePoint.X(), thePoint.Y())));
          if (aMaker.IsDone())
          {
            TopoDS_Edge anEdge = BRepBuilderAPI_MakeEdge(aMaker.Value()).Edge();
            aBuilder.Add(aCompound, anEdge);
            isArcBuilt = true;
          }
        }
        catch (const Standard_Failure&)
        {
          isArcBuilt = false;
        }

        if (!isArcBuilt)
        {
          if (myFirstPoint2d.Distance(gp_Pnt2d(aMidPoint->x, aMidPoint->y))
              > occad::units::Tolerance)
          {
            TopoDS_Edge aFirstEdge =
                BRepBuilderAPI_MakeEdge(to3d(myFirstPoint2d.X(), myFirstPoint2d.Y()),
                                        to3d(aMidPoint->x, aMidPoint->y))
                    .Edge();
            aBuilder.Add(aCompound, aFirstEdge);
          }
          if (gp_Pnt2d(aMidPoint->x, aMidPoint->y).Distance(thePoint)
              > occad::units::Tolerance)
          {
            TopoDS_Edge aSecondEdge =
                BRepBuilderAPI_MakeEdge(to3d(aMidPoint->x, aMidPoint->y),
                                        to3d(thePoint.X(), thePoint.Y()))
                    .Edge();
            aBuilder.Add(aCompound, aSecondEdge);
          }
        }
      }
    }
    else if (myTool == SketchTool::Rectangle)
    {
      const double anX1 = myFirstPoint2d.X();
      const double aY1 = myFirstPoint2d.Y();
      const double anX2 = thePoint.X();
      const double aY2 = thePoint.Y();
      if (std::abs(anX2 - anX1) <= occad::units::Tolerance
          || std::abs(aY2 - aY1) <= occad::units::Tolerance)
      {
        return;
      }
      const gp_Pnt aCorners[4] = {to3d(anX1, aY1), to3d(anX2, aY1), to3d(anX2, aY2),
                                  to3d(anX1, aY2)};
      for (int i = 0; i < 4; ++i)
      {
        TopoDS_Edge anEdge =
            BRepBuilderAPI_MakeEdge(aCorners[i], aCorners[(i + 1) % 4]).Edge();
        aBuilder.Add(aCompound, anEdge);
      }
    }
    else if (myTool == SketchTool::Circle)
    {
      const double aRadius = myFirstPoint2d.Distance(thePoint);
      if (aRadius > occad::units::Tolerance)
      {
        const gp_Pnt aCenter = to3d(myFirstPoint2d.X(), myFirstPoint2d.Y());
        const gp_Ax2 anAxes(aCenter, mySketch->plane().Direction(),
                            mySketch->plane().XDirection());
        TopoDS_Edge anEdge =
            BRepBuilderAPI_MakeEdge(gp_Circ(anAxes, aRadius)).Edge();
        aBuilder.Add(aCompound, anEdge);
      }
    }
  }
  catch (const Standard_Failure&)
  {
    return;
  }

  myPreviewShape = new AIS_Shape(aCompound);
  myPreviewShape->SetColor(Quantity_Color(1.0, 0.86, 0.30, Quantity_TOC_sRGB));
  myPreviewShape->SetDisplayMode(AIS_WireFrame);
  myPreviewShape->SetZLayer(Graphic3d_ZLayerId_Topmost);
  myPreviewShape->Attributes()->SetLineAspect(
      new Prs3d_LineAspect(Quantity_Color(1.0, 0.86, 0.30, Quantity_TOC_sRGB),
                           Aspect_TOL_DASH, 2.0));
  myContext->Display(myPreviewShape, AIS_WireFrame, -1, Standard_False);
  myContext->UpdateCurrentViewer();
}

void OcctView::cancelSketchOperation()
{
  myHasFirstPoint = false;
  myFirstPoint = occad::InvalidId;
  mySecondPoint = occad::InvalidId;
  myDraggingPoint = occad::InvalidId;
  mySplinePoints.clear();
  clearSketchPreview();
  if (myContext.IsNull())
  {
    return;
  }
  myContext->UpdateCurrentViewer();
}

bool OcctView::solveSketch(QString* theError)
{
  if (!mySketch)
  {
    return false;
  }

  QString anError;
  const auto aStatus = mySketch->solve(&anError);
  if (aStatus == occad::Sketch::SolveStatus::Failed)
  {
    if (theError)
    {
      *theError = anError;
    }
    emit sketchError(anError);
    return false;
  }

  rebuildSketchShape();
  myContext->UpdateCurrentViewer();
  emit sketchChanged();
  return true;
}

std::optional<gp_Pnt2d> OcctView::screenToSketch(const QPoint& thePos) const
{
  if (!mySketch || myV3dView.IsNull())
  {
    return std::nullopt;
  }

  const qreal aDpr = devicePixelRatioF();
  const int anX = qRound(thePos.x() * aDpr);
  const int aY = qRound(thePos.y() * aDpr);

  Standard_Real anXp = 0.0, aYp = 0.0, aZp = 0.0;
  Standard_Real aVx = 0.0, aVy = 0.0, aVz = 0.0;
  myV3dView->ConvertWithProj(anX, aY, anXp, aYp, aZp, aVx, aVy, aVz);

  const gp_Pnt aRayOrigin(anXp, aYp, aZp);
  const gp_Vec aRayDirection(aVx, aVy, aVz);
  const gp_Dir aPlaneNormal = mySketch->plane().Direction();
  const double aDenominator = aRayDirection.Dot(gp_Vec(aPlaneNormal));
  if (std::abs(aDenominator) < 1.0e-12)
  {
    return std::nullopt;
  }

  const double aT =
      gp_Vec(aRayOrigin, mySketch->plane().Location()).Dot(gp_Vec(aPlaneNormal))
      / aDenominator;
  const gp_Pnt aHit = aRayOrigin.Translated(aRayDirection * aT);
  return mySketch->to2d(aHit);
}

double OcctView::sketchPickTolerance(const QPoint& thePos) const
{
  const auto aPoint = screenToSketch(thePos);
  const auto aNeighbour = screenToSketch(thePos + QPoint(6, 0));
  if (!aPoint || !aNeighbour)
  {
    return 1.0;
  }
  return std::max(0.4, 1.5 * aPoint->Distance(*aNeighbour));
}

occad::Id OcctView::findPointNear(const gp_Pnt2d& thePoint, double theTolerance) const
{
  occad::Id aBest = occad::InvalidId;
  double aBestDistance = theTolerance;
  for (const auto& aCandidate : mySketch->points())
  {
    const double aDistance =
        gp_Pnt2d(aCandidate.x, aCandidate.y).Distance(thePoint);
    if (aDistance <= aBestDistance)
    {
      aBestDistance = aDistance;
      aBest = aCandidate.id;
    }
  }
  return aBest;
}

occad::Id OcctView::findLineNear(const gp_Pnt2d& thePoint, double theTolerance) const
{
  occad::Id aBest = occad::InvalidId;
  double aBestDistance = theTolerance;
  for (const auto& aLine : mySketch->lines())
  {
    const auto* aP1 = mySketch->point(aLine.p1);
    const auto* aP2 = mySketch->point(aLine.p2);
    if (!aP1 || !aP2)
    {
      continue;
    }
    const double aDx = aP2->x - aP1->x;
    const double aDy = aP2->y - aP1->y;
    const double aLength2 = aDx * aDx + aDy * aDy;
    double aT = 0.0;
    if (aLength2 > 1.0e-12)
    {
      aT = ((thePoint.X() - aP1->x) * aDx + (thePoint.Y() - aP1->y) * aDy) / aLength2;
      aT = std::clamp(aT, 0.0, 1.0);
    }
    const gp_Pnt2d aClosest(aP1->x + aT * aDx, aP1->y + aT * aDy);
    const double aDistance = aClosest.Distance(thePoint);
    if (aDistance <= aBestDistance)
    {
      aBestDistance = aDistance;
      aBest = aLine.id;
    }
  }
  return aBest;
}

occad::Id OcctView::findCircleNear(const gp_Pnt2d& thePoint, double theTolerance) const
{
  occad::Id aBest = occad::InvalidId;
  double aBestDistance = theTolerance;
  for (const auto& aCircle : mySketch->circles())
  {
    const auto* aCenter = mySketch->point(aCircle.center);
    if (!aCenter)
    {
      continue;
    }
    const double aDistance =
        std::abs(gp_Pnt2d(aCenter->x, aCenter->y).Distance(thePoint) - aCircle.radius);
    if (aDistance <= aBestDistance)
    {
      aBestDistance = aDistance;
      aBest = aCircle.id;
    }
  }
  return aBest;
}

occad::Id OcctView::findArcNear(const gp_Pnt2d& thePoint, double theTolerance) const
{
  occad::Id aBest = occad::InvalidId;
  double aBestDistance = theTolerance;
  for (const auto& anArc : mySketch->arcs())
  {
    const auto* a = mySketch->point(anArc.start);
    const auto* b = mySketch->point(anArc.mid);
    const auto* c = mySketch->point(anArc.end);
    if (!a || !b || !c)
    {
      continue;
    }
    try
    {
      GC_MakeArcOfCircle aMaker(mySketch->to3d(gp_Pnt2d(a->x, a->y)),
                                mySketch->to3d(gp_Pnt2d(b->x, b->y)),
                                mySketch->to3d(gp_Pnt2d(c->x, c->y)));
      if (!aMaker.IsDone())
      {
        continue;
      }
      TopoDS_Edge anEdge = BRepBuilderAPI_MakeEdge(aMaker.Value()).Edge();
      BRepAdaptor_Curve aCurve(anEdge);
      const double aFirst = aCurve.FirstParameter();
      const double aLast = aCurve.LastParameter();
      for (int i = 0; i <= 32; ++i)
      {
        const gp_Pnt a3d = aCurve.Value(aFirst + (aLast - aFirst) * i / 32.0);
        const gp_Pnt2d a2d = mySketch->to2d(a3d);
        const double aDistance = a2d.Distance(thePoint);
        if (aDistance <= aBestDistance)
        {
          aBestDistance = aDistance;
          aBest = anArc.id;
        }
      }
    }
    catch (const Standard_Failure&)
    {
      continue;
    }
  }
  return aBest;
}

void OcctView::handleSketchPress(const QPoint& thePos)
{
  if (!mySketch)
  {
    return;
  }

  const auto aPoint = screenToSketch(thePos);
  if (!aPoint)
  {
    return;
  }
  const double aTolerance = sketchPickTolerance(thePos);

  if (myTool == SketchTool::Select)
  {
    const occad::Id aConstraintId = findConstraintNear(thePos);
    if (aConstraintId != occad::InvalidId)
    {
      mySelectedConstraint = aConstraintId;
      myDraggingPoint = occad::InvalidId;
      mySelectedLine = occad::InvalidId;
      mySelectedCircle = occad::InvalidId;
      mySelectedArc = occad::InvalidId;
      rebuildSketchSelection();
      myContext->UpdateCurrentViewer();
      emit sketchSelectionChanged();
      return;
    }
    mySelectedConstraint = occad::InvalidId;
    mySelectedLine = occad::InvalidId;
    mySelectedCircle = occad::InvalidId;
    mySelectedArc = occad::InvalidId;
    const occad::Id aPointId = findPointNear(*aPoint, aTolerance);
    if (aPointId != occad::InvalidId)
    {
      myDraggingPoint = aPointId;
    }
    else
    {
      mySelectedLine = findLineNear(*aPoint, aTolerance);
      if (mySelectedLine == occad::InvalidId)
      {
        mySelectedCircle = findCircleNear(*aPoint, aTolerance);
      }
      if (mySelectedLine == occad::InvalidId && mySelectedCircle == occad::InvalidId)
      {
        mySelectedArc = findArcNear(*aPoint, aTolerance);
      }
    }
    rebuildSketchSelection();
    myContext->UpdateCurrentViewer();
    emit sketchSelectionChanged();
    return;
  }

  if (mySelectedConstraint != occad::InvalidId)
  {
    mySelectedConstraint = occad::InvalidId;
  }

  if (myTool == SketchTool::Rectangle)
  {
    if (!myHasFirstPoint)
    {
      myFirstPoint2d = *aPoint;
      myHasFirstPoint = true;
      updateSketchPreview(*aPoint);
      return;
    }

    const occad::Id aLine = mySketch->addRectangle(myFirstPoint2d.X(), myFirstPoint2d.Y(),
                                            aPoint->X(), aPoint->Y());
    myHasFirstPoint = false;
    clearSketchPreview();
    if (aLine != occad::InvalidId)
    {
      solveSketch();
    }
    return;
  }

  if (myTool == SketchTool::Spline)
  {
    const occad::Id aSnap = findPointNear(*aPoint, aTolerance);
    const occad::Id aPointId =
        aSnap != occad::InvalidId ? aSnap : mySketch->addPoint(aPoint->X(), aPoint->Y());

    if (!mySplinePoints.empty() && aPointId == mySplinePoints.front()
        && mySplinePoints.size() >= 3)
    {
      mySplinePoints.push_back(aPointId);
      finishSplineOperation();
      return;
    }
    if (!mySplinePoints.empty() && aPointId == mySplinePoints.back())
    {
      return;
    }

    mySplinePoints.push_back(aPointId);
    myHasFirstPoint = true;
    updateSketchPreview(*aPoint);
    return;
  }

  if (myTool == SketchTool::Arc)
  {
    const occad::Id aSnap = findPointNear(*aPoint, aTolerance);
    const occad::Id aPointId =
        aSnap != occad::InvalidId ? aSnap : mySketch->addPoint(aPoint->X(), aPoint->Y());

    if (myFirstPoint == occad::InvalidId)
    {
      myFirstPoint = aPointId;
      myHasFirstPoint = true;
      if (const auto* aStored = mySketch->point(aPointId))
      {
        myFirstPoint2d = gp_Pnt2d(aStored->x, aStored->y);
      }
      return;
    }
    if (mySecondPoint == occad::InvalidId)
    {
      if (aPointId == myFirstPoint)
      {
        return;
      }
      mySecondPoint = aPointId;
      if (const auto* aStored = mySketch->point(aPointId))
      {
        mySecondPoint2d = gp_Pnt2d(aStored->x, aStored->y);
      }
      updateSketchPreview(*aPoint);
      return;
    }
    if (aPointId == myFirstPoint || aPointId == mySecondPoint)
    {
      return;
    }

    const occad::Id anArcId =
        mySketch->addArc(myFirstPoint, mySecondPoint, aPointId);
    myFirstPoint = occad::InvalidId;
    mySecondPoint = occad::InvalidId;
    myHasFirstPoint = false;
    clearSketchPreview();
    if (anArcId != occad::InvalidId)
    {
      solveSketch();
    }
    return;
  }

  const occad::Id aSnap = findPointNear(*aPoint, aTolerance);
  const occad::Id aPointId =
      aSnap != occad::InvalidId ? aSnap : mySketch->addPoint(aPoint->X(), aPoint->Y());

  if (!myHasFirstPoint)
  {
    myFirstPoint = aPointId;
    if (const auto* aStored = mySketch->point(aPointId))
    {
      myFirstPoint2d = gp_Pnt2d(aStored->x, aStored->y);
    }
    myHasFirstPoint = true;
    return;
  }

  if (myTool == SketchTool::Line || myTool == SketchTool::Polyline)
  {
    if (aPointId == myFirstPoint)
    {
      return;
    }

    const occad::Id aLineId = mySketch->addLine(myFirstPoint, aPointId);
    if (aLineId != occad::InvalidId)
    {
      const auto* aStart = mySketch->point(myFirstPoint);
      const auto* anEnd = mySketch->point(aPointId);
      if (aStart && anEnd)
      {
        const double aDx = std::abs(anEnd->x - aStart->x);
        const double aDy = std::abs(anEnd->y - aStart->y);
        if (aDy <= aDx * 0.08)
        {
          mySketch->addHorizontal(aLineId);
        }
        else if (aDx <= aDy * 0.08)
        {
          mySketch->addVertical(aLineId);
        }
      }
    }
    if (myTool == SketchTool::Polyline && aLineId != occad::InvalidId)
    {
      myFirstPoint = aPointId;
      if (const auto* aStored = mySketch->point(aPointId))
      {
        myFirstPoint2d = gp_Pnt2d(aStored->x, aStored->y);
      }
      myHasFirstPoint = true;
    }
    else
    {
      myHasFirstPoint = false;
      myFirstPoint = occad::InvalidId;
    }
    clearSketchPreview();
    if (aLineId != occad::InvalidId)
    {
      solveSketch();
    }
  }
  else if (myTool == SketchTool::Circle)
  {
    const double aRadius = myFirstPoint2d.Distance(*aPoint);
    myHasFirstPoint = false;
    clearSketchPreview();
    if (mySketch->addCircle(myFirstPoint, aRadius) != occad::InvalidId)
    {
      solveSketch();
    }
  }
}

void OcctView::handleSketchMove(const QPoint& thePos)
{
  if (!mySketch)
  {
    return;
  }

  const auto aPoint = screenToSketch(thePos);
  if (!aPoint)
  {
    return;
  }

  if (myDraggingPoint != occad::InvalidId)
  {
    auto* aStored = mySketch->point(myDraggingPoint);
    if (aStored)
    {
      aStored->x = aPoint->X();
      aStored->y = aPoint->Y();
      solveSketch();
    }
    return;
  }

  if (myHasFirstPoint)
  {
    updateSketchPreview(*aPoint);
  }
}

void OcctView::handleSketchRelease(const QPoint& thePos)
{
  if (myDraggingPoint != occad::InvalidId)
  {
    myDraggingPoint = occad::InvalidId;
    solveSketch();
  }
  (void)thePos;
}

QList<QPair<QString, QString>> OcctView::selectionProperties() const
{
  QList<QPair<QString, QString>> aRows;
  if (myContext.IsNull())
  {
    return aRows;
  }

  std::vector<TopoDS_Shape> aSelectedShapes;
  myContext->InitSelected();
  while (myContext->MoreSelected())
  {
    const TopoDS_Shape aSelected = myContext->SelectedShape();
    if (!aSelected.IsNull())
    {
      aSelectedShapes.push_back(aSelected);
    }
    myContext->NextSelected();
  }
  if (aSelectedShapes.empty())
  {
    return aRows;
  }

  const TopoDS_Shape aShape = aSelectedShapes.front();

  const auto add = [&aRows](const QString& theName, const QString& theValue)
  {
    aRows.append({theName, theValue});
  };

  GProp_GProps aProps;
  switch (aShape.ShapeType())
  {
  case TopAbs_VERTEX:
  {
    add(tr("Тип"), tr("Вершина"));
    add(tr("Координаты"), formatPoint(BRep_Tool::Pnt(TopoDS::Vertex(aShape))));
    break;
  }
  case TopAbs_EDGE:
  {
    add(tr("Тип"), tr("Ребро"));
    BRepGProp::LinearProperties(aShape, aProps);
    add(tr("Длина"), tr("%1 мм").arg(formatNumber(aProps.Mass())));
    add(tr("Центр"), formatPoint(aProps.CentreOfMass()));

    BRepAdaptor_Curve aCurve(TopoDS::Edge(aShape));
    if (aCurve.GetType() == GeomAbs_Circle)
    {
      add(tr("Радиус"), tr("%1 мм").arg(formatNumber(aCurve.Circle().Radius())));
      add(tr("Диаметр"), tr("%1 мм").arg(formatNumber(2.0 * aCurve.Circle().Radius())));
    }
    break;
  }
  case TopAbs_FACE:
  {
    add(tr("Тип"), tr("Грань"));
    BRepGProp::SurfaceProperties(aShape, aProps);
    add(tr("Площадь"), tr("%1 мм²").arg(formatNumber(aProps.Mass())));
    add(tr("Центр"), formatPoint(aProps.CentreOfMass()));

    BRepAdaptor_Surface aSurface(TopoDS::Face(aShape));
    if (aSurface.GetType() == GeomAbs_Plane)
    {
      gp_Dir aNormal = aSurface.Plane().Axis().Direction();
      if (aShape.Orientation() == TopAbs_REVERSED)
      {
        aNormal.Reverse();
      }
      add(tr("Нормаль"), formatDirection(aNormal));
    }
    else if (aSurface.GetType() == GeomAbs_Cylinder)
    {
      add(tr("Радиус"), tr("%1 мм").arg(formatNumber(aSurface.Cylinder().Radius())));
    }
    break;
  }
  case TopAbs_SOLID:
  case TopAbs_COMPSOLID:
  case TopAbs_SHELL:
  case TopAbs_COMPOUND:
  {
    add(tr("Тип"), aShape.ShapeType() == TopAbs_SOLID ? tr("Тело") : tr("Оболочка"));
    BRepGProp::SurfaceProperties(aShape, aProps);
    add(tr("Площадь"), tr("%1 мм²").arg(formatNumber(aProps.Mass())));

    if (aShape.ShapeType() == TopAbs_SOLID)
    {
      GProp_GProps aVolumeProps;
      BRepGProp::VolumeProperties(aShape, aVolumeProps);
      add(tr("Объём"), tr("%1 мм³").arg(formatNumber(aVolumeProps.Mass())));
      add(tr("Центр масс"), formatPoint(aVolumeProps.CentreOfMass()));
    }
    else
    {
      add(tr("Центр"), formatPoint(aProps.CentreOfMass()));
    }
    break;
  }
  default:
    add(tr("Тип"), tr("Элемент"));
    break;
  }

  if (aSelectedShapes.size() > 1)
  {
    add(tr("Выбрано"), QString::number(static_cast<int>(aSelectedShapes.size())));
    if (aSelectedShapes.size() == 2)
    {
      const auto aDistance =
          occad::measureDistance(aSelectedShapes[0], aSelectedShapes[1]);
      if (aDistance)
      {
        add(tr("Расстояние"), tr("%1 мм").arg(formatNumber(*aDistance)));
      }
      const auto anAngle = occad::measureAngle(aSelectedShapes[0], aSelectedShapes[1]);
      if (anAngle)
      {
        add(tr("Угол"), tr("%1°").arg(QString::number(*anAngle * 180.0 / 3.14159265358979323846,
                                                     'f', 2)));
      }
    }
  }

  const Handle(AIS_InteractiveObject) anOwner = myContext->SelectedInteractive();
  for (const auto& aBodyShape : myBodyShapes)
  {
    if (aBodyShape.presentation == anOwner)
    {
      QString aName;
      if (aBodyShape.names)
      {
        aName = QString::fromStdString(aBodyShape.names->nameOf(aShape));
      }
      if (aName.isEmpty())
      {
        aName = occad::TopoNaming::describe(aBodyShape.presentation->Shape(), aShape);
      }
      if (!aName.isEmpty())
      {
        add(tr("Имя"), occad::TopoNaming::displayName(aName));
      }
      if (!aBodyShape.layers.isEmpty())
      {
        add(tr("Слои"), aBodyShape.layers);
      }
      break;
    }
  }

  return aRows;
}

bool OcctView::selectAt(const QPoint& thePos)
{
  if (myContext.IsNull() || myV3dView.IsNull())
  {
    return false;
  }

  const qreal aDpr = devicePixelRatioF();
  const Graphic3d_Vec2i aPoint(qRound(thePos.x() * aDpr), qRound(thePos.y() * aDpr));
  myContext->MoveTo(aPoint.x(), aPoint.y(), myV3dView, Standard_False);
  myContext->SelectDetected(AIS_SelectionScheme_Replace);
  myContext->UpdateCurrentViewer();
  emit selectionChanged();
  return myContext->HasSelectedShape();
}

void OcctView::setHLR(bool theOn)
{
  if (myV3dView.IsNull() || !myContext)
  {
    return;
  }
  try
  {
    myV3dView->SetComputedMode(theOn);
    if (theOn)
    {
      if (!myGridShape.IsNull())
      {
        myContext->Remove(myGridShape, Standard_False);
        myGridShape.Nullify();
      }
    }
    else
    {
      ensureGrid();
      if (!myGridVisible && !myGridShape.IsNull())
      {
        myContext->Erase(myGridShape, Standard_False);
      }
    }
    myHLR = theOn;
    myContext->UpdateCurrentViewer();
  }
  catch (const Standard_Failure& theFailure)
  {
    qCWarning(occadLog) << "HLR:" << QString::fromUtf8(theFailure.GetMessageString());
  }
}

void OcctView::setSnapEnabled(bool theOn)
{
  mySnapEnabled = theOn;
  if (!theOn)
  {
    hideSnap();
  }
}

void OcctView::hideSnap()
{
  if (myContext.IsNull() || mySnapPoint.IsNull())
  {
    return;
  }
  if (myContext->IsDisplayed(mySnapPoint))
  {
    myContext->Erase(mySnapPoint, Standard_False);
    myContext->UpdateCurrentViewer();
  }
  emit snapChanged(QString());
}

void OcctView::updateSnap(const QPoint& thePos)
{
  if (!mySnapEnabled || mySketchMode || myContext.IsNull() || mySnapPoint.IsNull())
  {
    hideSnap();
    return;
  }

  const qreal aDpr = devicePixelRatioF();
  const int aMouseX = qRound(thePos.x() * aDpr);
  const int aMouseY = qRound(thePos.y() * aDpr);
  const double aThreshold = 12.0 * aDpr;

  bool hasVertex = false;
  gp_Pnt aBestPoint;
  double aBest = aThreshold * aThreshold;

  for (const auto& aBodyShape : myBodyShapes)
  {
    if (aBodyShape.presentation.IsNull())
    {
      continue;
    }
    TopTools_IndexedMapOfShape aVertices;
    TopExp::MapShapes(aBodyShape.presentation->Shape(), TopAbs_VERTEX, aVertices);
    for (Standard_Integer i = 1; i <= aVertices.Extent(); ++i)
    {
      const gp_Pnt aPoint = BRep_Tool::Pnt(TopoDS::Vertex(aVertices(i)));
      Standard_Integer anX = 0;
      Standard_Integer aY = 0;
      myV3dView->Convert(aPoint.X(), aPoint.Y(), aPoint.Z(), anX, aY);
      const double aDistance =
          (anX - aMouseX) * (anX - aMouseX) + (aY - aMouseY) * (aY - aMouseY);
      if (aDistance < aBest)
      {
        aBest = aDistance;
        aBestPoint = aPoint;
        hasVertex = true;
      }
    }
  }

  if (!hasVertex)
  {
    hideSnap();
    return;
  }

  mySnapPoint->SetComponent(new Geom_CartesianPoint(aBestPoint));
  if (!myContext->IsDisplayed(mySnapPoint))
  {
    myContext->Display(mySnapPoint, Standard_False);
  }
  else
  {
    myContext->Redisplay(mySnapPoint, Standard_False);
  }
  myContext->UpdateCurrentViewer();
  emit snapChanged(tr("Привязка: вершина %1 мм").arg(formatPoint(aBestPoint)));
}

void OcctView::setShading(bool theOn)
{
  if (myContext.IsNull())
    return;
  myContext->SetDisplayMode(theOn ? AIS_Shaded : AIS_WireFrame, true);
}

void OcctView::setTrihedron(bool theOn)
{
  if (myV3dView.IsNull())
    return;
  myTrihedron = theOn;
  if (theOn)
  {
    myV3dView->TriedronDisplay(Aspect_TOTP_LEFT_LOWER, Quantity_NOC_WHITE, 0.075, V3d_ZBUFFER);
  }
  else
  {
    myV3dView->TriedronErase();
  }
  redraw();
}

bool OcctView::saveImage(const QString& thePath)
{
  if (myV3dView.IsNull())
    return false;

  // Рендерим кадр в память (независимо от того, какой формат умеет
  // сам OCCT), а записываем файл средствами Qt — PNG/JPEG/BMP всегда доступны.
  Image_PixMap aPixMap;
  V3d_ImageDumpOptions anOptions;
  const qreal aDpr = devicePixelRatioF();
  anOptions.Width = qRound(width() * aDpr);
  anOptions.Height = qRound(height() * aDpr);
  anOptions.BufferType = Graphic3d_BT_RGB;
  if (!myV3dView->ToPixMap(aPixMap, anOptions))
    return false;

  QImage::Format aFormat = QImage::Format_Invalid;
  switch (aPixMap.Format())
  {
  case Image_Format_RGB:   aFormat = QImage::Format_RGB888; break;
  case Image_Format_BGR:   aFormat = QImage::Format_BGR888; break;
  case Image_Format_RGBA:  aFormat = QImage::Format_RGBA8888; break;
  case Image_Format_BGRA:  aFormat = QImage::Format_ARGB32; break;
  case Image_Format_RGB32: aFormat = QImage::Format_RGB32; break;
  default: break;
  }
  if (aFormat == QImage::Format_Invalid)
    return false;

  const QImage anImage(static_cast<const uchar*>(aPixMap.Data()),
                       int(aPixMap.Width()), int(aPixMap.Height()),
                       int(aPixMap.SizeRowBytes()), aFormat);
  return anImage.copy().flipped(Qt::Vertical).save(thePath);
}
