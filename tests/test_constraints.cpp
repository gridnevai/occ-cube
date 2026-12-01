#include "core/Sketch.h"

#include <QJsonObject>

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

bool isNear(double theA, double theB, double theTolerance = 1.0e-5)
{
  return std::abs(theA - theB) <= theTolerance;
}

gp_Ax3 xyPlane()
{
  return gp_Ax3(gp_Pnt(0.0, 0.0, 0.0), gp_Dir(0.0, 0.0, 1.0), gp_Dir(1.0, 0.0, 0.0));
}

double length(const occad::Sketch& theSketch, occad::Id theLine)
{
  const auto* aLine = theSketch.line(theLine);
  const auto* aP1 = theSketch.point(aLine->p1);
  const auto* aP2 = theSketch.point(aLine->p2);
  return std::hypot(aP2->x - aP1->x, aP2->y - aP1->y);
}

double cross(const occad::Sketch& theSketch, occad::Id theLine1, occad::Id theLine2)
{
  const auto* aL1 = theSketch.line(theLine1);
  const auto* aL2 = theSketch.line(theLine2);
  const auto* a1 = theSketch.point(aL1->p1);
  const auto* a2 = theSketch.point(aL1->p2);
  const auto* b1 = theSketch.point(aL2->p1);
  const auto* b2 = theSketch.point(aL2->p2);
  return (a2->x - a1->x) * (b2->y - b1->y) - (a2->y - a1->y) * (b2->x - b1->x);
}

double dot(const occad::Sketch& theSketch, occad::Id theLine1, occad::Id theLine2)
{
  const auto* aL1 = theSketch.line(theLine1);
  const auto* aL2 = theSketch.line(theLine2);
  const auto* a1 = theSketch.point(aL1->p1);
  const auto* a2 = theSketch.point(aL1->p2);
  const auto* b1 = theSketch.point(aL2->p1);
  const auto* b2 = theSketch.point(aL2->p2);
  return (a2->x - a1->x) * (b2->x - b1->x) + (a2->y - a1->y) * (b2->y - b1->y);
}

double distanceToLine(const occad::Sketch& theSketch, occad::Id theLine, const occad::Sketch::Point& thePoint)
{
  const auto* aLine = theSketch.line(theLine);
  const auto* aP1 = theSketch.point(aLine->p1);
  const auto* aP2 = theSketch.point(aLine->p2);
  const double aDx = aP2->x - aP1->x;
  const double aDy = aP2->y - aP1->y;
  const double aLength = std::hypot(aDx, aDy);
  if (aLength < 1.0e-12)
  {
    return 1.0e9;
  }
  return std::abs((thePoint.x - aP1->x) * aDy - (thePoint.y - aP1->y) * aDx) / aLength;
}
} // namespace

