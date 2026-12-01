#include "core/Body.h"
#include "core/Document.h"
#include "core/FeatureRegistry.h"
#include "core/RebuildContext.h"
#include "core/ShapeIO.h"
#include "core/features/ImportedFeature.h"

#include <BRepGProp.hxx>
#include <BRep_Builder.hxx>
#include <BRepPrimAPI_MakeBox.hxx>
#include <GProp_GProps.hxx>
#include <QFile>
#include <QTemporaryDir>
#include <TopExp.hxx>
#include <TopTools_IndexedMapOfShape.hxx>
#include <TopoDS_Compound.hxx>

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

double volume(const TopoDS_Shape& theShape)
{
  if (theShape.IsNull())
  {
    return 0.0;
  }
  GProp_GProps aProps;
  BRepGProp::VolumeProperties(theShape, aProps);
  return aProps.Mass();
}

int edgeCount(const TopoDS_Shape& theShape)
{
  TopTools_IndexedMapOfShape aMap;
  TopExp::MapShapes(theShape, TopAbs_EDGE, aMap);
  return aMap.Extent();
}
} // namespace

int main()
{
  using namespace occad;

  QTemporaryDir aDirectory;
  check(aDirectory.isValid(), "временный каталог не создан");
  if (!aDirectory.isValid())
  {
    return 1;
  }

  const TopoDS_Shape aBox =
      BRepPrimAPI_MakeBox(gp_Pnt(-20.0, -20.0, -20.0), 40.0, 40.0, 40.0).Shape();
  check(isNear(volume(aBox), 64000.0, 1.0e-6), "исходный объём не 64000");

  QString anError;
  const QString aStepPath = aDirectory.filePath(QStringLiteral("box.step"));
  const QString anIgesPath = aDirectory.filePath(QStringLiteral("box.iges"));
  const QString aBrepPath = aDirectory.filePath(QStringLiteral("box.brep"));
  const QString aStlPath = aDirectory.filePath(QStringLiteral("box.stl"));

  // 1. Экспорт и импорт STEP.
  check(writeStep(aBox, aStepPath, &anError), "STEP не экспортировался: " + anError.toStdString());
  check(QFile::exists(aStepPath), "файл STEP не создан");
  const auto aStepShapes = readStep(aStepPath, &anError);
  check(!aStepShapes.empty(), "STEP не импортировался: " + anError.toStdString());
  if (!aStepShapes.empty())
  {
    check(isNear(volume(aStepShapes.front()), 64000.0, 1.0), "объём STEP не 64000");
  }

  // 2. Экспорт и импорт IGES.
  check(writeIges(aBox, anIgesPath, &anError), "IGES не экспортировался: " + anError.toStdString());
  const auto anIgesShapes = readIges(anIgesPath, &anError);
  check(!anIgesShapes.empty(), "IGES не импортировался: " + anError.toStdString());
  if (!anIgesShapes.empty())
  {
    check(isNear(volume(anIgesShapes.front()), 64000.0, 1.0), "объём IGES не 64000");
  }

  // 3. BREP.
  check(writeBrep(aBox, aBrepPath, &anError), "BREP не экспортировался: " + anError.toStdString());
  const TopoDS_Shape aBrepShape = readBrep(aBrepPath, &anError);
  check(!aBrepShape.IsNull(), "BREP не импортировался: " + anError.toStdString());
  check(isNear(volume(aBrepShape), 64000.0, 1.0e-6), "объём BREP не 64000");

  // 3b. Экспорт нескольких тел одним STEP-файлом.
  {
    const TopoDS_Shape aBox2 =
        BRepPrimAPI_MakeBox(gp_Pnt(30.0, -20.0, -20.0), 40.0, 40.0, 40.0).Shape();
    TopoDS_Compound aCompound;
    BRep_Builder aBuilder;
    aBuilder.MakeCompound(aCompound);
    aBuilder.Add(aCompound, aBox);
    aBuilder.Add(aCompound, aBox2);
    const QString aMultiPath = aDirectory.filePath(QStringLiteral("two.step"));
    check(writeStep(aCompound, aMultiPath, &anError),
          "STEP с двумя телами не экспортировался: " + anError.toStdString());
    const auto aMultiShapes = readStep(aMultiPath, &anError);
    check(!aMultiShapes.empty(), "STEP с двумя телами не прочитался");
    double aTotal = 0.0;
    for (const auto& aShape : aMultiShapes)
    {
      aTotal += volume(aShape);
    }
    check(isNear(aTotal, 128000.0, 10.0), "суммарный объём двух тел в STEP неверный");
  }

  // 4. STL — сеточный формат, проверяем непустую геометрию.
  check(writeStl(aBox, aStlPath, &anError), "STL не экспортировался: " + anError.toStdString());
  const TopoDS_Shape anStlShape = readStl(aStlPath, &anError);
  check(!anStlShape.IsNull(), "STL не импортировался: " + anError.toStdString());
  check(edgeCount(anStlShape) > 0, "у STL нет рёбер");

  // 4b. STL можно положить в тело как импортированную сетку.
  {
    Document aStlDocument("STL");
    Body& aStlBody = aStlDocument.addBody("STL");
    auto anStlFeature = FeatureRegistry::instance().create(ImportedFeature::kTypeId,
                                                           aStlDocument.nextId());
    anStlFeature->parameters().set("bodyId", static_cast<double>(aStlBody.id()));
    anStlFeature->parameters().set("format", std::string("stl"));
    anStlFeature->parameters().set("source", aStlPath.toStdString());
    aStlBody.addFeature(std::move(anStlFeature));
    aStlBody.setCachedShape(anStlShape);
    RebuildContext aStlContext;
    const RebuildResult aStlResult = aStlDocument.rebuild(aStlContext);
    check(aStlResult.success, "импортированный STL не построился: " + aStlResult.error);
  }

  // 5. Импортированная форма как фича документа.
  Document aDocument("Импорт");
  const auto aShapes = readStep(aStepPath, &anError);
  check(!aShapes.empty(), "STEP для документа не прочитался");
  if (!aShapes.empty())
  {
    Body& aBody = aDocument.addBody("Импорт STEP");
    auto aFeature = FeatureRegistry::instance().create(ImportedFeature::kTypeId,
                                                       aDocument.nextId());
    check(aFeature != nullptr, "реестр не создал ImportedFeature");
    if (aFeature)
    {
      aFeature->parameters().set("bodyId", static_cast<double>(aBody.id()));
      aFeature->parameters().set("format", std::string("step"));
      aFeature->parameters().set("source", aStepPath.toStdString());
      aBody.addFeature(std::move(aFeature));
      aBody.setCachedShape(aShapes.front());

      RebuildContext aContext;
      const RebuildResult aResult = aDocument.rebuild(aContext);
      check(aResult.success, "импортированное тело не построилось: " + aResult.error);
      check(isNear(volume(aBody.shape()), 64000.0, 1.0),
            "объём импортированного тела не 64000");

      // Сохранение/загрузка импортированного тела.
      const QString aDocPath = aDirectory.filePath(QStringLiteral("import.occcad"));
      check(aDocument.save(aDocPath, &anError),
            "документ с импортом не сохранился: " + anError.toStdString());
      std::unique_ptr<Document> aLoaded = Document::load(aDocPath, &anError);
      check(aLoaded != nullptr, "документ с импортом не загрузился: " + anError.toStdString());
      if (aLoaded)
      {
        RebuildContext aLoadedContext;
        const RebuildResult aLoadedResult = aLoaded->rebuild(aLoadedContext);
        check(aLoadedResult.success,
              "импортированное тело не перестроилось после загрузки: "
                  + aLoadedResult.error);
        if (!aLoaded->bodies().empty())
        {
          check(isNear(volume(aLoaded->bodies().front()->shape()), 64000.0, 1.0),
                "объём импортированного тела после загрузки не 64000");
        }
      }
    }
  }

  // 6. Ошибки файловых операций.
  check(!writeStep(aBox, aDirectory.filePath(QStringLiteral("no/dir/box.step")), &anError),
        "экспорт STEP в несуществующий каталог должен падать");
  check(readStep(aDirectory.filePath(QStringLiteral("missing.step")), &anError).empty(),
        "чтение отсутствующего STEP должно вернуть пусто");

  if (myFailures != 0)
  {
    std::cerr << myFailures << " проверок не пройдено" << std::endl;
    return 1;
  }
  std::cout << "Все проверки импорта/экспорта пройдены" << std::endl;
  return 0;
}
