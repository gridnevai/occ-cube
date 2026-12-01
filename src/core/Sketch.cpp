#include "core/Sketch.h"
#include "core/Log.h"
#include "core/SketchPlane.h"

#include <GCS.h>
#include "SplineG2.h"

#include <BRepBuilderAPI_MakeEdge.hxx>
#include <BRepBuilderAPI_MakeFace.hxx>
#include <BRepBuilderAPI_MakeWire.hxx>
#include <BRepClass_FaceClassifier.hxx>
#include <GC_MakeArcOfCircle.hxx>
#include <Geom_BSplineCurve.hxx>
#include <TColStd_Array1OfInteger.hxx>
#include <TColStd_Array1OfReal.hxx>
#include <TColgp_Array1OfPnt.hxx>
#include <BRepGProp.hxx>
#include <GProp_GProps.hxx>
#include <BRep_Builder.hxx>
#include <QJsonArray>
#include <QJsonObject>
#include <Standard_Failure.hxx>
#include <TopExp_Explorer.hxx>
#include <TopoDS.hxx>
#include <TopoDS_Compound.hxx>
#include <TopoDS_Edge.hxx>
#include <gp_Ax2.hxx>
#include <gp_Circ.hxx>
#include <gp_Dir.hxx>
#include <gp_Vec.hxx>

#include <algorithm>
#include <cmath>
#include <functional>
#include <map>
#include <set>
#include <sstream>
#include <optional>
#include <stdexcept>
#include <utility>

