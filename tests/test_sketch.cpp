#include "core/Document.h"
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

bool isNear(double theA, double theB, double theTolerance = 1.0e-6)
{
  return std::abs(theA - theB) < theTolerance;
}

gp_Ax3 xyPlane()
{
  return gp_Ax3(gp_Pnt(0.0, 0.0, 0.0), gp_Dir(0.0, 0.0, 1.0), gp_Dir(1.0, 0.0, 0.0));
}
} // namespace

int main()
{
  using namespace occad;

  // 1. Прямоугольник строится и его H/V-ограничения выполняются.
  Sketch aRectangle(1, "Прямоугольник", xyPlane());
  const Id aFirstLine = aRectangle.addRectangle(0.0, 0.0, 40.0, 20.0);
  check(aFirstLine != InvalidId, "прямоугольник не создан");
  QString anError;
  check(aRectangle.solve(&anError) != Sketch::SolveStatus::Failed,
        "солвер не решил прямоугольник: " + anError.toStdString());
  check(aRectangle.lines().size() == 4, "в прямоугольнике не 4 линии");
  for (const auto& aLine : aRectangle.lines())
  {
    const auto* aP1 = aRectangle.point(aLine.p1);
    const auto* aP2 = aRectangle.point(aLine.p2);
    check(aP1 && aP2, "линия ссылается на отсутствующую точку");
    if (!aP1 || !aP2)
    {
      continue;
    }
    // Все стороны либо горизонтальны, либо вертикальны.
    check(isNear(aP1->x, aP2->x) || isNear(aP1->y, aP2->y),
          "сторона прямоугольника не горизонтальна и не вертикальна");
  }

  // 2. Размер 30 мм и горизонталь удерживаются солвером.
  Sketch aDimensioned(2, "Размер", xyPlane());
  const Id aP1 = aDimensioned.addPoint(0.0, 0.0);
  const Id aP2 = aDimensioned.addPoint(10.0, 2.0);
  const Id aLine = aDimensioned.addLine(aP1, aP2);
  check(aLine != InvalidId, "линия не создана");
  check(aDimensioned.addHorizontal(aLine) != InvalidId, "горизонталь не добавлена");
  check(aDimensioned.addDistance(aP1, aP2, 30.0) != InvalidId, "размер не добавлен");
  check(aDimensioned.solve(&anError) != Sketch::SolveStatus::Failed,
        "солвер не решил размер: " + anError.toStdString());

  aDimensioned.point(aP1)->y += 5.0; // имитация перетаскивания
  check(aDimensioned.solve(&anError) != Sketch::SolveStatus::Failed,
        "солвер не пересчитал после перетаскивания: " + anError.toStdString());
  const auto* aSolvedP1 = aDimensioned.point(aP1);
  const auto* aSolvedP2 = aDimensioned.point(aP2);
  check(aSolvedP1 && aSolvedP2, "точки потерялись после решения");
  if (aSolvedP1 && aSolvedP2)
  {
    check(isNear(aSolvedP1->y, aSolvedP2->y, 1.0e-5), "горизонталь нарушена");
    const double aDistance = std::hypot(aSolvedP2->x - aSolvedP1->x, aSolvedP2->y - aSolvedP1->y);
    check(isNear(aDistance, 30.0, 1.0e-4), "размер не равен 30 мм");
  }

  // 3. Радиус окружности задаётся ограничением.
  Sketch aCircle(3, "Окружность", xyPlane());
  const Id aCircleId = aCircle.addCircle(10.0, 10.0, 5.0);
  check(aCircleId != InvalidId, "окружность не создана");
  check(aCircle.addRadius(aCircleId, 12.0) != InvalidId, "радиус не добавлен");
  check(aCircle.solve(&anError) != Sketch::SolveStatus::Failed,
        "солвер не решил радиус: " + anError.toStdString());
  check(isNear(aCircle.circle(aCircleId)->radius, 12.0, 1.0e-5), "радиус не равен 12 мм");

  // 4. JSON-круговорот сохраняет геометрию и ограничения.
  const QJsonObject aJson = aDimensioned.toJson();
  std::unique_ptr<Sketch> aLoaded = Sketch::fromJson(aJson, &anError);
  check(aLoaded != nullptr, "эскиз не загрузился: " + anError.toStdString());
  if (aLoaded)
  {
    check(aLoaded->lines().size() == 1, "после JSON неверное число линий");
    check(aLoaded->constraints().size() == 2, "после JSON неверное число ограничений");
    check(aLoaded->solve(&anError) != Sketch::SolveStatus::Failed,
          "загруженный эскиз не решается: " + anError.toStdString());
  }

  // 5. Документ с эскизом переживает JSON-круговорот.
  Document aDocument("CAD");
  Sketch& aDocSketch = aDocument.addSketch("Эскиз 1", xyPlane());
  aDocSketch.addRectangle(0.0, 0.0, 20.0, 10.0);
  aDocSketch.addCircle(5.0, 5.0, 3.0);
  aDocSketch.solve(&anError);

  const QJsonObject aDocJson = aDocument.toJson();
  QString aDocError;
  std::unique_ptr<Document> aLoadedDoc = Document::fromJson(aDocJson, &aDocError);
  check(aLoadedDoc != nullptr, "документ с эскизом не загрузился: " + aDocError.toStdString());
  if (aLoadedDoc)
  {
    check(aLoadedDoc->sketches().size() == 1, "в документе не 1 эскиз после JSON");
    if (aLoadedDoc->sketches().size() == 1)
    {
      Sketch* aLoadedSketch = aLoadedDoc->sketches().front().get();
      check(aLoadedSketch->geometryCount() == 5, "в эскизе не 5 элементов после JSON");
      check(aLoadedSketch->solve(&aDocError) != Sketch::SolveStatus::Failed,
            "эскиз из документа не решается: " + aDocError.toStdString());
    }
    check(aLoadedDoc->nextId() > aDocument.sketches().front()->id(),
          "nextId документа не больше id эскиза");
  }

  // 6. Нулевая линия не создаётся.
  Sketch aZero(5, "Нулевая", xyPlane());
  const Id aZeroP1 = aZero.addPoint(1.0, 1.0);
  const Id aZeroP2 = aZero.addPoint(1.0, 1.0);
  check(aZero.addLine(aZeroP1, aZeroP2) == InvalidId, "создана линия нулевой длины");

  // 7. Перевод в 3D на плоскости XZ.
  Sketch aXZ(4, "XZ", gp_Ax3(gp_Pnt(0.0, 0.0, 0.0), gp_Dir(0.0, -1.0, 0.0),
                              gp_Dir(1.0, 0.0, 0.0)));
  const gp_Pnt aPoint3d = aXZ.to3d(gp_Pnt2d(2.0, 3.0));
  check(isNear(aPoint3d.X(), 2.0) && isNear(aPoint3d.Y(), 0.0) && isNear(aPoint3d.Z(), 3.0),
        "неверное преобразование 2D -> 3D на плоскости XZ");
  const gp_Pnt2d aPoint2d = aXZ.to2d(aPoint3d);
  check(isNear(aPoint2d.X(), 2.0) && isNear(aPoint2d.Y(), 3.0),
        "неверное преобразование 3D -> 2D на плоскости XZ");

  // 8. Поиск и редактирование ограничений.
  Sketch anEditor(6, "Редактор", xyPlane());
  const Id anEditP1 = anEditor.addPoint(0.0, 0.0);
  const Id anEditP2 = anEditor.addPoint(20.0, 0.0);
  const Id anEditP3 = anEditor.addPoint(0.0, 10.0);
  const Id anEditLine1 = anEditor.addLine(anEditP1, anEditP2);
  const Id anEditLine2 = anEditor.addLine(anEditP1, anEditP3);
  const Id anEditDistance = anEditor.addDistance(anEditP1, anEditP2, 20.0);
  const Id anEditAngle = anEditor.addAngle(anEditLine1, anEditLine2, 45.0);
  const Id anEditCircle = anEditor.addCircle(5.0, 5.0, 3.0);
  const Id anEditRadius = anEditor.addRadius(anEditCircle, 3.0);
  check(anEditor.constraint(anEditDistance) != nullptr,
        "ограничение не найдено по id");
  check(anEditor.setConstraintValue(anEditDistance, 25.0),
        "линейный размер не изменился");
  check(anEditor.constraint(anEditDistance)
            && isNear(anEditor.constraint(anEditDistance)->value, 25.0),
        "неверное значение линейного размера");
  check(!anEditor.setConstraintValue(anEditDistance, -1.0),
        "принят отрицательный размер");
  check(anEditor.setConstraintValue(anEditRadius, 6.0),
        "радиус не изменился");
  check(anEditor.constraint(anEditRadius)
            && isNear(anEditor.constraint(anEditRadius)->value, 6.0),
        "неверное значение радиуса");
  check(anEditor.setConstraintValue(
            anEditAngle, 90.0 * 3.14159265358979323846 / 180.0),
        "угол не изменился");
  check(anEditor.constraint(anEditAngle)
            && isNear(anEditor.constraint(anEditAngle)->value,
                      90.0 * 3.14159265358979323846 / 180.0),
        "неверное значение угла");
  check(!anEditor.setConstraintValue(anEditAngle, 0.0),
        "принят нулевой угол");
  const std::size_t aBeforeRemove = anEditor.constraints().size();
  check(anEditor.removeConstraint(anEditDistance), "ограничение не удалилось");
  check(anEditor.constraint(anEditDistance) == nullptr,
        "удалённое ограничение всё ещё находится");
  check(anEditor.constraints().size() == aBeforeRemove - 1,
        "неверное число ограничений после удаления");

  if (myFailures != 0)
  {
    std::cerr << myFailures << " проверок не пройдено" << std::endl;
    return 1;
  }
  std::cout << "Все проверки эскиза пройдены" << std::endl;
  return 0;
}
