#include "core/Sketch.h"

#include <BRepAdaptor_Curve.hxx>
#include <QJsonObject>
#include <TopExp.hxx>
#include <TopTools_IndexedMapOfShape.hxx>
#include <TopoDS.hxx>
#include <TopoDS_Edge.hxx>

#include <cmath>
#include <iostream>
#include <memory>

namespace
{
int myFailures = 0;

void check(bool theCondition, const std::string& theMessage)
{
  if (!theCondition)
  {
    std::cerr << "FAIL: " << theMessage << std::endl;
    ++myFailures;
  }
}

bool isNear(double theA, double theB, double theTolerance = 1.0e-4)
{
  return std::abs(theA - theB) <= theTolerance;
}

gp_Ax3 xyPlane()
{
  return gp_Ax3(gp_Pnt(0.0, 0.0, 0.0), gp_Dir(0.0, 0.0, 1.0), gp_Dir(1.0, 0.0, 0.0));
}

double distanceToSpline(const occad::Sketch& theSketch, const occad::Sketch::Point& thePoint)
{
  const TopoDS_Shape aShape = theSketch.toShape();
  TopTools_IndexedMapOfShape aMap;
  TopExp::MapShapes(aShape, TopAbs_EDGE, aMap);
  double aBest = 1.0e100;
  for (Standard_Integer i = 1; i <= aMap.Extent(); ++i)
  {
    BRepAdaptor_Curve aCurve(TopoDS::Edge(aMap(i)));
    const double aFirst = aCurve.FirstParameter();
    const double aLast = aCurve.LastParameter();
    for (int j = 0; j <= 200; ++j)
    {
      const gp_Pnt a3d = aCurve.Value(aFirst + (aLast - aFirst) * j / 200.0);
      const double aDistance = std::hypot(a3d.X() - thePoint.x, a3d.Y() - thePoint.y);
      aBest = std::min(aBest, aDistance);
    }
  }
  return aBest;
}
} // namespace

int main()
{
  using namespace occad;

  // 1. Точка на сплайне.
  {
    Sketch s(1, "Точка на сплайне", xyPlane());
    const Id p0 = s.addPoint(0, 0);
    const Id p1 = s.addPoint(10, 20);
    const Id p2 = s.addPoint(20, 20);
    const Id p3 = s.addPoint(30, 0);
    const Id spline = s.addSpline({p0, p1, p2, p3});
    check(spline != InvalidId, "сплайн не создан");
    const Id point = s.addPoint(15, 5);
    check(s.addPointOnSpline(point, spline, 0.5) != InvalidId,
          "точка на сплайне не добавилась");
    check(s.solve() != Sketch::SolveStatus::Failed, "точка на сплайне не решилась");
    const auto* aPoint = s.point(point);
    check(distanceToSpline(s, *aPoint) < 1.0e-3, "точка не лежит на сплайне");
  }

  // 2. Касание линии и начала сплайна (направление первого сегмента).
  {
    Sketch s(2, "Касание сплайна", xyPlane());
    const Id p0 = s.addPoint(0, 0);
    const Id p1 = s.addPoint(10, 20);
    const Id p2 = s.addPoint(20, 20);
    const Id p3 = s.addPoint(30, 0);
    const Id spline = s.addSpline({p0, p1, p2, p3});
    const Id lineEnd = s.addPoint(20, -10);
    const Id line = s.addLine(p0, lineEnd);
    check(s.addTangentLineSpline(line, spline) != InvalidId,
          "касание линии и сплайна не добавилось");
    check(s.solve() != Sketch::SolveStatus::Failed, "касание линии и сплайна не решилось");
    const auto* aLine = s.line(line);
    const auto* a1 = s.point(aLine->p1);
    const auto* a2 = s.point(aLine->p2);
    const auto* b0 = s.point(p0);
    const auto* b1 = s.point(p1);
    const double aCross = (a2->x - a1->x) * (b1->y - b0->y)
                          - (a2->y - a1->y) * (b1->x - b0->x);
    const double aLength = std::hypot(a2->x - a1->x, a2->y - a1->y)
                           * std::hypot(b1->x - b0->x, b1->y - b0->y);
    check(aLength > 1.0e-9 && std::abs(aCross) / aLength < 1.0e-3,
          "линия не касается сплайна в начале");
  }

  // 3. JSON-круговорот ограничений сплайна.
  {
    Sketch s(3, "JSON сплайна", xyPlane());
    const Id p0 = s.addPoint(0, 0);
    const Id p1 = s.addPoint(10, 20);
    const Id p2 = s.addPoint(20, 20);
    const Id p3 = s.addPoint(30, 0);
    const Id spline = s.addSpline({p0, p1, p2, p3});
    const Id point = s.addPoint(15, 5);
    s.addPointOnSpline(point, spline, 0.5);
    const QJsonObject json = s.toJson();
    QString error;
    std::unique_ptr<Sketch> loaded = Sketch::fromJson(json, &error);
    check(loaded != nullptr, "эскиз с ограничением сплайна не загрузился: "
                                 + error.toStdString());
    if (loaded)
    {
      check(loaded->constraints().size() == 1, "ограничение сплайна потерялось в JSON");
      check(loaded->solve() != Sketch::SolveStatus::Failed,
            "загруженное ограничение сплайна не решилось");
    }
  }

  if (myFailures != 0)
  {
    std::cerr << myFailures << " проверок не пройдено" << std::endl;
    return 1;
  }
  std::cout << "Все проверки ограничений сплайнов пройдены" << std::endl;
  return 0;
}
