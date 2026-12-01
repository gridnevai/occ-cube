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

bool isNear(double theA, double theB, double theTolerance = 1.0e-4)
{
  return std::abs(theA - theB) <= theTolerance;
}

gp_Ax3 xyPlane()
{
  return gp_Ax3(gp_Pnt(0.0, 0.0, 0.0), gp_Dir(0.0, 0.0, 1.0), gp_Dir(1.0, 0.0, 0.0));
}

struct CircleData
{
  double cx = 0.0;
  double cy = 0.0;
  double radius = 0.0;
};

CircleData arcCircle(const occad::Sketch& theSketch, occad::Id theArc)
{
  const auto* anArc = theSketch.arc(theArc);
  const auto* a = theSketch.point(anArc->start);
  const auto* b = theSketch.point(anArc->mid);
  const auto* c = theSketch.point(anArc->end);
  const double d = 2.0 * (a->x * (b->y - c->y) + b->x * (c->y - a->y)
                          + c->x * (a->y - b->y));
  CircleData aResult;
  if (std::abs(d) < 1.0e-12)
  {
    return aResult;
  }
  aResult.cx = ((a->x * a->x + a->y * a->y) * (b->y - c->y)
                + (b->x * b->x + b->y * b->y) * (c->y - a->y)
                + (c->x * c->x + c->y * c->y) * (a->y - b->y))
               / d;
  aResult.cy = ((a->x * a->x + a->y * a->y) * (c->x - b->x)
                + (b->x * b->x + b->y * b->y) * (a->x - c->x)
                + (c->x * c->x + c->y * c->y) * (b->x - a->x))
               / d;
  aResult.radius = std::hypot(a->x - aResult.cx, a->y - aResult.cy);
  return aResult;
}

double distanceToLine(const occad::Sketch& theSketch, occad::Id theLine,
                      double theX, double theY)
{
  const auto* aLine = theSketch.line(theLine);
  const auto* a = theSketch.point(aLine->p1);
  const auto* b = theSketch.point(aLine->p2);
  const double dx = b->x - a->x;
  const double dy = b->y - a->y;
  const double len = std::hypot(dx, dy);
  if (len < 1.0e-12)
  {
    return 1.0e9;
  }
  return std::abs((theX - a->x) * dy - (theY - a->y) * dx) / len;
}
} // namespace