namespace occad
{
namespace
{
struct ProfileRegionKey
{
  std::string outerKey;
  std::vector<std::string> holeKeys;
};

std::vector<ProfileRegionKey> parseProfileKey(const std::string& theKey)
{
  std::vector<ProfileRegionKey> aRegions;
  if (theKey.empty())
  {
    return aRegions;
  }

  std::stringstream aRegionStream(theKey);
  std::string aRegionText;
  while (std::getline(aRegionStream, aRegionText, '|'))
  {
    if (aRegionText.empty())
    {
      continue;
    }
    ProfileRegionKey aRegion;
    const std::size_t aSemicolon = aRegionText.find(';');
    aRegion.outerKey = aRegionText.substr(0, aSemicolon);
    if (aSemicolon != std::string::npos)
    {
      std::stringstream aHoleStream(aRegionText.substr(aSemicolon + 1));
      std::string aHoleKey;
      while (std::getline(aHoleStream, aHoleKey, ','))
      {
        if (!aHoleKey.empty())
        {
          aRegion.holeKeys.push_back(aHoleKey);
        }
      }
    }
    if (!aRegion.outerKey.empty())
    {
      aRegions.push_back(std::move(aRegion));
    }
  }
  return aRegions;
}

bool findCommonSplineEnds(const Sketch::Spline& theFirst,
                          const Sketch::Spline& theSecond, int& theFirstEnd,
                          int& theSecondEnd)
{
  if (theFirst.points.size() < 2 || theSecond.points.size() < 2)
  {
    return false;
  }
  const Id aFirstStart = theFirst.points.front();
  const Id aFirstEnd = theFirst.points.back();
  const Id aSecondStart = theSecond.points.front();
  const Id aSecondEnd = theSecond.points.back();

  int aMatches = 0;
  int aFirstEndIndex = 0;
  int aSecondEndIndex = 0;
  const auto match = [&](Id theFirstPoint, Id theSecondPoint, int theFirstIndex,
                         int theSecondIndex)
  {
    if (theFirstPoint == theSecondPoint)
    {
      ++aMatches;
      aFirstEndIndex = theFirstIndex;
      aSecondEndIndex = theSecondIndex;
    }
  };
  match(aFirstStart, aSecondStart, 0, 0);
  match(aFirstStart, aSecondEnd, 0, 1);
  match(aFirstEnd, aSecondStart, 1, 0);
  match(aFirstEnd, aSecondEnd, 1, 1);
  if (aMatches != 1)
  {
    return false;
  }
  theFirstEnd = aFirstEndIndex;
  theSecondEnd = aSecondEndIndex;
  return true;
}

using ConstraintType = Sketch::ConstraintType;

QString constraintToString(ConstraintType theType)
{
  switch (theType)
  {
  case ConstraintType::Coincident: return QStringLiteral("coincident");
  case ConstraintType::Horizontal: return QStringLiteral("horizontal");
  case ConstraintType::Vertical: return QStringLiteral("vertical");
  case ConstraintType::Distance: return QStringLiteral("distance");
  case ConstraintType::Radius: return QStringLiteral("radius");
  case ConstraintType::Diameter: return QStringLiteral("diameter");
  case ConstraintType::Fixed: return QStringLiteral("fixed");
  case ConstraintType::Parallel: return QStringLiteral("parallel");
  case ConstraintType::Perpendicular: return QStringLiteral("perpendicular");
  case ConstraintType::EqualLength: return QStringLiteral("equal_length");
  case ConstraintType::Angle: return QStringLiteral("angle");
  case ConstraintType::PointOnLine: return QStringLiteral("point_on_line");
  case ConstraintType::PointOnCircle: return QStringLiteral("point_on_circle");
  case ConstraintType::TangentLineCircle: return QStringLiteral("tangent_line_circle");
  case ConstraintType::Symmetric: return QStringLiteral("symmetric");
  case ConstraintType::EqualRadius: return QStringLiteral("equal_radius");
  case ConstraintType::PointOnArc: return QStringLiteral("point_on_arc");
  case ConstraintType::TangentLineArc: return QStringLiteral("tangent_line_arc");
  case ConstraintType::TangentArcArc: return QStringLiteral("tangent_arc_arc");
  case ConstraintType::PointOnSpline: return QStringLiteral("point_on_spline");
  case ConstraintType::TangentLineSpline: return QStringLiteral("tangent_line_spline");
  case ConstraintType::TangentLineSplineEnd:
    return QStringLiteral("tangent_line_spline_end");
  case ConstraintType::SplineG1: return QStringLiteral("spline_g1");
  case ConstraintType::SplineG2: return QStringLiteral("spline_g2");
  }
  return QStringLiteral("unknown");
}

std::optional<ConstraintType> constraintFromString(const QString& theText)
{
  if (theText == QStringLiteral("coincident")) return ConstraintType::Coincident;
  if (theText == QStringLiteral("horizontal")) return ConstraintType::Horizontal;
  if (theText == QStringLiteral("vertical")) return ConstraintType::Vertical;
  if (theText == QStringLiteral("distance")) return ConstraintType::Distance;
  if (theText == QStringLiteral("radius")) return ConstraintType::Radius;
  if (theText == QStringLiteral("diameter")) return ConstraintType::Diameter;
  if (theText == QStringLiteral("fixed")) return ConstraintType::Fixed;
  if (theText == QStringLiteral("parallel")) return ConstraintType::Parallel;
  if (theText == QStringLiteral("perpendicular")) return ConstraintType::Perpendicular;
  if (theText == QStringLiteral("equal_length")) return ConstraintType::EqualLength;
  if (theText == QStringLiteral("angle")) return ConstraintType::Angle;
  if (theText == QStringLiteral("point_on_line")) return ConstraintType::PointOnLine;
  if (theText == QStringLiteral("point_on_circle")) return ConstraintType::PointOnCircle;
  if (theText == QStringLiteral("tangent_line_circle")) return ConstraintType::TangentLineCircle;
  if (theText == QStringLiteral("symmetric")) return ConstraintType::Symmetric;
  if (theText == QStringLiteral("equal_radius")) return ConstraintType::EqualRadius;
  if (theText == QStringLiteral("point_on_arc")) return ConstraintType::PointOnArc;
  if (theText == QStringLiteral("tangent_line_arc")) return ConstraintType::TangentLineArc;
  if (theText == QStringLiteral("tangent_arc_arc")) return ConstraintType::TangentArcArc;
  if (theText == QStringLiteral("point_on_spline")) return ConstraintType::PointOnSpline;
  if (theText == QStringLiteral("tangent_line_spline")) return ConstraintType::TangentLineSpline;
  if (theText == QStringLiteral("tangent_line_spline_end"))
    return ConstraintType::TangentLineSplineEnd;
  if (theText == QStringLiteral("spline_g1")) return ConstraintType::SplineG1;
  if (theText == QStringLiteral("spline_g2")) return ConstraintType::SplineG2;
  return std::nullopt;
}

QJsonArray pointToArray(const gp_Pnt& thePoint)
{
  return QJsonArray{thePoint.X(), thePoint.Y(), thePoint.Z()};
}

QJsonArray directionToArray(const gp_Dir& theDirection)
{
  return QJsonArray{theDirection.X(), theDirection.Y(), theDirection.Z()};
}

bool readPointArray(const QJsonValue& theValue, gp_Pnt& thePoint)
{
  const QJsonArray aArray = theValue.toArray();
  if (aArray.size() != 3)
  {
    return false;
  }
  thePoint.SetCoord(aArray.at(0).toDouble(), aArray.at(1).toDouble(), aArray.at(2).toDouble());
  return true;
}

bool readDirArray(const QJsonValue& theValue, gp_Dir& theDirection)
{
  const QJsonArray aArray = theValue.toArray();
  if (aArray.size() != 3)
  {
    return false;
  }
  theDirection.SetCoord(aArray.at(0).toDouble(), aArray.at(1).toDouble(), aArray.at(2).toDouble());
  return true;
}

Handle(Geom_BSplineCurve) buildSplineCurve(const Sketch& theSketch,
                                           const std::vector<Id>& thePoints,
                                           bool& theIsClosed)
{
  theIsClosed = false;
  const int aCount = static_cast<int>(thePoints.size());
  if (aCount < 3)
  {
    return {};
  }

  std::vector<gp_Pnt> aPoles;
  aPoles.reserve(thePoints.size());
  for (const Id aPointId : thePoints)
  {
    const Sketch::Point* aPoint = theSketch.point(aPointId);
    if (!aPoint)
    {
      return {};
    }
    aPoles.push_back(theSketch.to3d(gp_Pnt2d(aPoint->x, aPoint->y)));
  }
  theIsClosed = thePoints.front() == thePoints.back();

  const int aDegree = std::min(3, aCount - 1);
  try
  {
    TColgp_Array1OfPnt aPoleArray(1, aCount);
    TColStd_Array1OfReal aWeightArray(1, aCount);
    for (int i = 0; i < aCount; ++i)
    {
      aPoleArray.SetValue(i + 1, aPoles[static_cast<std::size_t>(i)]);
      aWeightArray.SetValue(i + 1, 1.0);
    }

    const int aDistinctKnots = aCount - aDegree + 1;
    TColStd_Array1OfReal aKnotArray(1, aDistinctKnots);
    TColStd_Array1OfInteger aMultArray(1, aDistinctKnots);
    for (int i = 0; i < aDistinctKnots; ++i)
    {
      aKnotArray.SetValue(i + 1, static_cast<double>(i));
      aMultArray.SetValue(
          i + 1, (i == 0 || i == aDistinctKnots - 1) ? aDegree + 1 : 1);
    }

    return new Geom_BSplineCurve(aPoleArray, aWeightArray, aKnotArray, aMultArray,
                                 aDegree, Standard_False);
  }
  catch (const Standard_Failure&)
  {
    return {};
  }
}
} // namespace

Sketch::Sketch(Id theId, std::string theName, const gp_Ax3& thePlane)
    : myId(theId)
    , myName(std::move(theName))
    , myPlane(thePlane)
{
}

QString Sketch::constraintTypeName(ConstraintType theType)
{
  return constraintToString(theType);
}

bool Sketch::isDimensionConstraint(ConstraintType theType)
{
  return theType == ConstraintType::Distance || theType == ConstraintType::Radius
         || theType == ConstraintType::Diameter || theType == ConstraintType::Angle;
}

bool Sketch::isValidPoint(Id theId) const
{
  return point(theId) != nullptr;
}

void Sketch::bindToFace(Id theBodyId, std::string theName, std::string theFallback)
{
  myFaceBodyId = theBodyId;
  myFaceName = std::move(theName);
  myFaceFallback = std::move(theFallback);
}

void Sketch::clearFaceBinding()
{
  myFaceBodyId = InvalidId;
  myFaceName.clear();
  myFaceFallback.clear();
}

bool Sketch::updatePlaneFromFace(const TopoDS_Face& theFace, QString* theError)
{
  const std::optional<gp_Ax3> aPlane = sketchPlaneFromFace(theFace, theError);
  if (!aPlane)
  {
    return false;
  }

  const bool isChanged =
      myPlane.Location().Distance(aPlane->Location()) > 1.0e-7
      || !myPlane.Direction().IsEqual(aPlane->Direction(), 1.0e-7)
      || !myPlane.XDirection().IsEqual(aPlane->XDirection(), 1.0e-7);
  myPlane = *aPlane;
  return isChanged;
}

Sketch::Point* Sketch::point(Id theId)
{
  for (auto& aPoint : myPoints)
  {
    if (aPoint.id == theId)
    {
      return &aPoint;
    }
  }
  return nullptr;
}

const Sketch::Point* Sketch::point(Id theId) const
{
  for (const auto& aPoint : myPoints)
  {
    if (aPoint.id == theId)
    {
      return &aPoint;
    }
  }
  return nullptr;
}

Sketch::Line* Sketch::line(Id theId)
{
  for (auto& aLine : myLines)
  {
    if (aLine.id == theId)
    {
      return &aLine;
    }
  }
  return nullptr;
}

const Sketch::Line* Sketch::line(Id theId) const
{
  for (const auto& aLine : myLines)
  {
    if (aLine.id == theId)
    {
      return &aLine;
    }
  }
  return nullptr;
}

Sketch::Circle* Sketch::circle(Id theId)
{
  for (auto& aCircle : myCircles)
  {
    if (aCircle.id == theId)
    {
      return &aCircle;
    }
  }
  return nullptr;
}

const Sketch::Circle* Sketch::circle(Id theId) const
{
  for (const auto& aCircle : myCircles)
  {
    if (aCircle.id == theId)
    {
      return &aCircle;
    }
  }
  return nullptr;
}

Sketch::Arc* Sketch::arc(Id theId)
{
  for (auto& anArc : myArcs)
  {
    if (anArc.id == theId)
    {
      return &anArc;
    }
  }
  return nullptr;
}

const Sketch::Arc* Sketch::arc(Id theId) const
{
  for (const auto& anArc : myArcs)
  {
    if (anArc.id == theId)
    {
      return &anArc;
    }
  }
  return nullptr;
}

Sketch::Spline* Sketch::spline(Id theId)
{
  for (auto& aSpline : mySplines)
  {
    if (aSpline.id == theId)
    {
      return &aSpline;
    }
  }
  return nullptr;
}

const Sketch::Spline* Sketch::spline(Id theId) const
{
  for (const auto& aSpline : mySplines)
  {
    if (aSpline.id == theId)
    {
      return &aSpline;
    }
  }
  return nullptr;
}

Id Sketch::addPoint(double theX, double theY)
{
  Point aPoint;
  aPoint.id = nextId();
  aPoint.x = theX;
  aPoint.y = theY;
  myPoints.push_back(aPoint);
  return aPoint.id;
}

Id Sketch::addLine(Id theP1, Id theP2)
{
  if (theP1 == theP2 || !isValidPoint(theP1) || !isValidPoint(theP2))
  {
    return InvalidId;
  }
  const Point* aP1 = point(theP1);
  const Point* aP2 = point(theP2);
  if (std::hypot(aP2->x - aP1->x, aP2->y - aP1->y) <= units::Tolerance)
  {
    return InvalidId;
  }

  Line aLine;
  aLine.id = nextId();
  aLine.p1 = theP1;
  aLine.p2 = theP2;
  myLines.push_back(aLine);
  return aLine.id;
}

Id Sketch::addRectangle(double theX1, double theY1, double theX2, double theY2)
{
  if (std::abs(theX2 - theX1) <= units::Tolerance
      || std::abs(theY2 - theY1) <= units::Tolerance)
  {
    return InvalidId;
  }

  const Id aP1 = addPoint(theX1, theY1);
  const Id aP2 = addPoint(theX2, theY1);
  const Id aP3 = addPoint(theX2, theY2);
  const Id aP4 = addPoint(theX1, theY2);

  const Id aBottom = addLine(aP1, aP2);
  const Id aRight = addLine(aP2, aP3);
  const Id aTop = addLine(aP3, aP4);
  const Id aLeft = addLine(aP4, aP1);

  addHorizontal(aBottom);
  addHorizontal(aTop);
  addVertical(aRight);
  addVertical(aLeft);
  return aBottom;
}

Id Sketch::addCircle(double theCx, double theCy, double theRadius)
{
  if (theRadius <= units::Tolerance)
  {
    return InvalidId;
  }
  return addCircle(addPoint(theCx, theCy), theRadius);
}

Id Sketch::addCircle(Id theCenterPoint, double theRadius)
{
  if (!isValidPoint(theCenterPoint) || theRadius <= units::Tolerance)
  {
    return InvalidId;
  }

  Circle aCircle;
  aCircle.id = nextId();
  aCircle.center = theCenterPoint;
  aCircle.radius = theRadius;
  myCircles.push_back(aCircle);
  return aCircle.id;
}

Id Sketch::addArc(Id theStartPoint, Id theMidPoint, Id theEndPoint)
{
  if (!isValidPoint(theStartPoint) || !isValidPoint(theMidPoint)
      || !isValidPoint(theEndPoint) || theStartPoint == theEndPoint
      || theStartPoint == theMidPoint || theMidPoint == theEndPoint)
  {
    return InvalidId;
  }

  const Point* aStart = point(theStartPoint);
  const Point* aMid = point(theMidPoint);
  const Point* anEnd = point(theEndPoint);
  try
  {
    GC_MakeArcOfCircle aMaker(to3d(gp_Pnt2d(aStart->x, aStart->y)),
                              to3d(gp_Pnt2d(aMid->x, aMid->y)),
                              to3d(gp_Pnt2d(anEnd->x, anEnd->y)));
    if (!aMaker.IsDone())
    {
      return InvalidId;
    }
  }
  catch (const Standard_Failure&)
  {
    return InvalidId;
  }

  Arc anArc;
  anArc.id = nextId();
  anArc.start = theStartPoint;
  anArc.mid = theMidPoint;
  anArc.end = theEndPoint;
  myArcs.push_back(anArc);
  return anArc.id;
}

double Sketch::arcRadius(Id theId) const
{
  const Arc* anArc = arc(theId);
  if (!anArc)
  {
    return 0.0;
  }
  const Point* a = point(anArc->start);
  const Point* b = point(anArc->mid);
  const Point* c = point(anArc->end);
  if (!a || !b || !c)
  {
    return 0.0;
  }
  const double d = 2.0 * (a->x * (b->y - c->y) + b->x * (c->y - a->y)
                          + c->x * (a->y - b->y));
  if (std::abs(d) < 1.0e-12)
  {
    return 0.0;
  }
  const double cx = ((a->x * a->x + a->y * a->y) * (b->y - c->y)
                     + (b->x * b->x + b->y * b->y) * (c->y - a->y)
                     + (c->x * c->x + c->y * c->y) * (a->y - b->y))
                    / d;
  const double cy = ((a->x * a->x + a->y * a->y) * (c->x - b->x)
                     + (b->x * b->x + b->y * b->y) * (a->x - c->x)
                     + (c->x * c->x + c->y * c->y) * (b->x - a->x))
                    / d;
  return std::hypot(a->x - cx, a->y - cy);
}

Id Sketch::addSpline(const std::vector<Id>& thePoints)
{
  if (thePoints.size() < 3)
  {
    return InvalidId;
  }
  for (const Id aPointId : thePoints)
  {
    if (!isValidPoint(aPointId))
    {
      return InvalidId;
    }
  }
  bool isClosed = false;
  if (buildSplineCurve(*this, thePoints, isClosed).IsNull())
  {
    return InvalidId;
  }

  Spline aSpline;
  aSpline.id = nextId();
  aSpline.points = thePoints;
  mySplines.push_back(aSpline);
  return aSpline.id;
}

Id Sketch::addCoincident(Id theP1, Id theP2)
{
  if (theP1 == theP2 || !isValidPoint(theP1) || !isValidPoint(theP2))
  {
    return InvalidId;
  }
  Constraint aConstraint;
  aConstraint.id = nextId();
  aConstraint.type = ConstraintType::Coincident;
  aConstraint.a = theP1;
  aConstraint.b = theP2;
  myConstraints.push_back(aConstraint);
  return aConstraint.id;
}

Id Sketch::addHorizontal(Id theLine)
{
  if (!line(theLine))
  {
    return InvalidId;
  }
  Constraint aConstraint;
  aConstraint.id = nextId();
  aConstraint.type = ConstraintType::Horizontal;
  aConstraint.a = theLine;
  myConstraints.push_back(aConstraint);
  return aConstraint.id;
}

Id Sketch::addVertical(Id theLine)
{
  if (!line(theLine))
  {
    return InvalidId;
  }
  Constraint aConstraint;
  aConstraint.id = nextId();
  aConstraint.type = ConstraintType::Vertical;
  aConstraint.a = theLine;
  myConstraints.push_back(aConstraint);
  return aConstraint.id;
}

Id Sketch::addDistance(Id theP1, Id theP2, double theDistance)
{
  if (theP1 == theP2 || !isValidPoint(theP1) || !isValidPoint(theP2)
      || theDistance <= units::Tolerance)
  {
    return InvalidId;
  }
  Constraint aConstraint;
  aConstraint.id = nextId();
  aConstraint.type = ConstraintType::Distance;
  aConstraint.a = theP1;
  aConstraint.b = theP2;
  aConstraint.value = theDistance;
  myConstraints.push_back(aConstraint);
  return aConstraint.id;
}

Id Sketch::addRadius(Id theCircle, double theRadius)
{
  if ((!circle(theCircle) && !arc(theCircle)) || theRadius <= units::Tolerance)
  {
    return InvalidId;
  }
  Constraint aConstraint;
  aConstraint.id = nextId();
  aConstraint.type = ConstraintType::Radius;
  aConstraint.a = theCircle;
  aConstraint.value = theRadius;
  myConstraints.push_back(aConstraint);
  return aConstraint.id;
}

Id Sketch::addDiameter(Id theCircle, double theDiameter)
{
  if ((!circle(theCircle) && !arc(theCircle)) || theDiameter <= units::Tolerance)
  {
    return InvalidId;
  }
  Constraint aConstraint;
  aConstraint.id = nextId();
  aConstraint.type = ConstraintType::Diameter;
  aConstraint.a = theCircle;
  aConstraint.value = theDiameter;
  myConstraints.push_back(aConstraint);
  return aConstraint.id;
}

Id Sketch::addParallel(Id theLine1, Id theLine2)
{
  if (theLine1 == theLine2 || !line(theLine1) || !line(theLine2))
  {
    return InvalidId;
  }
  Constraint aConstraint;
  aConstraint.id = nextId();
  aConstraint.type = ConstraintType::Parallel;
  aConstraint.a = theLine1;
  aConstraint.b = theLine2;
  myConstraints.push_back(aConstraint);
  return aConstraint.id;
}

Id Sketch::addPerpendicular(Id theLine1, Id theLine2)
{
  if (theLine1 == theLine2 || !line(theLine1) || !line(theLine2))
  {
    return InvalidId;
  }
  Constraint aConstraint;
  aConstraint.id = nextId();
  aConstraint.type = ConstraintType::Perpendicular;
  aConstraint.a = theLine1;
  aConstraint.b = theLine2;
  myConstraints.push_back(aConstraint);
  return aConstraint.id;
}

Id Sketch::addEqualLength(Id theLine1, Id theLine2)
{
  if (theLine1 == theLine2 || !line(theLine1) || !line(theLine2))
  {
    return InvalidId;
  }
  Constraint aConstraint;
  aConstraint.id = nextId();
  aConstraint.type = ConstraintType::EqualLength;
  aConstraint.a = theLine1;
  aConstraint.b = theLine2;
  myConstraints.push_back(aConstraint);
  return aConstraint.id;
}

Id Sketch::addAngle(Id theLine1, Id theLine2, double theDegrees)
{
  if (theLine1 == theLine2 || !line(theLine1) || !line(theLine2)
      || theDegrees <= 0.0 || theDegrees >= 360.0)
  {
    return InvalidId;
  }
  Constraint aConstraint;
  aConstraint.id = nextId();
  aConstraint.type = ConstraintType::Angle;
  aConstraint.a = theLine1;
  aConstraint.b = theLine2;
  aConstraint.value = theDegrees * 3.14159265358979323846 / 180.0;
  myConstraints.push_back(aConstraint);
  return aConstraint.id;
}

Id Sketch::addPointOnLine(Id thePoint, Id theLine)
{
  if (!isValidPoint(thePoint) || !line(theLine))
  {
    return InvalidId;
  }
  Constraint aConstraint;
  aConstraint.id = nextId();
  aConstraint.type = ConstraintType::PointOnLine;
  aConstraint.a = thePoint;
  aConstraint.b = theLine;
  myConstraints.push_back(aConstraint);
  return aConstraint.id;
}

Id Sketch::addPointOnCircle(Id thePoint, Id theCircle)
{
  if (!isValidPoint(thePoint) || !circle(theCircle))
  {
    return InvalidId;
  }
  Constraint aConstraint;
  aConstraint.id = nextId();
  aConstraint.type = ConstraintType::PointOnCircle;
  aConstraint.a = thePoint;
  aConstraint.b = theCircle;
  myConstraints.push_back(aConstraint);
  return aConstraint.id;
}

Id Sketch::addTangentLineCircle(Id theLine, Id theCircle)
{
  if (!line(theLine) || !circle(theCircle))
  {
    return InvalidId;
  }
  Constraint aConstraint;
  aConstraint.id = nextId();
  aConstraint.type = ConstraintType::TangentLineCircle;
  aConstraint.a = theLine;
  aConstraint.b = theCircle;
  myConstraints.push_back(aConstraint);
  return aConstraint.id;
}

Id Sketch::addSymmetric(Id thePoint1, Id thePoint2, Id theLine)
{
  if (thePoint1 == thePoint2 || !isValidPoint(thePoint1) || !isValidPoint(thePoint2)
      || !line(theLine))
  {
    return InvalidId;
  }
  Constraint aConstraint;
  aConstraint.id = nextId();
  aConstraint.type = ConstraintType::Symmetric;
  aConstraint.a = thePoint1;
  aConstraint.b = thePoint2;
  aConstraint.c = theLine;
  myConstraints.push_back(aConstraint);
  return aConstraint.id;
}

Id Sketch::addEqualRadius(Id theCircle1, Id theCircle2)
{
  const bool isRound1 = circle(theCircle1) != nullptr || arc(theCircle1) != nullptr;
  const bool isRound2 = circle(theCircle2) != nullptr || arc(theCircle2) != nullptr;
  if (theCircle1 == theCircle2 || !isRound1 || !isRound2)
  {
    return InvalidId;
  }
  Constraint aConstraint;
  aConstraint.id = nextId();
  aConstraint.type = ConstraintType::EqualRadius;
  aConstraint.a = theCircle1;
  aConstraint.b = theCircle2;
  myConstraints.push_back(aConstraint);
  return aConstraint.id;
}

Id Sketch::addPointOnArc(Id thePoint, Id theArc)
{
  if (!isValidPoint(thePoint) || !arc(theArc))
  {
    return InvalidId;
  }
  Constraint aConstraint;
  aConstraint.id = nextId();
  aConstraint.type = ConstraintType::PointOnArc;
  aConstraint.a = thePoint;
  aConstraint.b = theArc;
  myConstraints.push_back(aConstraint);
  return aConstraint.id;
}

Id Sketch::addTangentLineArc(Id theLine, Id theArc)
{
  if (!line(theLine) || !arc(theArc))
  {
    return InvalidId;
  }
  Constraint aConstraint;
  aConstraint.id = nextId();
  aConstraint.type = ConstraintType::TangentLineArc;
  aConstraint.a = theLine;
  aConstraint.b = theArc;
  myConstraints.push_back(aConstraint);
  return aConstraint.id;
}

Id Sketch::addTangentArcArc(Id theArc1, Id theArc2)
{
  if (theArc1 == theArc2 || !arc(theArc1) || !arc(theArc2))
  {
    return InvalidId;
  }
  Constraint aConstraint;
  aConstraint.id = nextId();
  aConstraint.type = ConstraintType::TangentArcArc;
  aConstraint.a = theArc1;
  aConstraint.b = theArc2;
  myConstraints.push_back(aConstraint);
  return aConstraint.id;
}

Id Sketch::addPointOnSpline(Id thePoint, Id theSpline, double theParameter)
{
  if (!isValidPoint(thePoint) || !spline(theSpline))
  {
    return InvalidId;
  }
  Constraint aConstraint;
  aConstraint.id = nextId();
  aConstraint.type = ConstraintType::PointOnSpline;
  aConstraint.a = thePoint;
  aConstraint.b = theSpline;
  aConstraint.value = theParameter;
  myConstraints.push_back(aConstraint);
  return aConstraint.id;
}

Id Sketch::addTangentLineSpline(Id theLine, Id theSpline)
{
  if (!line(theLine) || !spline(theSpline))
  {
    return InvalidId;
  }
  Constraint aConstraint;
  aConstraint.id = nextId();
  aConstraint.type = ConstraintType::TangentLineSpline;
  aConstraint.a = theLine;
  aConstraint.b = theSpline;
  myConstraints.push_back(aConstraint);
  return aConstraint.id;
}

Id Sketch::addTangentLineSplineEnd(Id theLine, Id theSpline)
{
  if (!line(theLine) || !spline(theSpline))
  {
    return InvalidId;
  }
  Constraint aConstraint;
  aConstraint.id = nextId();
  aConstraint.type = ConstraintType::TangentLineSplineEnd;
  aConstraint.a = theLine;
  aConstraint.b = theSpline;
  myConstraints.push_back(aConstraint);
  return aConstraint.id;
}

Id Sketch::addSplineG1(Id theFirstSpline, Id theSecondSpline)
{
  const Spline* aFirst = spline(theFirstSpline);
  const Spline* aSecond = spline(theSecondSpline);
  if (!aFirst || !aSecond || theFirstSpline == theSecondSpline)
  {
    return InvalidId;
  }
  int aFirstEnd = 0;
  int aSecondEnd = 0;
  if (!findCommonSplineEnds(*aFirst, *aSecond, aFirstEnd, aSecondEnd))
  {
    return InvalidId;
  }

  Constraint aConstraint;
  aConstraint.id = nextId();
  aConstraint.type = ConstraintType::SplineG1;
  aConstraint.a = theFirstSpline;
  aConstraint.b = theSecondSpline;
  aConstraint.value = static_cast<double>(aFirstEnd * 2 + aSecondEnd);
  myConstraints.push_back(aConstraint);
  return aConstraint.id;
}

Id Sketch::addSplineG2(Id theFirstSpline, Id theSecondSpline)
{
  const Spline* aFirst = spline(theFirstSpline);
  const Spline* aSecond = spline(theSecondSpline);
  if (!aFirst || !aSecond || theFirstSpline == theSecondSpline)
  {
    return InvalidId;
  }
  int aFirstEnd = 0;
  int aSecondEnd = 0;
  if (!findCommonSplineEnds(*aFirst, *aSecond, aFirstEnd, aSecondEnd))
  {
    return InvalidId;
  }

  Constraint aConstraint;
  aConstraint.id = nextId();
  aConstraint.type = ConstraintType::SplineG2;
  aConstraint.a = theFirstSpline;
  aConstraint.b = theSecondSpline;
  aConstraint.value = static_cast<double>(aFirstEnd * 2 + aSecondEnd);
  myConstraints.push_back(aConstraint);
  return aConstraint.id;
}

Id Sketch::addFixed(Id thePoint)
{
  Point* aPoint = point(thePoint);
  if (!aPoint)
  {
    return InvalidId;
  }
  aPoint->fixed = true;

  Constraint aConstraint;
  aConstraint.id = nextId();
  aConstraint.type = ConstraintType::Fixed;
  aConstraint.a = thePoint;
  myConstraints.push_back(aConstraint);
  return aConstraint.id;
}

bool Sketch::movePoint(Id thePoint, double theX, double theY)
{
  Point* aPoint = point(thePoint);
  if (!aPoint)
  {
    return false;
  }
  aPoint->x = theX;
  aPoint->y = theY;
  return true;
}

Sketch::Constraint* Sketch::constraint(Id theId)
{
  for (Constraint& aConstraint : myConstraints)
  {
    if (aConstraint.id == theId)
    {
      return &aConstraint;
    }
  }
  return nullptr;
}

const Sketch::Constraint* Sketch::constraint(Id theId) const
{
  for (const Constraint& aConstraint : myConstraints)
  {
    if (aConstraint.id == theId)
    {
      return &aConstraint;
    }
  }
  return nullptr;
}

bool Sketch::setConstraintValue(Id theId, double theValue)
{
  Constraint* aConstraint = constraint(theId);
  if (!aConstraint || !isDimensionConstraint(aConstraint->type))
  {
    return false;
  }
  if (aConstraint->type == ConstraintType::Angle)
  {
    if (theValue <= 0.0 || theValue >= 2.0 * 3.14159265358979323846)
    {
      return false;
    }
  }
  else if (theValue <= units::Tolerance)
  {
    return false;
  }
  aConstraint->value = theValue;
  return true;
}

bool Sketch::removeConstraint(Id theConstraint)
{
  for (auto anIt = myConstraints.begin(); anIt != myConstraints.end(); ++anIt)
  {
    if (anIt->id != theConstraint)
    {
      continue;
    }
    if (anIt->type == ConstraintType::Fixed)
    {
      if (Point* aPoint = point(anIt->a))
      {
        aPoint->fixed = false;
      }
    }
    myConstraints.erase(anIt);
    return true;
  }
  return false;
}

Sketch::SolveStatus Sketch::solve(QString* theError)
{
  myDofs = -1;

  if (myConstraints.empty())
  {
    myDofs = 0;
    for (const auto& aPoint : myPoints)
    {
      myDofs += aPoint.fixed ? 0 : 2;
    }
    myDofs += static_cast<int>(myCircles.size());
    return SolveStatus::Success;
  }

  bool hasDrivingConstraint = false;
  for (const auto& aConstraint : myConstraints)
  {
    if (aConstraint.type != ConstraintType::Fixed)
    {
      hasDrivingConstraint = true;
      break;
    }
  }
  if (!hasDrivingConstraint)
  {
    myDofs = 0;
    return SolveStatus::Success;
  }

  try
  {
    GCS::System aSystem;

    std::map<Id, GCS::Point> aPoints;
    for (auto& aPoint : myPoints)
    {
      aPoints[aPoint.id] = GCS::Point(&aPoint.x, &aPoint.y);
    }

    std::map<Id, GCS::Line> aLines;
    for (const auto& aLine : myLines)
    {
      const auto anIt1 = aPoints.find(aLine.p1);
      const auto anIt2 = aPoints.find(aLine.p2);
      if (anIt1 == aPoints.end() || anIt2 == aPoints.end())
      {
        if (theError)
        {
          *theError = QStringLiteral("Линия ссылается на несуществующую точку");
        }
        return SolveStatus::Failed;
      }
      GCS::Line aGcsLine;
      aGcsLine.p1 = anIt1->second;
      aGcsLine.p2 = anIt2->second;
      aLines[aLine.id] = aGcsLine;
    }

    std::map<Id, GCS::Circle> aCircles;
    for (auto& aCircle : myCircles)
    {
      const auto anIt = aPoints.find(aCircle.center);
      if (anIt == aPoints.end())
      {
        if (theError)
        {
          *theError = QStringLiteral("Окружность ссылается на несуществующий центр");
        }
        return SolveStatus::Failed;
      }
      GCS::Circle aGcsCircle;
      aGcsCircle.center = anIt->second;
      aGcsCircle.rad = &aCircle.radius;
      aCircles[aCircle.id] = aGcsCircle;
    }

    struct ArcSolver
    {
      double cx = 0.0;
      double cy = 0.0;
      double radius = 0.0;
      double startAngle = 0.0;
      double endAngle = 0.0;
      GCS::Arc arc;
    };
    std::map<Id, ArcSolver> aArcSolvers;
    for (const auto& anArc : myArcs)
    {
      const Point* aStart = point(anArc.start);
      const Point* aMid = point(anArc.mid);
      const Point* anEnd = point(anArc.end);
      if (!aStart || !aMid || !anEnd)
      {
        continue;
      }
      const double aD = 2.0 * (aStart->x * (aMid->y - anEnd->y)
                               + aMid->x * (anEnd->y - aStart->y)
                               + anEnd->x * (aStart->y - aMid->y));
      if (std::abs(aD) < 1.0e-9)
      {
        continue;
      }
      ArcSolver& aData = aArcSolvers[anArc.id];
      aData.cx = ((aStart->x * aStart->x + aStart->y * aStart->y)
                      * (aMid->y - anEnd->y)
                  + (aMid->x * aMid->x + aMid->y * aMid->y)
                        * (anEnd->y - aStart->y)
                  + (anEnd->x * anEnd->x + anEnd->y * anEnd->y)
                        * (aStart->y - aMid->y))
                 / aD;
      aData.cy = ((aStart->x * aStart->x + aStart->y * aStart->y)
                      * (anEnd->x - aMid->x)
                  + (aMid->x * aMid->x + aMid->y * aMid->y)
                        * (aStart->x - anEnd->x)
                  + (anEnd->x * anEnd->x + anEnd->y * anEnd->y)
                        * (aMid->x - aStart->x))
                 / aD;
      aData.radius = std::hypot(aStart->x - aData.cx, aStart->y - aData.cy);
      if (aData.radius <= units::Tolerance)
      {
        aArcSolvers.erase(anArc.id);
        continue;
      }
      aData.startAngle = std::atan2(aStart->y - aData.cy, aStart->x - aData.cx);
      aData.endAngle = std::atan2(anEnd->y - aData.cy, anEnd->x - aData.cx);
      aData.arc.center = GCS::Point(&aData.cx, &aData.cy);
      aData.arc.rad = &aData.radius;
      aData.arc.startAngle = &aData.startAngle;
      aData.arc.endAngle = &aData.endAngle;
      aData.arc.start = aPoints[anArc.start];
      aData.arc.end = aPoints[anArc.end];

      aSystem.addConstraintArcRules(aData.arc, 0);
      const auto aMidIt = aPoints.find(anArc.mid);
      if (aMidIt != aPoints.end())
      {
        aSystem.addConstraintPointOnArc(aMidIt->second, aData.arc, 0);
      }
    }

    struct SplineSolver
    {
      std::vector<double> weights;
      std::vector<double> knotValues;
      std::vector<int> mult;
      GCS::VEC_P poles;
      GCS::VEC_pD weightPtrs;
      GCS::VEC_pD knotPtrs;
      GCS::BSpline spline;
    };
    std::map<Id, SplineSolver> aSplineSolvers;
    for (const auto& aSpline : mySplines)
    {
      const int aCount = static_cast<int>(aSpline.points.size());
      if (aCount < 3)
      {
        continue;
      }
      SplineSolver& aData = aSplineSolvers[aSpline.id];
      const int aDegree = std::min(3, aCount - 1);
      aData.weights.assign(static_cast<std::size_t>(aCount), 1.0);
      aData.weightPtrs.reserve(static_cast<std::size_t>(aCount));
      bool aValid = true;
      for (int i = 0; i < aCount; ++i)
      {
        aData.weightPtrs.push_back(&aData.weights[static_cast<std::size_t>(i)]);
        const auto anIt = aPoints.find(aSpline.points[static_cast<std::size_t>(i)]);
        if (anIt == aPoints.end())
        {
          aValid = false;
          break;
        }
        aData.poles.push_back(anIt->second);
      }
      if (!aValid || aData.poles.size() != static_cast<std::size_t>(aCount))
      {
        aSplineSolvers.erase(aSpline.id);
        continue;
      }

      const int aDistinctKnots = aCount - aDegree + 1;
      aData.knotValues.resize(static_cast<std::size_t>(aDistinctKnots));
      aData.mult.resize(static_cast<std::size_t>(aDistinctKnots));
      aData.knotPtrs.reserve(static_cast<std::size_t>(aDistinctKnots));
      for (int i = 0; i < aDistinctKnots; ++i)
      {
        aData.knotValues[static_cast<std::size_t>(i)] = static_cast<double>(i);
        aData.mult[static_cast<std::size_t>(i)] =
            (i == 0 || i == aDistinctKnots - 1) ? aDegree + 1 : 1;
        aData.knotPtrs.push_back(&aData.knotValues[static_cast<std::size_t>(i)]);
      }

      aData.spline.poles = aData.poles;
      aData.spline.weights = aData.weightPtrs;
      aData.spline.knots = aData.knotPtrs;
      aData.spline.mult = aData.mult;
      aData.spline.degree = aDegree;
      aData.spline.periodic = false;
      aData.spline.start = aData.poles.front();
      aData.spline.end = aData.poles.back();
      aData.spline.setupFlattenedKnots();
    }

    std::vector<double*> aParameters;
    for (auto& aPoint : myPoints)
    {
      if (!aPoint.fixed)
      {
        aParameters.push_back(&aPoint.x);
        aParameters.push_back(&aPoint.y);
      }
    }
    for (auto& aCircle : myCircles)
    {
      aParameters.push_back(&aCircle.radius);
    }
    for (auto& [anArcId, aData] : aArcSolvers)
    {
      (void)anArcId;
      aParameters.push_back(&aData.cx);
      aParameters.push_back(&aData.cy);
      aParameters.push_back(&aData.radius);
      aParameters.push_back(&aData.startAngle);
      aParameters.push_back(&aData.endAngle);
    }
    for (const auto& aConstraint : myConstraints)
    {
      if (aConstraint.type == ConstraintType::PointOnSpline)
      {
        aParameters.push_back(const_cast<double*>(&aConstraint.value));
      }
    }
    if (aParameters.empty())
    {
      myDofs = 0;
      return SolveStatus::Success;
    }

    for (const auto& aConstraint : myConstraints)
    {
      const int aTag = static_cast<int>(aConstraint.id);
      switch (aConstraint.type)
      {
      case ConstraintType::Coincident:
      {
        const auto anIt1 = aPoints.find(aConstraint.a);
        const auto anIt2 = aPoints.find(aConstraint.b);
        if (anIt1 == aPoints.end() || anIt2 == aPoints.end())
        {
          continue;
        }
        aSystem.addConstraintP2PCoincident(anIt1->second, anIt2->second, aTag);
        break;
      }
      case ConstraintType::Horizontal:
      {
        const auto anIt = aLines.find(aConstraint.a);
        if (anIt != aLines.end())
        {
          aSystem.addConstraintHorizontal(anIt->second, aTag);
        }
        break;
      }
      case ConstraintType::Vertical:
      {
        const auto anIt = aLines.find(aConstraint.a);
        if (anIt != aLines.end())
        {
          aSystem.addConstraintVertical(anIt->second, aTag);
        }
        break;
      }
      case ConstraintType::Distance:
      {
        const auto anIt1 = aPoints.find(aConstraint.a);
        const auto anIt2 = aPoints.find(aConstraint.b);
        if (anIt1 == aPoints.end() || anIt2 == aPoints.end())
        {
          continue;
        }
        aSystem.addConstraintP2PDistance(anIt1->second, anIt2->second,
                                         const_cast<double*>(&aConstraint.value), aTag);
        break;
      }
      case ConstraintType::Radius:
      {
        const auto anIt = aCircles.find(aConstraint.a);
        if (anIt != aCircles.end())
        {
          aSystem.addConstraintCircleRadius(anIt->second,
                                            const_cast<double*>(&aConstraint.value), aTag);
        }
        else
        {
          const auto anArcIt = aArcSolvers.find(aConstraint.a);
          if (anArcIt != aArcSolvers.end())
          {
            aSystem.addConstraintArcRadius(anArcIt->second.arc,
                                           const_cast<double*>(&aConstraint.value), aTag);
          }
        }
        break;
      }
      case ConstraintType::Diameter:
      {
        const auto anIt = aCircles.find(aConstraint.a);
        if (anIt != aCircles.end())
        {
          aSystem.addConstraintCircleDiameter(anIt->second,
                                              const_cast<double*>(&aConstraint.value), aTag);
        }
        else
        {
          const auto anArcIt = aArcSolvers.find(aConstraint.a);
          if (anArcIt != aArcSolvers.end())
          {
            aSystem.addConstraintArcDiameter(anArcIt->second.arc,
                                             const_cast<double*>(&aConstraint.value), aTag);
          }
        }
        break;
      }
      case ConstraintType::Parallel:
      {
        const auto anIt1 = aLines.find(aConstraint.a);
        const auto anIt2 = aLines.find(aConstraint.b);
        if (anIt1 != aLines.end() && anIt2 != aLines.end())
        {
          aSystem.addConstraintParallel(anIt1->second, anIt2->second, aTag);
        }
        break;
      }
      case ConstraintType::Perpendicular:
      {
        const auto anIt1 = aLines.find(aConstraint.a);
        const auto anIt2 = aLines.find(aConstraint.b);
        if (anIt1 != aLines.end() && anIt2 != aLines.end())
        {
          aSystem.addConstraintPerpendicular(anIt1->second, anIt2->second, aTag);
        }
        break;
      }
      case ConstraintType::EqualLength:
      {
        const auto anIt1 = aLines.find(aConstraint.a);
        const auto anIt2 = aLines.find(aConstraint.b);
        if (anIt1 != aLines.end() && anIt2 != aLines.end())
        {
          aSystem.addConstraintEqualLength(anIt1->second, anIt2->second, aTag);
        }
        break;
      }
      case ConstraintType::Angle:
      {
        const auto anIt1 = aLines.find(aConstraint.a);
        const auto anIt2 = aLines.find(aConstraint.b);
        if (anIt1 != aLines.end() && anIt2 != aLines.end())
        {
          aSystem.addConstraintL2LAngle(anIt1->second, anIt2->second,
                                        const_cast<double*>(&aConstraint.value), aTag);
        }
        break;
      }
      case ConstraintType::PointOnLine:
      {
        const auto anIt1 = aPoints.find(aConstraint.a);
        const auto anIt2 = aLines.find(aConstraint.b);
        if (anIt1 != aPoints.end() && anIt2 != aLines.end())
        {
          aSystem.addConstraintPointOnLine(anIt1->second, anIt2->second, aTag);
        }
        break;
      }
      case ConstraintType::PointOnCircle:
      {
        const auto anIt1 = aPoints.find(aConstraint.a);
        const auto anIt2 = aCircles.find(aConstraint.b);
        if (anIt1 != aPoints.end() && anIt2 != aCircles.end())
        {
          aSystem.addConstraintPointOnCircle(anIt1->second, anIt2->second, aTag);
        }
        break;
      }
      case ConstraintType::TangentLineCircle:
      {
        const auto anIt1 = aLines.find(aConstraint.a);
        const auto anIt2 = aCircles.find(aConstraint.b);
        const Line* aLine = line(aConstraint.a);
        const Circle* aCircle = circle(aConstraint.b);
        if (anIt1 != aLines.end() && anIt2 != aCircles.end() && aLine && aCircle)
        {
          const Point* aP1 = point(aLine->p1);
          const Point* aP2 = point(aLine->p2);
          const Point* aCenter = point(aCircle->center);
          if (aP1 && aP2 && aCenter)
          {
            const double aCross = (aP2->x - aP1->x) * (aCenter->y - aP1->y)
                                  - (aP2->y - aP1->y) * (aCenter->x - aP1->x);
            aSystem.addConstraintTangent(anIt1->second, anIt2->second, aCross >= 0.0,
                                         aTag);
          }
        }
        break;
      }
      case ConstraintType::Symmetric:
      {
        const auto anIt1 = aPoints.find(aConstraint.a);
        const auto anIt2 = aPoints.find(aConstraint.b);
        const auto anIt3 = aLines.find(aConstraint.c);
        if (anIt1 != aPoints.end() && anIt2 != aPoints.end() && anIt3 != aLines.end())
        {
          aSystem.addConstraintP2PSymmetric(anIt1->second, anIt2->second, anIt3->second,
                                            aTag);
        }
        break;
      }
      case ConstraintType::EqualRadius:
      {
        const auto aCircle1 = aCircles.find(aConstraint.a);
        const auto aCircle2 = aCircles.find(aConstraint.b);
        const auto anArc1 = aArcSolvers.find(aConstraint.a);
        const auto anArc2 = aArcSolvers.find(aConstraint.b);
        if (aCircle1 != aCircles.end() && aCircle2 != aCircles.end())
        {
          aSystem.addConstraintEqualRadius(aCircle1->second, aCircle2->second, aTag);
        }
        else if (anArc1 != aArcSolvers.end() && anArc2 != aArcSolvers.end())
        {
          aSystem.addConstraintEqualRadius(anArc1->second.arc, anArc2->second.arc, aTag);
        }
        else if (aCircle1 != aCircles.end() && anArc2 != aArcSolvers.end())
        {
          aSystem.addConstraintEqualRadius(aCircle1->second, anArc2->second.arc, aTag);
        }
        else if (aCircle2 != aCircles.end() && anArc1 != aArcSolvers.end())
        {
          aSystem.addConstraintEqualRadius(aCircle2->second, anArc1->second.arc, aTag);
        }
        break;
      }
      case ConstraintType::PointOnArc:
      {
        const auto anIt1 = aPoints.find(aConstraint.a);
        const auto anIt2 = aArcSolvers.find(aConstraint.b);
        if (anIt1 != aPoints.end() && anIt2 != aArcSolvers.end())
        {
          aSystem.addConstraintPointOnArc(anIt1->second, anIt2->second.arc, aTag);
        }
        break;
      }
      case ConstraintType::TangentLineArc:
      {
        const auto anIt1 = aLines.find(aConstraint.a);
        const auto anIt2 = aArcSolvers.find(aConstraint.b);
        const Line* aLine = line(aConstraint.a);
        if (anIt1 != aLines.end() && anIt2 != aArcSolvers.end() && aLine)
        {
          const Point* aP1 = point(aLine->p1);
          const Point* aP2 = point(aLine->p2);
          if (aP1 && aP2)
          {
            const double aCross =
                (aP2->x - aP1->x) * (anIt2->second.cy - aP1->y)
                - (aP2->y - aP1->y) * (anIt2->second.cx - aP1->x);
            aSystem.addConstraintTangent(anIt1->second, anIt2->second.arc,
                                         aCross >= 0.0, aTag);
          }
        }
        break;
      }
      case ConstraintType::TangentArcArc:
      {
        const auto anIt1 = aArcSolvers.find(aConstraint.a);
        const auto anIt2 = aArcSolvers.find(aConstraint.b);
        if (anIt1 != aArcSolvers.end() && anIt2 != aArcSolvers.end())
        {
          aSystem.addConstraintTangent(anIt1->second.arc, anIt2->second.arc, aTag);
        }
        break;
      }
      case ConstraintType::PointOnSpline:
      {
        const auto anIt1 = aPoints.find(aConstraint.a);
        const auto anIt2 = aSplineSolvers.find(aConstraint.b);
        if (anIt1 != aPoints.end() && anIt2 != aSplineSolvers.end())
        {
          aSystem.addConstraintPointOnBSpline(anIt1->second, anIt2->second.spline,
                                              const_cast<double*>(&aConstraint.value), aTag);
        }
        break;
      }
      case ConstraintType::TangentLineSpline:
      case ConstraintType::TangentLineSplineEnd:
      {
        const auto anIt1 = aLines.find(aConstraint.a);
        const auto anIt2 = aSplineSolvers.find(aConstraint.b);
        if (anIt1 != aLines.end() && anIt2 != aSplineSolvers.end()
            && anIt2->second.poles.size() >= 2)
        {
          const bool isEnd = aConstraint.type == ConstraintType::TangentLineSplineEnd;
          GCS::Line aTangentLine;
          const std::size_t aCount = anIt2->second.poles.size();
          aTangentLine.p1 = anIt2->second.poles[isEnd ? aCount - 2 : 0];
          aTangentLine.p2 = anIt2->second.poles[isEnd ? aCount - 1 : 1];
          aSystem.addConstraintParallel(anIt1->second, aTangentLine, aTag);
        }
        break;
      }
      case ConstraintType::SplineG1:
      case ConstraintType::SplineG2:
      {
        const auto anIt1 = aSplineSolvers.find(aConstraint.a);
        const auto anIt2 = aSplineSolvers.find(aConstraint.b);
        if (anIt1 == aSplineSolvers.end() || anIt2 == aSplineSolvers.end()
            || anIt1->second.poles.size() < 2 || anIt2->second.poles.size() < 2)
        {
          break;
        }

        const int aCode = static_cast<int>(std::lround(aConstraint.value));
        const int aFirstEnd = aCode / 2;
        const int aSecondEnd = aCode % 2;
        const auto makeEndLine = [](const SplineSolver& theSolver, int theEnd)
        {
          GCS::Line aLine;
          const std::size_t aCount = theSolver.poles.size();
          aLine.p1 = theSolver.poles[theEnd == 0 ? 0 : aCount - 2];
          aLine.p2 = theSolver.poles[theEnd == 0 ? 1 : aCount - 1];
          return aLine;
        };

        GCS::Line aFirstLine = makeEndLine(anIt1->second, aFirstEnd);
        GCS::Line aSecondLine = makeEndLine(anIt2->second, aSecondEnd);
        aSystem.addConstraintParallel(aFirstLine, aSecondLine, aTag);

        if (aConstraint.type == ConstraintType::SplineG2)
        {
          auto* aCurvature = new GCS::ConstraintEqualCurvatureAtBSplineEnds(
              anIt1->second.spline, aFirstEnd != 0, anIt2->second.spline,
              aSecondEnd != 0);
          aCurvature->setTag(aTag);
          aSystem.addConstraint(aCurvature);
        }
        break;
      }
      case ConstraintType::Fixed:
        break; // зафиксированные точки просто не входят в список неизвестных
      }
    }

    const GCS::SolveStatus aStatus = aSystem.solve(aParameters);
    myDofs = aSystem.dofsNumber();

    if (aStatus == GCS::SolveStatus::Success || aStatus == GCS::SolveStatus::Converged)
    {
      aSystem.applySolution();
      return aStatus == GCS::SolveStatus::Success ? SolveStatus::Success
                                                  : SolveStatus::Converged;
    }

    if (theError)
    {
      *theError = QStringLiteral("Солвер не нашёл решения: проверьте ограничения");
    }
    return SolveStatus::Failed;
  }
  catch (const Standard_Failure& theFailure)
  {
    if (theError)
    {
      *theError = QString::fromUtf8(theFailure.GetMessageString());
    }
    return SolveStatus::Failed;
  }
  catch (const std::exception& theFailure)
  {
    if (theError)
    {
      *theError = QString::fromUtf8(theFailure.what());
    }
    return SolveStatus::Failed;
  }
}

gp_Pnt Sketch::to3d(const gp_Pnt2d& thePoint) const
{
  const gp_Pnt anOrigin = myPlane.Location();
  const gp_Vec aWx(myPlane.XDirection());
  const gp_Vec aWy(myPlane.YDirection());
  const gp_Vec anOffset = aWx * thePoint.X() + aWy * thePoint.Y();
  return anOrigin.Translated(anOffset);
}

gp_Pnt2d Sketch::to2d(const gp_Pnt& thePoint) const
{
  const gp_Vec aRelative(myPlane.Location(), thePoint);
  return gp_Pnt2d(aRelative.Dot(gp_Vec(myPlane.XDirection())),
                  aRelative.Dot(gp_Vec(myPlane.YDirection())));
}

TopoDS_Shape Sketch::toShape() const
{
  TopoDS_Compound aCompound;
  BRep_Builder aBuilder;
  aBuilder.MakeCompound(aCompound);

  for (const auto& aLine : myLines)
  {
    const Point* aP1 = point(aLine.p1);
    const Point* aP2 = point(aLine.p2);
    if (!aP1 || !aP2)
    {
      continue;
    }
    if (std::hypot(aP2->x - aP1->x, aP2->y - aP1->y) <= units::Tolerance)
    {
      continue;
    }
    try
    {
      const gp_Pnt aStart = to3d(gp_Pnt2d(aP1->x, aP1->y));
      const gp_Pnt anEnd = to3d(gp_Pnt2d(aP2->x, aP2->y));
      TopoDS_Edge aLineEdge = BRepBuilderAPI_MakeEdge(aStart, anEnd).Edge();
      aBuilder.Add(aCompound, aLineEdge);
    }
    catch (const Standard_Failure&)
    {
      continue;
    }
  }

  for (const auto& aCircle : myCircles)
  {
    const Point* aCenter = point(aCircle.center);
    if (!aCenter)
    {
      continue;
    }
    const gp_Pnt aCenter3d = to3d(gp_Pnt2d(aCenter->x, aCenter->y));
    if (aCircle.radius <= units::Tolerance)
    {
      continue;
    }
    try
    {
      const gp_Ax2 anAxes(aCenter3d, myPlane.Direction(), myPlane.XDirection());
      TopoDS_Edge aCircleEdge = BRepBuilderAPI_MakeEdge(gp_Circ(anAxes, aCircle.radius)).Edge();
      aBuilder.Add(aCompound, aCircleEdge);
    }
    catch (const Standard_Failure&)
    {
      continue;
    }
  }

  for (const auto& anArc : myArcs)
  {
    const Point* aStart = point(anArc.start);
    const Point* aMid = point(anArc.mid);
    const Point* anEnd = point(anArc.end);
    if (!aStart || !aMid || !anEnd)
    {
      continue;
    }
    try
    {
      GC_MakeArcOfCircle aMaker(to3d(gp_Pnt2d(aStart->x, aStart->y)),
                                to3d(gp_Pnt2d(aMid->x, aMid->y)),
                                to3d(gp_Pnt2d(anEnd->x, anEnd->y)));
      if (!aMaker.IsDone())
      {
        continue;
      }
      TopoDS_Edge anEdge = BRepBuilderAPI_MakeEdge(aMaker.Value()).Edge();
      aBuilder.Add(aCompound, anEdge);
    }
    catch (const Standard_Failure&)
    {
      continue;
    }
  }

  for (const auto& aSpline : mySplines)
  {
    bool isClosed = false;
    const Handle(Geom_BSplineCurve) aCurve =
        buildSplineCurve(*this, aSpline.points, isClosed);
    if (aCurve.IsNull())
    {
      continue;
    }
    try
    {
      TopoDS_Edge anEdge = BRepBuilderAPI_MakeEdge(aCurve).Edge();
      aBuilder.Add(aCompound, anEdge);
    }
    catch (const Standard_Failure&)
    {
      continue;
    }
  }

  return aCompound;
}

std::vector<Sketch::Profile> Sketch::closedProfiles() const
{
  struct EdgeEntity
  {
    Id id = InvalidId;
    Id p1 = InvalidId;
    Id p2 = InvalidId;
    bool isArc = false;
    bool isSpline = false;
  };

  struct LoopInfo
  {
    std::string key;
    QString label;
    TopoDS_Wire wire;
    TopoDS_Face face;
    gp_Pnt sample;
    double area = 0.0;
    int depth = 0;
    int parent = -1;
    bool valid = false;
  };

  std::vector<EdgeEntity> anEntities;
  anEntities.reserve(myLines.size() + myArcs.size());
  for (const auto& aLine : myLines)
  {
    anEntities.push_back({aLine.id, aLine.p1, aLine.p2, false});
  }
  for (const auto& anArc : myArcs)
  {
    anEntities.push_back({anArc.id, anArc.start, anArc.end, true, false});
  }
  for (const auto& aSpline : mySplines)
  {
    if (aSpline.points.size() < 2)
    {
      continue;
    }
    anEntities.push_back({aSpline.id, aSpline.points.front(), aSpline.points.back(), false,
                          true});
  }

  std::map<Id, std::vector<std::size_t>> aPointEdges;
  for (std::size_t i = 0; i < anEntities.size(); ++i)
  {
    aPointEdges[anEntities[i].p1].push_back(i);
    aPointEdges[anEntities[i].p2].push_back(i);
  }

  const auto keyForEntity = [](const EdgeEntity& theEntity)
  {
    if (theEntity.isArc)
    {
      return "a" + std::to_string(theEntity.id);
    }
    if (theEntity.isSpline)
    {
      return "s" + std::to_string(theEntity.id);
    }
    return std::to_string(theEntity.id);
  };

  std::vector<LoopInfo> aLoops;
  std::set<std::size_t> aVisited;
  int aProfileIndex = 1;

  for (std::size_t aStartIndex = 0; aStartIndex < anEntities.size(); ++aStartIndex)
  {
    if (aVisited.count(aStartIndex) != 0)
    {
      continue;
    }

    std::vector<std::size_t> aComponent;
    std::set<Id> aComponentPoints;
    std::vector<std::size_t> aStack{aStartIndex};
    while (!aStack.empty())
    {
      const std::size_t anIndex = aStack.back();
      aStack.pop_back();
      if (aVisited.count(anIndex) != 0)
      {
        continue;
      }
      aVisited.insert(anIndex);
      aComponent.push_back(anIndex);
      aComponentPoints.insert(anEntities[anIndex].p1);
      aComponentPoints.insert(anEntities[anIndex].p2);

      for (const Id aPointId : {anEntities[anIndex].p1, anEntities[anIndex].p2})
      {
        const auto anIt = aPointEdges.find(aPointId);
        if (anIt == aPointEdges.end())
        {
          continue;
        }
        for (const std::size_t aNeighbour : anIt->second)
        {
          if (aVisited.count(aNeighbour) == 0)
          {
            aStack.push_back(aNeighbour);
          }
        }
      }
    }

    bool isClosed = aComponent.size() == aComponentPoints.size();
    for (const Id aPointId : aComponentPoints)
    {
      const auto anIt = aPointEdges.find(aPointId);
      if (anIt == aPointEdges.end() || anIt->second.size() != 2)
      {
        isClosed = false;
        break;
      }
    }
    if (!isClosed)
    {
      continue;
    }

    std::vector<std::size_t> anOrdered;
    std::set<std::size_t> aUsed;
    const EdgeEntity& aFirst = anEntities[aComponent.front()];
    const Id aStartPoint = aFirst.p1;
    Id aCurrentPoint = aFirst.p2;
    anOrdered.push_back(aComponent.front());
    aUsed.insert(aComponent.front());

    bool isTraversed = true;
    while (aCurrentPoint != aStartPoint)
    {
      std::size_t aNextIndex = anEntities.size();
      for (const std::size_t aCandidate : aPointEdges[aCurrentPoint])
      {
        if (aUsed.count(aCandidate) == 0)
        {
          aNextIndex = aCandidate;
          break;
        }
      }
      if (aNextIndex >= anEntities.size())
      {
        isTraversed = false;
        break;
      }
      const EdgeEntity& aNext = anEntities[aNextIndex];
      anOrdered.push_back(aNextIndex);
      aUsed.insert(aNextIndex);
      aCurrentPoint = (aNext.p1 == aCurrentPoint) ? aNext.p2 : aNext.p1;
    }
    if (!isTraversed || aUsed.size() != aComponent.size())
    {
      continue;
    }

    std::ostringstream aKeyStream;
    for (std::size_t i = 0; i < anOrdered.size(); ++i)
    {
      if (i > 0)
      {
        aKeyStream << ',';
      }
      aKeyStream << keyForEntity(anEntities[anOrdered[i]]);
    }

    QString anError;
    const std::string aKey = aKeyStream.str();
    TopoDS_Wire aWire = buildProfileWire(aKey, &anError);
    if (aWire.IsNull())
    {
      qCWarning(occadLog) << "Не удалось построить контур эскиза:" << anError;
      continue;
    }

    LoopInfo aLoop;
    aLoop.key = aKey;
    aLoop.label = QStringLiteral("Контур %1: %2 сегм.")
                      .arg(aProfileIndex++)
                      .arg(static_cast<int>(anOrdered.size()));
    aLoop.wire = aWire;
    if (const Point* aSamplePoint = point(aStartPoint))
    {
      aLoop.sample = to3d(gp_Pnt2d(aSamplePoint->x, aSamplePoint->y));
    }
    aLoops.push_back(aLoop);
  }

  int aCircleIndex = 1;
  for (const auto& aCircle : myCircles)
  {
    const std::string aKey = "c" + std::to_string(aCircle.id);
    QString anError;
    TopoDS_Wire aWire = buildProfileWire(aKey, &anError);
    if (aWire.IsNull())
    {
      qCWarning(occadLog) << "Не удалось построить окружность эскиза:" << anError;
      continue;
    }

    LoopInfo aLoop;
    aLoop.key = aKey;
    aLoop.label = QStringLiteral("Окружность %1: R %2 мм")
                      .arg(aCircleIndex++)
                      .arg(QString::number(aCircle.radius, 'g', 6));
    aLoop.wire = aWire;
    if (const Point* aCenter = point(aCircle.center))
    {
      const gp_Pnt aCenter3d = to3d(gp_Pnt2d(aCenter->x, aCenter->y));
      aLoop.sample = aCenter3d.Translated(gp_Vec(myPlane.XDirection()) * aCircle.radius);
    }
    aLoops.push_back(aLoop);
  }

  // Плоские грани и точки-образцы для проверки вложенности.
  for (LoopInfo& aLoop : aLoops)
  {
    if (aLoop.wire.IsNull())
    {
      continue;
    }
    try
    {
      BRepBuilderAPI_MakeFace aFaceBuilder(aLoop.wire, Standard_True);
      if (!aFaceBuilder.IsDone())
      {
        continue;
      }
      aLoop.face = aFaceBuilder.Face();
      GProp_GProps aProps;
      BRepGProp::SurfaceProperties(aLoop.face, aProps);
      aLoop.area = std::abs(aProps.Mass());
      aLoop.valid = aLoop.area > units::Tolerance;
    }
    catch (const Standard_Failure&)
    {
      aLoop.valid = false;
    }
  }

  for (std::size_t i = 0; i < aLoops.size(); ++i)
  {
    if (!aLoops[i].valid)
    {
      continue;
    }
    double aParentArea = 1.0e100;
    for (std::size_t j = 0; j < aLoops.size(); ++j)
    {
      if (i == j || !aLoops[j].valid)
      {
        continue;
      }
      try
      {
        BRepClass_FaceClassifier aClassifier(aLoops[j].face, aLoops[i].sample, 1.0e-7);
        if (aClassifier.State() == TopAbs_IN)
        {
          ++aLoops[i].depth;
          if (aLoops[j].area < aParentArea)
          {
            aParentArea = aLoops[j].area;
            aLoops[i].parent = static_cast<int>(j);
          }
        }
      }
      catch (const Standard_Failure&)
      {
        continue;
      }
    }
  }

  std::vector<Profile> aProfiles;
  for (std::size_t i = 0; i < aLoops.size(); ++i)
  {
    if (!aLoops[i].valid || aLoops[i].depth != 0)
    {
      continue;
    }

    Profile aProfile;
    aProfile.outerKey = aLoops[i].key;
    aProfile.wire = aLoops[i].wire;
    aProfile.label = aLoops[i].label;

    int aHoleCount = 0;
    for (std::size_t j = 0; j < aLoops.size(); ++j)
    {
      if (aLoops[j].valid && aLoops[j].depth == 1
          && aLoops[j].parent == static_cast<int>(i))
      {
        aProfile.holeKeys.push_back(aLoops[j].key);
        ++aHoleCount;
      }
    }

    // Регион — внешний контур и его непосредственные отверстия.
    // Острова (чётная глубина) становятся отдельными регионами.
    std::vector<std::string> aRegionKeys;
    std::function<void(int)> collectRegion = [&](int theOuterIndex)
    {
      std::ostringstream aRegionStream;
      aRegionStream << aLoops[static_cast<std::size_t>(theOuterIndex)].key;
      int aRegionHoles = 0;
      for (std::size_t j = 0; j < aLoops.size(); ++j)
      {
        if (aLoops[j].valid
            && aLoops[j].depth
                   == aLoops[static_cast<std::size_t>(theOuterIndex)].depth + 1
            && aLoops[j].parent == theOuterIndex)
        {
          aRegionStream << (aRegionHoles == 0 ? ';' : ',') << aLoops[j].key;
          ++aRegionHoles;
        }
      }
      aRegionKeys.push_back(aRegionStream.str());

      // Острова — это контуры на две ступени глубже: внутри отверстий.
      for (std::size_t j = 0; j < aLoops.size(); ++j)
      {
        if (!aLoops[j].valid
            || aLoops[j].depth
                   != aLoops[static_cast<std::size_t>(theOuterIndex)].depth + 1
            || aLoops[j].parent != theOuterIndex)
        {
          continue;
        }
        for (std::size_t k = 0; k < aLoops.size(); ++k)
        {
          if (aLoops[k].valid && aLoops[k].depth == aLoops[j].depth + 1
              && aLoops[k].parent == static_cast<int>(j))
          {
            collectRegion(static_cast<int>(k));
          }
        }
      }
    };
    collectRegion(static_cast<int>(i));

    std::ostringstream aKeyStream;
    for (std::size_t r = 0; r < aRegionKeys.size(); ++r)
    {
      if (r > 0)
      {
        aKeyStream << '|';
      }
      aKeyStream << aRegionKeys[r];
    }
    aProfile.key = aKeyStream.str();

    if (aHoleCount > 0)
    {
      aProfile.label += QStringLiteral(", отверстий: %1").arg(aHoleCount);
    }
    if (aRegionKeys.size() > 1)
    {
      aProfile.label += QStringLiteral(", островов: %1")
                            .arg(static_cast<int>(aRegionKeys.size()) - 1);
    }
    aProfiles.push_back(aProfile);
  }

  if (aProfiles.empty())
  {
    for (const LoopInfo& aLoop : aLoops)
    {
      if (!aLoop.valid)
      {
        continue;
      }
      Profile aProfile;
      aProfile.key = aLoop.key;
      aProfile.outerKey = aLoop.key;
      aProfile.label = aLoop.label;
      aProfile.wire = aLoop.wire;
      aProfiles.push_back(aProfile);
    }
  }
  return aProfiles;
}

TopoDS_Wire Sketch::buildProfileWire(const std::string& theKey, QString* theError) const
{
  const auto fail = [theError](const QString& theMessage) -> TopoDS_Wire
  {
    if (theError)
    {
      *theError = theMessage;
    }
    return {};
  };

  if (theKey.empty())
  {
    return fail(QStringLiteral("Пустой ключ контура"));
  }

  try
  {
    if (theKey.front() == 'c' && theKey.find(',') == std::string::npos)
    {
      const Id aCircleId = static_cast<Id>(std::stoull(theKey.substr(1)));
      const Circle* aCircle = circle(aCircleId);
      const Point* aCenter = aCircle ? point(aCircle->center) : nullptr;
      if (!aCircle || !aCenter || aCircle->radius <= units::Tolerance)
      {
        return fail(QStringLiteral("Окружность контура не найдена"));
      }
      const gp_Pnt aCenter3d = to3d(gp_Pnt2d(aCenter->x, aCenter->y));
      const gp_Ax2 anAxes(aCenter3d, myPlane.Direction(), myPlane.XDirection());
      const TopoDS_Edge anEdge =
          BRepBuilderAPI_MakeEdge(gp_Circ(anAxes, aCircle->radius)).Edge();
      BRepBuilderAPI_MakeWire aWireBuilder;
      aWireBuilder.Add(anEdge);
      if (!aWireBuilder.IsDone())
      {
        return fail(QStringLiteral("Не удалось построить окружность контура"));
      }
      return aWireBuilder.Wire();
    }

    std::vector<std::string> aTokens;
    std::stringstream aStream(theKey);
    std::string aToken;
    while (std::getline(aStream, aToken, ','))
    {
      if (!aToken.empty())
      {
        aTokens.push_back(aToken);
      }
    }
    if (aTokens.empty())
    {
      return fail(QStringLiteral("Контур не содержит сегментов"));
    }

    struct Segment
    {
      bool isArc = false;
      bool isSpline = false;
      Id id = InvalidId;
      Id p1 = InvalidId;
      Id p2 = InvalidId;
    };

    std::vector<Segment> aSegments;
    for (const std::string& aTokenText : aTokens)
    {
      Segment aSegment;
      if (aTokenText.front() == 'a')
      {
        aSegment.isArc = true;
        aSegment.id = static_cast<Id>(std::stoull(aTokenText.substr(1)));
        const Arc* anArc = arc(aSegment.id);
        if (!anArc || !isValidPoint(anArc->start) || !isValidPoint(anArc->mid)
            || !isValidPoint(anArc->end))
        {
          return fail(QStringLiteral("Дуга контура не найдена"));
        }
        aSegment.p1 = anArc->start;
        aSegment.p2 = anArc->end;
      }
      else if (aTokenText.front() == 's')
      {
        aSegment.isSpline = true;
        aSegment.id = static_cast<Id>(std::stoull(aTokenText.substr(1)));
        const Spline* aSpline = spline(aSegment.id);
        if (!aSpline || aSpline->points.size() < 3 || !isValidPoint(aSpline->points.front())
            || !isValidPoint(aSpline->points.back()))
        {
          return fail(QStringLiteral("Сплайн контура не найден"));
        }
        aSegment.p1 = aSpline->points.front();
        aSegment.p2 = aSpline->points.back();
      }
      else if (aTokenText.front() == 'c')
      {
        return fail(QStringLiteral("Окружность не может быть частью составного контура"));
      }
      else
      {
        aSegment.id = static_cast<Id>(std::stoull(aTokenText));
        const Line* aLine = line(aSegment.id);
        if (!aLine || !isValidPoint(aLine->p1) || !isValidPoint(aLine->p2))
        {
          return fail(QStringLiteral("Линия контура не найдена"));
        }
        aSegment.p1 = aLine->p1;
        aSegment.p2 = aLine->p2;
      }
      aSegments.push_back(aSegment);
    }

    const Id aStartPoint = aSegments.front().p1;
    Id aCurrentPoint = aStartPoint;
    BRepBuilderAPI_MakeWire aWireBuilder;

    const auto edgeForSegment = [this](const Segment& theSegment) -> TopoDS_Edge
    {
      if (!theSegment.isArc && !theSegment.isSpline)
      {
        const Point* aP1 = point(theSegment.p1);
        const Point* aP2 = point(theSegment.p2);
        return BRepBuilderAPI_MakeEdge(to3d(gp_Pnt2d(aP1->x, aP1->y)),
                                       to3d(gp_Pnt2d(aP2->x, aP2->y)))
            .Edge();
      }

      if (theSegment.isSpline)
      {
        const Spline* aSpline = spline(theSegment.id);
        bool isClosed = false;
        const Handle(Geom_BSplineCurve) aCurve =
            buildSplineCurve(*this, aSpline->points, isClosed);
        if (aCurve.IsNull())
        {
          throw Standard_ConstructionError("Не удалось построить сплайн контура");
        }
        return BRepBuilderAPI_MakeEdge(aCurve).Edge();
      }

      const Arc* anArc = arc(theSegment.id);
      const Point* aStart = point(anArc->start);
      const Point* aMid = point(anArc->mid);
      const Point* anEnd = point(anArc->end);
      GC_MakeArcOfCircle aMaker(to3d(gp_Pnt2d(aStart->x, aStart->y)),
                                to3d(gp_Pnt2d(aMid->x, aMid->y)),
                                to3d(gp_Pnt2d(anEnd->x, anEnd->y)));
      if (!aMaker.IsDone())
      {
        throw Standard_ConstructionError("Не удалось построить дугу контура");
      }
      return BRepBuilderAPI_MakeEdge(aMaker.Value()).Edge();
    };

    for (const Segment& aSegment : aSegments)
    {
      const bool isReversed = aSegment.p1 != aCurrentPoint;
      if (aSegment.p1 != aCurrentPoint && aSegment.p2 != aCurrentPoint)
      {
        return fail(QStringLiteral("Контур разорван"));
      }

      TopoDS_Edge anEdge = edgeForSegment(aSegment);
      if (isReversed)
      {
        anEdge = TopoDS::Edge(anEdge.Reversed());
      }
      aWireBuilder.Add(anEdge);
      aCurrentPoint = isReversed ? aSegment.p1 : aSegment.p2;
    }

    if (aCurrentPoint != aStartPoint)
    {
      return fail(QStringLiteral("Контур не замкнут"));
    }
    if (!aWireBuilder.IsDone())
    {
      return fail(QStringLiteral("Не удалось построить контур"));
    }
    return aWireBuilder.Wire();
  }
  catch (const std::exception& theFailure)
  {
    return fail(QString::fromUtf8(theFailure.what()));
  }
  catch (const Standard_Failure& theFailure)
  {
    return fail(QString::fromUtf8(theFailure.GetMessageString()));
  }
}

TopoDS_Shape Sketch::buildProfileShape(const std::string& theKey, QString* theError) const
{
  const auto fail = [theError](const QString& theMessage) -> TopoDS_Shape
  {
    if (theError)
    {
      *theError = theMessage;
    }
    return {};
  };

  const std::vector<ProfileRegionKey> aRegions = parseProfileKey(theKey);
  if (aRegions.empty())
  {
    return fail(QStringLiteral("Пустой ключ контура"));
  }

  try
  {
    std::vector<TopoDS_Face> aFaces;
    aFaces.reserve(aRegions.size());
    for (const ProfileRegionKey& aRegion : aRegions)
    {
      QString anError;
      const TopoDS_Wire anOuterWire = buildProfileWire(aRegion.outerKey, &anError);
      if (anOuterWire.IsNull())
      {
        return fail(anError.isEmpty() ? QStringLiteral("Не удалось построить внешний контур")
                                      : anError);
      }

      BRepBuilderAPI_MakeFace aFaceBuilder(anOuterWire, Standard_True);
      if (!aFaceBuilder.IsDone())
      {
        return fail(QStringLiteral("Не удалось построить грань контура"));
      }
      for (const std::string& aHoleKey : aRegion.holeKeys)
      {
        const TopoDS_Wire aHoleWire = buildProfileWire(aHoleKey, &anError);
        if (aHoleWire.IsNull())
        {
          return fail(anError);
        }
        aFaceBuilder.Add(TopoDS::Wire(aHoleWire.Reversed()));
        if (!aFaceBuilder.IsDone())
        {
          return fail(QStringLiteral("Не удалось добавить отверстие в контур"));
        }
      }
      aFaces.push_back(aFaceBuilder.Face());
    }

    if (aFaces.size() == 1)
    {
      return aFaces.front();
    }

    TopoDS_Compound aCompound;
    BRep_Builder aBuilder;
    aBuilder.MakeCompound(aCompound);
    for (const TopoDS_Face& aFace : aFaces)
    {
      aBuilder.Add(aCompound, aFace);
    }
    return aCompound;
  }
  catch (const std::exception& theFailure)
  {
    return fail(QString::fromUtf8(theFailure.what()));
  }
  catch (const Standard_Failure& theFailure)
  {
    return fail(QString::fromUtf8(theFailure.GetMessageString()));
  }
}

TopoDS_Face Sketch::buildProfileFace(const std::string& theKey, QString* theError) const
{
  const TopoDS_Shape aShape = buildProfileShape(theKey, theError);
  if (aShape.IsNull())
  {
    return {};
  }
  if (aShape.ShapeType() == TopAbs_FACE)
  {
    return TopoDS::Face(aShape);
  }
  for (TopExp_Explorer anExplorer(aShape, TopAbs_FACE); anExplorer.More();
       anExplorer.Next())
  {
    return TopoDS::Face(anExplorer.Current());
  }
  if (theError)
  {
    *theError = QStringLiteral("Контур не содержит грани");
  }
  return {};
}

QJsonObject Sketch::toJson() const
{
  QJsonObject aJson;
  aJson["id"] = static_cast<double>(myId);
  aJson["name"] = QString::fromStdString(myName);
  aJson["nextId"] = static_cast<double>(myNextId);

  QJsonObject aPlaneJson;
  aPlaneJson["origin"] = pointToArray(myPlane.Location());
  aPlaneJson["normal"] = directionToArray(myPlane.Direction());
  aPlaneJson["xdir"] = directionToArray(myPlane.XDirection());
  aJson["plane"] = aPlaneJson;

  if (hasFaceBinding())
  {
    QJsonObject aBinding;
    aBinding["bodyId"] = static_cast<double>(myFaceBodyId);
    aBinding["name"] = QString::fromStdString(myFaceName);
    aBinding["fallback"] = QString::fromStdString(myFaceFallback);
    aJson["faceBinding"] = aBinding;
  }

  QJsonArray aPoints;
  for (const auto& aPoint : myPoints)
  {
    QJsonObject aPointJson;
    aPointJson["id"] = static_cast<double>(aPoint.id);
    aPointJson["x"] = aPoint.x;
    aPointJson["y"] = aPoint.y;
    aPointJson["fixed"] = aPoint.fixed;
    aPoints.append(aPointJson);
  }
  aJson["points"] = aPoints;

  QJsonArray aLines;
  for (const auto& aLine : myLines)
  {
    QJsonObject aLineJson;
    aLineJson["id"] = static_cast<double>(aLine.id);
    aLineJson["p1"] = static_cast<double>(aLine.p1);
    aLineJson["p2"] = static_cast<double>(aLine.p2);
    aLines.append(aLineJson);
  }
  aJson["lines"] = aLines;

  QJsonArray aCircles;
  for (const auto& aCircle : myCircles)
  {
    QJsonObject aCircleJson;
    aCircleJson["id"] = static_cast<double>(aCircle.id);
    aCircleJson["center"] = static_cast<double>(aCircle.center);
    aCircleJson["radius"] = aCircle.radius;
    aCircles.append(aCircleJson);
  }
  aJson["circles"] = aCircles;

  QJsonArray aArcs;
  for (const auto& anArc : myArcs)
  {
    QJsonObject anArcJson;
    anArcJson["id"] = static_cast<double>(anArc.id);
    anArcJson["start"] = static_cast<double>(anArc.start);
    anArcJson["mid"] = static_cast<double>(anArc.mid);
    anArcJson["end"] = static_cast<double>(anArc.end);
    aArcs.append(anArcJson);
  }
  aJson["arcs"] = aArcs;

  QJsonArray aSplines;
  for (const auto& aSpline : mySplines)
  {
    QJsonObject aSplineJson;
    aSplineJson["id"] = static_cast<double>(aSpline.id);
    QJsonArray aPoints;
    for (const Id aPointId : aSpline.points)
    {
      aPoints.append(static_cast<double>(aPointId));
    }
    aSplineJson["points"] = aPoints;
    aSplines.append(aSplineJson);
  }
  aJson["splines"] = aSplines;

  QJsonArray aConstraints;
  for (const auto& aConstraint : myConstraints)
  {
    QJsonObject aConstraintJson;
    aConstraintJson["id"] = static_cast<double>(aConstraint.id);
    aConstraintJson["type"] = constraintToString(aConstraint.type);
    aConstraintJson["a"] = static_cast<double>(aConstraint.a);
    aConstraintJson["b"] = static_cast<double>(aConstraint.b);
    aConstraintJson["c"] = static_cast<double>(aConstraint.c);
    aConstraintJson["value"] = aConstraint.value;
    aConstraints.append(aConstraintJson);
  }
  aJson["constraints"] = aConstraints;

  return aJson;
}

std::unique_ptr<Sketch> Sketch::fromJson(const QJsonObject& theJson, QString* theError)
{
  const auto fail = [theError](const QString& theMessage) -> std::unique_ptr<Sketch>
  {
    if (theError)
    {
      *theError = theMessage;
    }
    qCWarning(occadLog) << theMessage;
    return nullptr;
  };

  const Id anId = static_cast<Id>(theJson.value("id").toDouble());
  if (anId == InvalidId)
  {
    return fail(QStringLiteral("Эскиз без идентификатора"));
  }

  gp_Pnt anOrigin;
  gp_Dir aNormal;
  gp_Dir anXDirection;
  const QJsonObject aPlaneJson = theJson.value("plane").toObject();
  if (!readPointArray(aPlaneJson.value("origin"), anOrigin)
      || !readDirArray(aPlaneJson.value("normal"), aNormal)
      || !readDirArray(aPlaneJson.value("xdir"), anXDirection))
  {
    return fail(QStringLiteral("Некорректная плоскость эскиза"));
  }

  auto aSketch = std::make_unique<Sketch>(
      anId, theJson.value("name").toString("Эскиз").toStdString(),
      gp_Ax3(anOrigin, aNormal, anXDirection));
  aSketch->myNextId = static_cast<Id>(theJson.value("nextId").toDouble(1));

  const QJsonObject aBinding = theJson.value("faceBinding").toObject();
  const Id aFaceBodyId = static_cast<Id>(aBinding.value("bodyId").toDouble());
  if (aFaceBodyId != InvalidId)
  {
    aSketch->bindToFace(aFaceBodyId, aBinding.value("name").toString().toStdString(),
                        aBinding.value("fallback").toString().toStdString());
  }

  Id aMaxId = anId;
  const auto parseId = [](const QJsonValue& theValue) -> Id
  { return static_cast<Id>(theValue.toDouble()); };

  for (const QJsonValue& aValue : theJson.value("points").toArray())
  {
    const QJsonObject aPointJson = aValue.toObject();
    Point aPoint;
    aPoint.id = parseId(aPointJson.value("id"));
    aPoint.x = aPointJson.value("x").toDouble();
    aPoint.y = aPointJson.value("y").toDouble();
    aPoint.fixed = aPointJson.value("fixed").toBool(false);
    if (aPoint.id == InvalidId)
    {
      return fail(QStringLiteral("Точка эскиза без идентификатора"));
    }
    aMaxId = std::max(aMaxId, aPoint.id);
    aSketch->myPoints.push_back(aPoint);
  }

  for (const QJsonValue& aValue : theJson.value("lines").toArray())
  {
    const QJsonObject aLineJson = aValue.toObject();
    Line aLine;
    aLine.id = parseId(aLineJson.value("id"));
    aLine.p1 = parseId(aLineJson.value("p1"));
    aLine.p2 = parseId(aLineJson.value("p2"));
    if (!aSketch->isValidPoint(aLine.p1) || !aSketch->isValidPoint(aLine.p2))
    {
      return fail(QStringLiteral("Линия ссылается на несуществующую точку"));
    }
    aMaxId = std::max(aMaxId, aLine.id);
    aSketch->myLines.push_back(aLine);
  }

  for (const QJsonValue& aValue : theJson.value("circles").toArray())
  {
    const QJsonObject aCircleJson = aValue.toObject();
    Circle aCircle;
    aCircle.id = parseId(aCircleJson.value("id"));
    aCircle.center = parseId(aCircleJson.value("center"));
    aCircle.radius = aCircleJson.value("radius").toDouble();
    if (!aSketch->isValidPoint(aCircle.center) || aCircle.radius <= units::Tolerance)
    {
      return fail(QStringLiteral("Некорректная окружность в эскизе"));
    }
    aMaxId = std::max(aMaxId, aCircle.id);
    aSketch->myCircles.push_back(aCircle);
  }

  for (const QJsonValue& aValue : theJson.value("arcs").toArray())
  {
    const QJsonObject anArcJson = aValue.toObject();
    Arc anArc;
    anArc.id = parseId(anArcJson.value("id"));
    anArc.start = parseId(anArcJson.value("start"));
    anArc.mid = parseId(anArcJson.value("mid"));
    anArc.end = parseId(anArcJson.value("end"));
    if (!aSketch->isValidPoint(anArc.start) || !aSketch->isValidPoint(anArc.mid)
        || !aSketch->isValidPoint(anArc.end))
    {
      return fail(QStringLiteral("Дуга ссылается на несуществующую точку"));
    }
    aMaxId = std::max(aMaxId, anArc.id);
    aSketch->myArcs.push_back(anArc);
  }

  for (const QJsonValue& aValue : theJson.value("splines").toArray())
  {
    const QJsonObject aSplineJson = aValue.toObject();
    Spline aSpline;
    aSpline.id = parseId(aSplineJson.value("id"));
    for (const QJsonValue& aPointValue : aSplineJson.value("points").toArray())
    {
      const Id aPointId = parseId(aPointValue);
      if (!aSketch->isValidPoint(aPointId))
      {
        return fail(QStringLiteral("Сплайн ссылается на несуществующую точку"));
      }
      aSpline.points.push_back(aPointId);
    }
    if (aSpline.points.size() < 3)
    {
      return fail(QStringLiteral("Некорректный сплайн в эскизе"));
    }
    aMaxId = std::max(aMaxId, aSpline.id);
    aSketch->mySplines.push_back(aSpline);
  }

  for (const QJsonValue& aValue : theJson.value("constraints").toArray())
  {
    const QJsonObject aConstraintJson = aValue.toObject();
    Constraint aConstraint;
    aConstraint.id = parseId(aConstraintJson.value("id"));
    const auto aType = constraintFromString(aConstraintJson.value("type").toString());
    if (!aType)
    {
      return fail(QStringLiteral("Неизвестный тип ограничения эскиза"));
    }
    aConstraint.type = *aType;
    aConstraint.a = parseId(aConstraintJson.value("a"));
    aConstraint.b = parseId(aConstraintJson.value("b"));
    aConstraint.c = parseId(aConstraintJson.value("c"));
    aConstraint.value = aConstraintJson.value("value").toDouble();
    aMaxId = std::max(aMaxId, aConstraint.id);
    aSketch->myConstraints.push_back(aConstraint);
  }

  if (aSketch->myNextId <= aMaxId)
  {
    aSketch->myNextId = aMaxId + 1;
  }
  if (theError)
  {
    theError->clear();
  }
  return aSketch;
}

} // namespace occad
