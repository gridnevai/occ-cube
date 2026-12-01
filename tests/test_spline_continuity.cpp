#include "core/Sketch.h"

#include <BRepAdaptor_Curve.hxx>
#include <GeomAbs_CurveType.hxx>
#include <QJsonObject>
#include <TopExp_Explorer.hxx>
#include <TopoDS.hxx>
#include <TopoDS_Edge.hxx>
#include <gp_Pnt.hxx>
#include <gp_Vec.hxx>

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

bool isNear(double theA, double theB, double theTolerance)
{
  return std::abs(theA - theB) <= theTolerance;
}

gp_Ax3 xyPlane()
{
  return gp_Ax3(gp_Pnt(0.0, 0.0, 0.0), gp_Dir(0.0, 0.0, 1.0),
                gp_Dir(1.0, 0.0, 0.0));
}

struct JointCurve
{
  bool found = false;
  double curvature = 0.0;
  gp_Vec tangent;
};

std::vector<JointCurve> curvesAtJoint(const occad::Sketch& theSketch,
                                      double theX, double theY)
{
  std::vector<JointCurve> aResult;
  const TopoDS_Shape aShape = theSketch.toShape();
  for (TopExp_Explorer anExplorer(aShape, TopAbs_EDGE); anExplorer.More();
       anExplorer.Next())
  {
    BRepAdaptor_Curve aCurve(TopoDS::Edge(anExplorer.Current()));
    if (aCurve.GetType() != GeomAbs_BSplineCurve)
    {
      continue;
    }
    const double aFirst = aCurve.FirstParameter();
    const double aLast = aCurve.LastParameter();
    const gp_Pnt aFirstPoint = aCurve.Value(aFirst);
    const gp_Pnt aLastPoint = aCurve.Value(aLast);
    const bool atFirst = std::hypot(aFirstPoint.X() - theX, aFirstPoint.Y() - theY) < 1.0e-6;
    const bool atLast = std::hypot(aLastPoint.X() - theX, aLastPoint.Y() - theY) < 1.0e-6;
    if (!atFirst && !atLast)
    {
      continue;
    }

    const double aParam = atFirst ? aFirst : aLast;
    gp_Pnt aPoint;
    gp_Vec aFirstDerivative;
    gp_Vec aSecondDerivative;
    aCurve.D2(aParam, aPoint, aFirstDerivative, aSecondDerivative);
    const double aSpeed = aFirstDerivative.Magnitude();
    if (aSpeed <= 1.0e-12)
    {
      continue;
    }
    const gp_Vec aTangent = atFirst ? aFirstDerivative : aFirstDerivative.Reversed();
    const double aCross = aFirstDerivative.Crossed(aSecondDerivative).Z();
    double aCurvature = aCross / (aSpeed * aSpeed * aSpeed);
    if (atLast)
    {
      aCurvature = -aCurvature;
    }

    JointCurve aJoint;
    aJoint.found = true;
    aJoint.curvature = aCurvature;
    aJoint.tangent = aTangent;
    aResult.push_back(aJoint);
  }
  return aResult;
}

double tangentCross(const gp_Vec& theA, const gp_Vec& theB)
{
  return std::abs(theA.X() * theB.Y() - theA.Y() * theB.X());
}
} // namespace