int main()
{
  using namespace occad;

  // 1. Радиус дуги.
  {
    Sketch s(1, "Радиус дуги", xyPlane());
    const Id a = s.addPoint(-10, 0);
    const Id b = s.addPoint(0, 10);
    const Id c = s.addPoint(10, 0);
    const Id arc = s.addArc(a, b, c);
    check(s.addRadius(arc, 20.0) != InvalidId, "радиус дуги не добавился");
    check(s.solve() != Sketch::SolveStatus::Failed, "радиус дуги не решился");
    check(isNear(arcCircle(s, arc).radius, 20.0, 0.01), "радиус дуги не 20");
  }

  // 2. Равные радиусы двух дуг.
  {
    Sketch s(2, "Равные дуги", xyPlane());
    const Id a1 = s.addPoint(-10, 0);
    const Id b1 = s.addPoint(0, 10);
    const Id c1 = s.addPoint(10, 0);
    const Id arc1 = s.addArc(a1, b1, c1);
    const Id a2 = s.addPoint(30, 0);
    const Id b2 = s.addPoint(40, 15);
    const Id c2 = s.addPoint(50, 0);
    const Id arc2 = s.addArc(a2, b2, c2);
    s.addRadius(arc1, 10.0);
    check(s.addEqualRadius(arc1, arc2) != InvalidId, "равные радиусы дуг не добавились");
    check(s.solve() != Sketch::SolveStatus::Failed, "равные радиусы дуг не решились");
    check(isNear(arcCircle(s, arc1).radius, arcCircle(s, arc2).radius, 1.0e-3),
          "радиусы дуг не равны");
  }

  // 3. Точка на дуге.
  {
    Sketch s(3, "Точка на дуге", xyPlane());
    const Id a = s.addPoint(-10, 0);
    const Id b = s.addPoint(0, 10);
    const Id c = s.addPoint(10, 0);
    const Id arc = s.addArc(a, b, c);
    const Id point = s.addPoint(0, 5);
    s.addRadius(arc, 10.0);
    check(s.addPointOnArc(point, arc) != InvalidId, "точка на дуге не добавилась");
    check(s.solve() != Sketch::SolveStatus::Failed, "точка на дуге не решилась");
    const CircleData circle = arcCircle(s, arc);
    const auto* p = s.point(point);
    check(isNear(std::hypot(p->x - circle.cx, p->y - circle.cy), circle.radius, 1.0e-3),
          "точка не лежит на дуге");
  }

  // 4. Касание прямой и дуги.
  {
    Sketch s(4, "Касание дуги", xyPlane());
    const Id p1 = s.addPoint(-20, 0);
    const Id p2 = s.addPoint(20, 0);
    const Id line = s.addLine(p1, p2);
    const Id a = s.addPoint(-2, 5);
    const Id b = s.addPoint(0, 7);
    const Id c = s.addPoint(2, 5);
    const Id arc = s.addArc(a, b, c);
    s.addFixed(p1);
    s.addFixed(p2);
    s.addRadius(arc, 2.0);
    check(s.addTangentLineArc(line, arc) != InvalidId, "касание прямой и дуги не добавилось");
    check(s.solve() != Sketch::SolveStatus::Failed, "касание прямой и дуги не решилось");
    const CircleData circle = arcCircle(s, arc);
    check(isNear(distanceToLine(s, line, circle.cx, circle.cy), circle.radius, 1.0e-3),
          "прямая не касается дуги");
  }

  // 5. Касание двух дуг.
  {
    Sketch s(5, "Касание дуг", xyPlane());
    const Id a1 = s.addPoint(-10, 0);
    const Id b1 = s.addPoint(-5, 5);
    const Id c1 = s.addPoint(0, 0);
    const Id arc1 = s.addArc(a1, b1, c1);
    const Id a2 = s.addPoint(5, 0);
    const Id b2 = s.addPoint(10, 5);
    const Id c2 = s.addPoint(15, 0);
    const Id arc2 = s.addArc(a2, b2, c2);
    s.addRadius(arc1, 5.0);
    s.addRadius(arc2, 5.0);
    check(s.addTangentArcArc(arc1, arc2) != InvalidId, "касание дуг не добавилось");
    check(s.solve() != Sketch::SolveStatus::Failed, "касание дуг не решилось");
    const CircleData c1d = arcCircle(s, arc1);
    const CircleData c2d = arcCircle(s, arc2);
    const double centerDistance = std::hypot(c2d.cx - c1d.cx, c2d.cy - c1d.cy);
    const double tangentDistance = std::abs(c1d.radius - c2d.radius);
    check(isNear(centerDistance, c1d.radius + c2d.radius, 1.0e-3)
              || isNear(centerDistance, tangentDistance, 1.0e-3),
          "дуги не касаются");
  }

  // 6. JSON-круговорот ограничений дуг.
  {
    Sketch s(6, "JSON дуг", xyPlane());
    const Id a = s.addPoint(-10, 0);
    const Id b = s.addPoint(0, 10);
    const Id c = s.addPoint(10, 0);
    const Id arc = s.addArc(a, b, c);
    const Id point = s.addPoint(0, 5);
    s.addRadius(arc, 10.0);
    s.addPointOnArc(point, arc);
    const QJsonObject json = s.toJson();
    QString error;
    std::unique_ptr<Sketch> loaded = Sketch::fromJson(json, &error);
    check(loaded != nullptr, "эскиз с ограничениями дуг не загрузился: "
                                 + error.toStdString());
    if (loaded)
    {
      check(loaded->constraints().size() == 2, "ограничения дуг потерялись в JSON");
      check(loaded->solve() != Sketch::SolveStatus::Failed,
            "загруженные ограничения дуг не решились");
    }
  }

  if (myFailures != 0)
  {
    std::cerr << myFailures << " проверок не пройдено" << std::endl;
    return 1;
  }
  std::cout << "Все проверки ограничений дуг пройдены" << std::endl;
  return 0;
}
