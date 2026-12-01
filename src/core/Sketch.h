#ifndef OCCAD_SKETCH_H
#define OCCAD_SKETCH_H

#include "core/Types.h"

#include <QJsonObject>
#include <QString>

#include <TopoDS_Shape.hxx>
#include <TopoDS_Face.hxx>
#include <TopoDS_Face.hxx>
#include <TopoDS_Wire.hxx>
#include <gp_Ax3.hxx>
#include <gp_Pnt.hxx>
#include <gp_Pnt2d.hxx>

#include <memory>
#include <string>
#include <vector>

namespace occad
{
//! Плоский эскиз: 2D-геометрия и геометрические ограничения.
//! Решается библиотекой planegcs (FreeCAD), геометрия привязана
//! к плоскости gp_Ax3.
class Sketch
{
public:
  enum class ConstraintType
  {
    Coincident,
    Horizontal,
    Vertical,
    Distance,
    Radius,
    Diameter,
    Fixed,
    Parallel,
    Perpendicular,
    EqualLength,
    Angle,
    PointOnLine,
    PointOnCircle,
    TangentLineCircle,
    Symmetric,
    EqualRadius,
    PointOnArc,
    TangentLineArc,
    TangentArcArc,
    PointOnSpline,
    TangentLineSpline,
    TangentLineSplineEnd,
    SplineG1,
    SplineG2
  };

  enum class SolveStatus
  {
    Success,
    Converged,
    Failed
  };

  //! Замкнутый контур эскиза, пригодный для выдавливания.
  //! key содержит регионы через '|': каждый регион — внешний контур
  //! и его непосредственные отверстия через ';'.
  struct Profile
  {
    std::string key;                //!< Регионы (внешние контуры и острова)
    std::string outerKey;           //!< Ключ внешнего контура
    std::vector<std::string> holeKeys; //!< Отверстия внешнего контура
    QString label;                  //!< Подпись для интерфейса
    TopoDS_Wire wire;               //!< Внешний wire
  };

  struct Point
  {
    Id id = InvalidId;
    double x = 0.0;
    double y = 0.0;
    bool fixed = false;
  };

  struct Line
  {
    Id id = InvalidId;
    Id p1 = InvalidId;
    Id p2 = InvalidId;
  };

  struct Circle
  {
    Id id = InvalidId;
    Id center = InvalidId;
    double radius = 1.0;
  };

  //! Дуга по трём точкам: начало, точка на дуге, конец.
  struct Arc
  {
    Id id = InvalidId;
    Id start = InvalidId;
    Id mid = InvalidId;
    Id end = InvalidId;
  };

  //! Сплайн по контрольным точкам (clamped B-сплайн). Если первая
  //! и последняя точки совпадают, сплайн замкнут.
  struct Spline
  {
    Id id = InvalidId;
    std::vector<Id> points;
  };

  struct Constraint
  {
    Id id = InvalidId;
    ConstraintType type = ConstraintType::Coincident;
    Id a = InvalidId;
    Id b = InvalidId;
    Id c = InvalidId;
    double value = 0.0;
  };

  Sketch(Id theId, std::string theName, const gp_Ax3& thePlane);

  Id id() const { return myId; }
  const std::string& name() const { return myName; }
  void setName(std::string theName) { myName = std::move(theName); }

  const gp_Ax3& plane() const { return myPlane; }
  void setPlane(const gp_Ax3& thePlane) { myPlane = thePlane; }

  //! Привязка плоскости эскиза к грани тела.
  bool hasFaceBinding() const { return myFaceBodyId != InvalidId; }
  Id faceBodyId() const { return myFaceBodyId; }
  const std::string& faceName() const { return myFaceName; }
  const std::string& faceFallback() const { return myFaceFallback; }
  void bindToFace(Id theBodyId, std::string theName, std::string theFallback = {});
  void setFaceName(std::string theName) { myFaceName = std::move(theName); }
  void clearFaceBinding();
  //! Пересчитать плоскость по грани; возвращает true, если она изменилась.
  bool updatePlaneFromFace(const TopoDS_Face& theFace, QString* theError = nullptr);

  // --- Геометрия ---------------------------------------------------------
  Id addPoint(double theX, double theY);
  Id addLine(Id theP1, Id theP2);
  //! Прямоугольник по двум противоположным углам; 4 линии с H/V-ограничениями.
  Id addRectangle(double theX1, double theY1, double theX2, double theY2);
  Id addCircle(double theCx, double theCy, double theRadius);
  Id addCircle(Id theCenterPoint, double theRadius);
  Id addArc(Id theStartPoint, Id theMidPoint, Id theEndPoint);
  Id addSpline(const std::vector<Id>& thePoints);

  // --- Ограничения -------------------------------------------------------
  Id addCoincident(Id theP1, Id theP2);
  Id addHorizontal(Id theLine);
  Id addVertical(Id theLine);
  Id addDistance(Id theP1, Id theP2, double theDistance);
  Id addRadius(Id theCircle, double theRadius);
  Id addDiameter(Id theCircle, double theDiameter);
  Id addFixed(Id thePoint);