int main()
{
  using namespace occad;

  // 1. G1: две кубические кривые с общей точкой, но разными касательными.
  {
    Sketch s(1, "G1", xyPlane());
    const Id a0 = s.addPoint(0.0, 0.0);
    const Id a1 = s.addPoint(10.0, 0.0);
    const Id a2 = s.addPoint(20.0, 10.0);
    const Id a3 = s.addPoint(30.0, 10.0);
    const Id b1 = s.addPoint(40.0, 20.0);
    const Id b2 = s.addPoint(50.0, 20.0);
    const Id b3 = s.addPoint(60.0, 10.0);
    const Id aSpline = s.addSpline({a0, a1, a2, a3});
    const Id bSpline = s.addSpline({a3, b1, b2, b3});
    check(aSpline != InvalidId && bSpline != InvalidId, "сплайны G1 не создались");
    s.addFixed(a0);
    s.addFixed(b3);
    check(s.addSplineG1(aSpline, bSpline) != InvalidId,
          "ограничение G1 не добавилось");
    check(s.solve() != Sketch::SolveStatus::Failed, "G1 не решился");

    const auto* aJoint = s.point(a3);
    const auto aCurves = aJoint ? curvesAtJoint(s, aJoint->x, aJoint->y)
                                : std::vector<JointCurve>{};
    check(aCurves.size() == 2, "G1: не найдены две кривые в общей точке");
    if (aCurves.size() == 2)
    {
      check(tangentCross(aCurves[0].tangent, aCurves[1].tangent) < 1.0e-3,
            "G1: касательные не параллельны");
    }
  }

  // 2. G2: две кривые с разной кривизной в общей точке.
  {
    Sketch s(2, "G2", xyPlane());
    const Id a0 = s.addPoint(0.0, 0.0);
    const Id a1 = s.addPoint(10.0, 0.0);
    const Id a2 = s.addPoint(20.0, 10.0);
    const Id a3 = s.addPoint(30.0, 10.0);
    const Id b1 = s.addPoint(40.0, 30.0);
    const Id b2 = s.addPoint(50.0, 25.0);
    const Id b3 = s.addPoint(60.0, 10.0);
    const Id aSpline = s.addSpline({a0, a1, a2, a3});
    const Id bSpline = s.addSpline({a3, b1, b2, b3});
    check(aSpline != InvalidId && bSpline != InvalidId, "сплайны G2 не создались");
    s.addFixed(a0);
    s.addFixed(b3);
    check(s.addSplineG2(aSpline, bSpline) != InvalidId,
          "ограничение G2 не добавилось");
    QString aSolveError;
    const Sketch::SolveStatus aStatus = s.solve(&aSolveError);
    if (aStatus == Sketch::SolveStatus::Failed)
    {
      std::cerr << "G2 solve error: " << aSolveError.toStdString() << std::endl;
    }
    check(aStatus != Sketch::SolveStatus::Failed, "G2 не решился");

    const auto* aJoint = s.point(a3);
    const auto aCurves = aJoint ? curvesAtJoint(s, aJoint->x, aJoint->y)
                                : std::vector<JointCurve>{};
    check(aCurves.size() == 2, "G2: не найдены две кривые в общей точке");
    if (aCurves.size() == 2)
    {
      check(isNear(aCurves[0].curvature, aCurves[1].curvature, 5.0e-3),
            "G2: кривизна в общей точке не совпала");
      check(tangentCross(aCurves[0].tangent, aCurves[1].tangent) < 1.0e-3,
            "G2: касательные не параллельны");
    }
  }


  // 2b. G2 для сплайнов с внутренним узлом (5 контрольных точек).
  {
    Sketch s(21, "G2-5", xyPlane());
    const Id a0 = s.addPoint(0.0, 0.0);
    const Id a1 = s.addPoint(10.0, 0.0);
    const Id a2 = s.addPoint(20.0, 10.0);
    const Id a3 = s.addPoint(30.0, 10.0);
    const Id a4 = s.addPoint(40.0, 0.0);
    const Id b1 = s.addPoint(50.0, -10.0);
    const Id b2 = s.addPoint(60.0, 0.0);
    const Id b3 = s.addPoint(70.0, 10.0);
    const Id b4 = s.addPoint(80.0, 10.0);
    const Id aSpline = s.addSpline({a0, a1, a2, a3, a4});
    const Id bSpline = s.addSpline({a4, b1, b2, b3, b4});
    check(aSpline != InvalidId && bSpline != InvalidId,
          "сплайны G2 с внутренним узлом не создались");
    s.addFixed(a0);
    s.addFixed(b4);
    check(s.addSplineG2(aSpline, bSpline) != InvalidId,
          "G2 с внутренним узлом не добавился");
    check(s.solve() != Sketch::SolveStatus::Failed,
          "G2 с внутренним узлом не решился");
    const auto* aJoint = s.point(a4);
    const auto aCurves = aJoint ? curvesAtJoint(s, aJoint->x, aJoint->y)
                                : std::vector<JointCurve>{};
    check(aCurves.size() == 2, "G2-5: не найдены две кривые в общей точке");
    if (aCurves.size() == 2)
    {
      check(isNear(aCurves[0].curvature, aCurves[1].curvature, 5.0e-3),
            "G2-5: кривизна в общей точке не совпала");
      check(tangentCross(aCurves[0].tangent, aCurves[1].tangent) < 1.0e-3,
            "G2-5: касательные не параллельны");
    }
  }

  // 3. Касание прямой в конце сплайна.
  {
    Sketch s(3, "G1-конец", xyPlane());
    const Id p0 = s.addPoint(0.0, 0.0);
    const Id p1 = s.addPoint(10.0, 0.0);
    const Id p2 = s.addPoint(20.0, 10.0);
    const Id p3 = s.addPoint(30.0, 10.0);
    const Id lineEnd = s.addPoint(40.0, 0.0);
    const Id spline = s.addSpline({p0, p1, p2, p3});
    const Id line = s.addLine(p3, lineEnd);
    check(s.addTangentLineSplineEnd(line, spline) != InvalidId,
          "касание в конце сплайна не добавилось");
    s.addFixed(p0);
    s.addFixed(lineEnd);
    check(s.solve() != Sketch::SolveStatus::Failed,
          "касание в конце сплайна не решилось");
    const auto* aP2 = s.point(p2);
    const auto* aP3 = s.point(p3);
    const auto* aP4 = s.point(lineEnd);
    const gp_Vec aSplineTangent(aP3->x - aP2->x, aP3->y - aP2->y, 0.0);
    const gp_Vec aLineTangent(aP4->x - aP3->x, aP4->y - aP3->y, 0.0);
    check(tangentCross(aSplineTangent, aLineTangent) < 1.0e-3,
          "прямая не касается конца сплайна");
  }

  // 4. Ошибки: сплайны без общей точки.
  {
    Sketch s(4, "Без общей точки", xyPlane());
    const Id a0 = s.addPoint(0.0, 0.0);
    const Id a1 = s.addPoint(10.0, 0.0);
    const Id a2 = s.addPoint(20.0, 0.0);
    const Id b0 = s.addPoint(50.0, 0.0);
    const Id b1 = s.addPoint(60.0, 0.0);
    const Id b2 = s.addPoint(70.0, 0.0);
    const Id aSpline = s.addSpline({a0, a1, a2});
    const Id bSpline = s.addSpline({b0, b1, b2});
    check(s.addSplineG1(aSpline, bSpline) == InvalidId,
          "G1 добавился для сплайнов без общей точки");
    check(s.addSplineG2(aSpline, bSpline) == InvalidId,
          "G2 добавился для сплайнов без общей точки");
  }

  // 5. JSON-круговорот G1/G2.
  {
    Sketch s(5, "JSON", xyPlane());
    const Id a0 = s.addPoint(0.0, 0.0);
    const Id a1 = s.addPoint(10.0, 0.0);
    const Id a2 = s.addPoint(20.0, 10.0);
    const Id a3 = s.addPoint(30.0, 10.0);
    const Id b1 = s.addPoint(40.0, 20.0);
    const Id b2 = s.addPoint(50.0, 20.0);
    const Id b3 = s.addPoint(60.0, 10.0);
    const Id aSpline = s.addSpline({a0, a1, a2, a3});
    const Id bSpline = s.addSpline({a3, b1, b2, b3});
    s.addSplineG1(aSpline, bSpline);
    s.addSplineG2(aSpline, bSpline);

    const QJsonObject aJson = s.toJson();
    QString anError;
    std::unique_ptr<Sketch> aLoaded = Sketch::fromJson(aJson, &anError);
    check(aLoaded != nullptr, "эскиз с G1/G2 не загрузился: "
                                 + anError.toStdString());
    if (aLoaded)
    {
      check(aLoaded->constraints().size() == 2,
            "ограничения G1/G2 потерялись в JSON");
      check(aLoaded->solve() != Sketch::SolveStatus::Failed,
            "загруженные G1/G2 не решились");
    }
  }

  if (myFailures != 0)
  {
    std::cerr << myFailures << " проверок не пройдено" << std::endl;
    return 1;
  }
  std::cout << "Все проверки G1/G2-гладкости пройдены" << std::endl;
  return 0;
}