int main()
{
  using namespace occad;

  // 1. Параллельность.
  {
    Sketch aSketch(1, "Параллельно", xyPlane());
    const Id p1 = aSketch.addPoint(0, 0);
    const Id p2 = aSketch.addPoint(10, 0);
    const Id p3 = aSketch.addPoint(0, 5);
    const Id p4 = aSketch.addPoint(10, 7);
    const Id l1 = aSketch.addLine(p1, p2);
    const Id l2 = aSketch.addLine(p3, p4);
    aSketch.addDistance(p1, p2, 10.0);
    aSketch.addDistance(p3, p4, 10.0);
    check(aSketch.addParallel(l1, l2) != InvalidId, "параллельность не добавилась");
    check(aSketch.solve() != Sketch::SolveStatus::Failed, "параллельность не решилась");
    check(isNear(cross(aSketch, l1, l2), 0.0, 1.0e-4), "линии не параллельны");
  }

  // 2. Перпендикулярность.
  {
    Sketch aSketch(2, "Перпендикулярно", xyPlane());
    const Id p1 = aSketch.addPoint(0, 0);
    const Id p2 = aSketch.addPoint(10, 0);
    const Id p3 = aSketch.addPoint(0, 5);
    const Id p4 = aSketch.addPoint(8, 9);
    const Id l1 = aSketch.addLine(p1, p2);
    const Id l2 = aSketch.addLine(p3, p4);
    aSketch.addDistance(p1, p2, 10.0);
    aSketch.addDistance(p3, p4, 10.0);
    check(aSketch.addPerpendicular(l1, l2) != InvalidId, "перпендикулярность не добавилась");
    check(aSketch.solve() != Sketch::SolveStatus::Failed, "перпендикулярность не решилась");
    check(isNear(dot(aSketch, l1, l2), 0.0, 1.0e-4), "линии не перпендикулярны");
  }

  // 3. Равные длины.
  {
    Sketch aSketch(3, "Равные длины", xyPlane());
    const Id p1 = aSketch.addPoint(0, 0);
    const Id p2 = aSketch.addPoint(10, 0);
    const Id p3 = aSketch.addPoint(0, 5);
    const Id p4 = aSketch.addPoint(5, 5);
    const Id l1 = aSketch.addLine(p1, p2);
    const Id l2 = aSketch.addLine(p3, p4);
    aSketch.addDistance(p1, p2, 10.0);
    check(aSketch.addEqualLength(l1, l2) != InvalidId, "равенство длин не добавилось");
    check(aSketch.solve() != Sketch::SolveStatus::Failed, "равенство длин не решилось");
    check(isNear(length(aSketch, l1), length(aSketch, l2), 1.0e-4), "длины не равны");
  }

  // 4. Угол 45°.
  {
    Sketch aSketch(4, "Угол", xyPlane());
    const Id p1 = aSketch.addPoint(0, 0);
    const Id p2 = aSketch.addPoint(10, 0);
    const Id p3 = aSketch.addPoint(0, 5);
    const Id p4 = aSketch.addPoint(8, 9);
    const Id l1 = aSketch.addLine(p1, p2);
    const Id l2 = aSketch.addLine(p3, p4);
    aSketch.addDistance(p1, p2, 10.0);
    aSketch.addDistance(p3, p4, 10.0);
    check(aSketch.addAngle(l1, l2, 45.0) != InvalidId, "угол не добавился");
    check(aSketch.solve() != Sketch::SolveStatus::Failed, "угол не решился");
    const double anAngle =
        std::acos(std::abs(dot(aSketch, l1, l2)) / (length(aSketch, l1) * length(aSketch, l2)));
    check(isNear(anAngle * 180.0 / 3.14159265358979323846, 45.0, 0.1),
          "угол между линиями не 45°");
  }

  // 5. Точка на линии.
  {
    Sketch aSketch(5, "Точка на линии", xyPlane());
    const Id p1 = aSketch.addPoint(0, 0);
    const Id p2 = aSketch.addPoint(10, 0);
    const Id point = aSketch.addPoint(3, 5);
    const Id lineId = aSketch.addLine(p1, p2);
    aSketch.addFixed(p1);
    aSketch.addFixed(p2);
    check(aSketch.addPointOnLine(point, lineId) != InvalidId, "точка на линии не добавилась");
    check(aSketch.solve() != Sketch::SolveStatus::Failed, "точка на линии не решилась");
    check(isNear(distanceToLine(aSketch, lineId, *aSketch.point(point)), 0.0, 1.0e-5),
          "точка не лежит на линии");
  }

  // 6. Точка на окружности.
  {
    Sketch aSketch(6, "Точка на окружности", xyPlane());
    const Id circleId = aSketch.addCircle(0, 0, 10.0);
    const Id point = aSketch.addPoint(0, 5);
    aSketch.addRadius(circleId, 10.0);
    check(aSketch.addPointOnCircle(point, circleId) != InvalidId,
          "точка на окружности не добавилась");
    check(aSketch.solve() != Sketch::SolveStatus::Failed,
          "точка на окружности не решилась");
    const auto* aCircle = aSketch.circle(circleId);
    const auto* aCenter = aSketch.point(aCircle->center);
    const auto* aPoint = aSketch.point(point);
    check(isNear(std::hypot(aPoint->x - aCenter->x, aPoint->y - aCenter->y),
               aCircle->radius, 1.0e-4),
          "точка не лежит на окружности");
  }

  // 7. Касание прямой и окружности.
  {
    Sketch aSketch(7, "Касание", xyPlane());
    const Id p1 = aSketch.addPoint(-10, 0);
    const Id p2 = aSketch.addPoint(10, 0);
    const Id lineId = aSketch.addLine(p1, p2);
    const Id circleId = aSketch.addCircle(0, 5, 2.0);
    aSketch.addFixed(p1);
    aSketch.addFixed(p2);
    aSketch.addRadius(circleId, 2.0);
    check(aSketch.addTangentLineCircle(lineId, circleId) != InvalidId,
          "касание не добавилось");
    check(aSketch.solve() != Sketch::SolveStatus::Failed, "касание не решилось");
    const auto* aCircle = aSketch.circle(circleId);
    const auto* aCenter = aSketch.point(aCircle->center);
    check(isNear(distanceToLine(aSketch, lineId, *aCenter), aCircle->radius, 1.0e-4),
          "прямая не касается окружности");
  }

  // 8. Симметрия точек относительно прямой.
  {
    Sketch aSketch(8, "Симметрия", xyPlane());
    const Id p1 = aSketch.addPoint(-10, 0);
    const Id p2 = aSketch.addPoint(10, 3);
    const Id axis1 = aSketch.addPoint(0, -10);
    const Id axis2 = aSketch.addPoint(0, 10);
    const Id axis = aSketch.addLine(axis1, axis2);
    aSketch.addFixed(axis1);
    aSketch.addFixed(axis2);
    aSketch.addDistance(p1, p2, 20.0);
    check(aSketch.addSymmetric(p1, p2, axis) != InvalidId, "симметрия не добавилась");
    check(aSketch.solve() != Sketch::SolveStatus::Failed, "симметрия не решилась");
    const auto* a1 = aSketch.point(p1);
    const auto* a2 = aSketch.point(p2);
    const auto* b1 = aSketch.point(axis1);
    const auto* b2 = aSketch.point(axis2);
    const double anAxisLength = std::hypot(b2->x - b1->x, b2->y - b1->y);
    const double aMidX = (a1->x + a2->x) / 2.0;
    const double aMidY = (a1->y + a2->y) / 2.0;
    const double aDistance =
        std::abs((aMidX - b1->x) * (b2->y - b1->y) - (aMidY - b1->y) * (b2->x - b1->x))
        / anAxisLength;
    check(isNear(aDistance, 0.0, 1.0e-4), "середина не лежит на оси симметрии");
  }

  // 9. Диаметр.
  {
    Sketch aSketch(9, "Диаметр", xyPlane());
    const Id circleId = aSketch.addCircle(0, 0, 5.0);
    check(aSketch.addDiameter(circleId, 20.0) != InvalidId, "диаметр не добавился");
    check(aSketch.solve() != Sketch::SolveStatus::Failed, "диаметр не решился");
    check(isNear(aSketch.circle(circleId)->radius, 10.0, 1.0e-5), "радиус не 10");
  }

  // 10. Равные радиусы.
  {
    Sketch aSketch(10, "Равные радиусы", xyPlane());
    const Id c1 = aSketch.addCircle(0, 0, 5.0);
    const Id c2 = aSketch.addCircle(20, 0, 8.0);
    aSketch.addRadius(c1, 6.0);
    check(aSketch.addEqualRadius(c1, c2) != InvalidId, "равные радиусы не добавились");
    check(aSketch.solve() != Sketch::SolveStatus::Failed, "равные радиусы не решились");
    check(isNear(aSketch.circle(c1)->radius, aSketch.circle(c2)->radius, 1.0e-5),
          "радиусы не равны");
  }

  // 11. JSON-круговорот новых ограничений.
  {
    Sketch aSketch(11, "JSON", xyPlane());
    const Id p1 = aSketch.addPoint(0, 0);
    const Id p2 = aSketch.addPoint(10, 0);
    const Id p3 = aSketch.addPoint(0, 5);
    const Id p4 = aSketch.addPoint(10, 7);
    const Id l1 = aSketch.addLine(p1, p2);
    const Id l2 = aSketch.addLine(p3, p4);
    aSketch.addParallel(l1, l2);
    aSketch.addSymmetric(p2, p3, l1);
    const QJsonObject aJson = aSketch.toJson();
    QString anError;
    std::unique_ptr<Sketch> aLoaded = Sketch::fromJson(aJson, &anError);
    check(aLoaded != nullptr, "эскиз с новыми ограничениями не загрузился: "
                                  + anError.toStdString());
    if (aLoaded)
    {
      check(aLoaded->constraints().size() == 2, "ограничения потерялись в JSON");
      check(aLoaded->solve() != Sketch::SolveStatus::Failed,
            "загруженные ограничения не решились");
    }
  }

  if (myFailures != 0)
  {
    std::cerr << myFailures << " проверок не пройдено" << std::endl;
    return 1;
  }
  std::cout << "Все проверки расширенных ограничений пройдены" << std::endl;
  return 0;
}