  Id addParallel(Id theLine1, Id theLine2);
  Id addPerpendicular(Id theLine1, Id theLine2);
  Id addEqualLength(Id theLine1, Id theLine2);
  //! Угол задаётся в градусах; внутри хранится в радианах.
  Id addAngle(Id theLine1, Id theLine2, double theDegrees);
  Id addPointOnLine(Id thePoint, Id theLine);
  Id addPointOnCircle(Id thePoint, Id theCircle);
  Id addTangentLineCircle(Id theLine, Id theCircle);
  Id addSymmetric(Id thePoint1, Id thePoint2, Id theLine);
  Id addEqualRadius(Id theCircle1, Id theCircle2);
  Id addPointOnArc(Id thePoint, Id theArc);
  Id addTangentLineArc(Id theLine, Id theArc);
  Id addTangentArcArc(Id theArc1, Id theArc2);
  Id addPointOnSpline(Id thePoint, Id theSpline, double theParameter = 0.5);
  Id addTangentLineSpline(Id theLine, Id theSpline);
  //! Касание прямой и конца сплайна.
  Id addTangentLineSplineEnd(Id theLine, Id theSpline);
  //! G1-гладкость двух сплайнов в их общей концевой точке.
  Id addSplineG1(Id theFirstSpline, Id theSecondSpline);
  //! G2-гладкость двух сплайнов в их общей концевой точке.
  Id addSplineG2(Id theFirstSpline, Id theSecondSpline);

  //! Строковое имя типа ограничения для OCAF/JSON.
  static QString constraintTypeName(ConstraintType theType);
  //! Является ли ограничение размером (а не геометрической связью).
  static bool isDimensionConstraint(ConstraintType theType);
  //! Следующий свободный id эскиза (для OCAF/JSON).
  Id nextIdValue() const { return myNextId; }

  //! Переместить точку (например, при перетаскивании).
  bool movePoint(Id thePoint, double theX, double theY);

  bool removeConstraint(Id theConstraint);
  //! Найти ограничение по id.
  Constraint* constraint(Id theId);
  const Constraint* constraint(Id theId) const;
  //! Изменить значение размерного ограничения (мм или радианы).
  bool setConstraintValue(Id theId, double theValue);

  // --- Решение -----------------------------------------------------------
  SolveStatus solve(QString* theError = nullptr);
  //! Текущее число степеней свободы после последнего решения (-1 — неизвестно).
  int degreesOfFreedom() const { return myDofs; }

  // --- Доступ ------------------------------------------------------------
  Point* point(Id theId);
  const Point* point(Id theId) const;
  Line* line(Id theId);
  const Line* line(Id theId) const;
  Circle* circle(Id theId);
  const Circle* circle(Id theId) const;
  Arc* arc(Id theId);
  const Arc* arc(Id theId) const;
  //! Радиус дуги по трём точкам (0, если дуга вырождена).
  double arcRadius(Id theId) const;
  Spline* spline(Id theId);
  const Spline* spline(Id theId) const;

  const std::vector<Point>& points() const { return myPoints; }
  const std::vector<Line>& lines() const { return myLines; }
  const std::vector<Circle>& circles() const { return myCircles; }
  const std::vector<Arc>& arcs() const { return myArcs; }
  const std::vector<Spline>& splines() const { return mySplines; }
  const std::vector<Constraint>& constraints() const { return myConstraints; }

  std::size_t geometryCount() const
  {
    return myLines.size() + myCircles.size() + myArcs.size() + mySplines.size();
  }
  bool isEmpty() const
  {
    return myLines.empty() && myCircles.empty() && myArcs.empty() && mySplines.empty();
  }

  // --- Координаты и форма -----------------------------------------------
  gp_Pnt to3d(const gp_Pnt2d& thePoint) const;
  gp_Pnt2d to2d(const gp_Pnt& thePoint) const;
  TopoDS_Shape toShape() const;

  //! Все замкнутые контуры: циклы из линий и отдельные окружности.
  std::vector<Profile> closedProfiles() const;
  //! Построить контур по ключу (для перестроения выдавливания).
  TopoDS_Wire buildProfileWire(const std::string& theKey,
                               QString* theError = nullptr) const;
  //! Построить грань с отверстиями по ключу контура.
  //! Построить грань первого региона профиля (совместимость).
  TopoDS_Face buildProfileFace(const std::string& theKey,
                               QString* theError = nullptr) const;
  //! Построить профиль целиком: грань или compound граней с островами.
  TopoDS_Shape buildProfileShape(const std::string& theKey,
                                 QString* theError = nullptr) const;

  // --- JSON --------------------------------------------------------------
  QJsonObject toJson() const;
  static std::unique_ptr<Sketch> fromJson(const QJsonObject& theJson,
                                          QString* theError = nullptr);

private:
  Id nextId() { return myNextId++; }
  bool isValidPoint(Id theId) const;

  Id myId;
  std::string myName;
  gp_Ax3 myPlane;
  Id myFaceBodyId = InvalidId;
  std::string myFaceName;
  std::string myFaceFallback;
  Id myNextId = 1;
  int myDofs = -1;

  std::vector<Point> myPoints;
  std::vector<Line> myLines;
  std::vector<Circle> myCircles;
  std::vector<Arc> myArcs;
  std::vector<Spline> mySplines;
  std::vector<Constraint> myConstraints;
};

} // namespace occad

#endif // OCCAD_SKETCH_H
