#include "core/ShapeIO.h"

#include <BRepBndLib.hxx>
#include <BRepGProp.hxx>
#include <BRepPrimAPI_MakeBox.hxx>
#include <BRepPrimAPI_MakeCylinder.hxx>
#include <BRep_Builder.hxx>
#include <Bnd_Box.hxx>
#include <GProp_GProps.hxx>
#include <QFile>
#include <QTemporaryDir>
#include <TopoDS_Compound.hxx>

#include <algorithm>
#include <cmath>
#include <iostream>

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
  return std::abs(aProps.Mass());
}

double boxSize(const TopoDS_Shape& theShape)
{
  if (theShape.IsNull())
  {
    return 0.0;
  }
  Bnd_Box aBounds;
  BRepBndLib::Add(theShape, aBounds);
  double xmin = 0.0, ymin = 0.0, zmin = 0.0;
  double xmax = 0.0, ymax = 0.0, zmax = 0.0;
  aBounds.Get(xmin, ymin, zmin, xmax, ymax, zmax);
  return std::max({xmax - xmin, ymax - ymin, zmax - zmin});
}

QString fileText(const QString& thePath)
{
  QFile aFile(thePath);
  if (!aFile.open(QIODevice::ReadOnly))
  {
    return {};
  }
  return QString::fromLatin1(aFile.readAll());
}

int facetCount(const QString& theText)
{
  return theText.count(QStringLiteral("facet normal"));
}
} // namespace

int main()
{
  using namespace occad;

  QTemporaryDir aDir;
  check(aDir.isValid(), "нет временного каталога");
  if (!aDir.isValid())
  {
    return 1;
  }

  const TopoDS_Shape aBox =
      BRepPrimAPI_MakeBox(gp_Pnt(-20.0, -20.0, -20.0), 40.0, 40.0, 40.0).Shape();
  QString anError;

  check(isNear(millimetersPerUnit(LengthUnit::Millimeter), 1.0, 1.0e-12),
        "мм в миллиметре не 1");
  check(isNear(millimetersPerUnit(LengthUnit::Centimeter), 10.0, 1.0e-12),
        "см в миллиметрах не 10");
  check(isNear(millimetersPerUnit(LengthUnit::Meter), 1000.0, 1.0e-12),
        "м в миллиметрах не 1000");
  check(isNear(millimetersPerUnit(LengthUnit::Inch), 25.4, 1.0e-12),
        "дюйм в миллиметрах не 25.4");

  // 1. STEP: единицы файла и автоопределение при чтении.
  for (const LengthUnit aUnit :
       {LengthUnit::Centimeter, LengthUnit::Meter, LengthUnit::Inch})
  {
    const QString aPath =
        aDir.filePath(QStringLiteral("box_%1.step").arg(lengthUnitId(aUnit)));
    StepExportOptions anOptions;
    anOptions.unit = aUnit;
    anOptions.schema = "AP214IS";
    check(writeStep(aBox, aPath, anOptions, &anError),
          std::string("STEP ") + lengthUnitId(aUnit)
              + " не экспортировался: " + anError.toStdString());

    const auto aAuto = readStep(aPath, &anError);
    check(aAuto.size() == 1, std::string("STEP ") + lengthUnitId(aUnit)
                                 + " не прочитался автоматически");
    if (!aAuto.empty())
    {
      check(isNear(volume(aAuto.front()), 64000.0, 1.0),
            std::string("STEP ") + lengthUnitId(aUnit)
                + ": авто-единицы не привели к 64000 мм³");
    }

    ImportOptions anImport;
    anImport.overrideUnit = true;
    anImport.unit = aUnit;
    const auto aScaled = readStep(aPath, anImport, &anError);
    check(!aScaled.empty() && isNear(volume(aScaled.front()), 64000.0, 1.0),
          std::string("STEP ") + lengthUnitId(aUnit)
              + ": явные единицы не привели к 64000 мм³");
  }

  // Явное указание неверных единиц должно изменить масштаб.
  {
    const QString aPath = aDir.filePath(QStringLiteral("box_CM.step"));
    StepExportOptions anOptions;
    anOptions.unit = LengthUnit::Centimeter;
    check(writeStep(aBox, aPath, anOptions, &anError), "STEP CM не записался");
    ImportOptions anImport;
    anImport.overrideUnit = true;
    anImport.unit = LengthUnit::Millimeter;
    const auto aWrong = readStep(aPath, anImport, &anError);
    check(!aWrong.empty() && isNear(volume(aWrong.front()), 64.0, 1.0e-3),
          "явное указание мм для файла в см не изменило масштаб");
  }

  // 2. IGES: единицы и автоопределение.
  for (const LengthUnit aUnit : {LengthUnit::Centimeter, LengthUnit::Inch})
  {
    const QString aPath =
        aDir.filePath(QStringLiteral("box_%1.iges").arg(lengthUnitId(aUnit)));
    IgesExportOptions anOptions;
    anOptions.unit = aUnit;
    check(writeIges(aBox, aPath, anOptions, &anError),
          std::string("IGES ") + lengthUnitId(aUnit)
              + " не экспортировался: " + anError.toStdString());

    const auto aAuto = readIges(aPath, &anError);
    check(!aAuto.empty() && isNear(volume(aAuto.front()), 64000.0, 1.0),
          std::string("IGES ") + lengthUnitId(aUnit)
              + ": авто-единицы не привели к 64000 мм³");

    ImportOptions anImport;
    anImport.overrideUnit = true;
    anImport.unit = aUnit;
    const auto aScaled = readIges(aPath, anImport, &anError);
    check(!aScaled.empty() && isNear(volume(aScaled.front()), 64000.0, 1.0),
          std::string("IGES ") + lengthUnitId(aUnit)
              + ": явные единицы не привели к 64000 мм³");
  }

  // 3. STL: дюймы, ASCII/бинарный режим и точность.
  {
    const QString anAsciiPath = aDir.filePath(QStringLiteral("box_ascii.stl"));
    StlExportOptions anAsciiOptions;
    anAsciiOptions.ascii = true;
    anAsciiOptions.linearDeflection = 1.0;
    check(writeStl(aBox, anAsciiPath, anAsciiOptions, &anError),
          "ASCII STL не экспортировался: " + anError.toStdString());
    const QString anAsciiText = fileText(anAsciiPath);
    check(anAsciiText.startsWith(QStringLiteral("solid")), "ASCII STL без заголовка solid");

    const TopoDS_Shape aCylinder =
        BRepPrimAPI_MakeCylinder(gp_Ax2(gp_Pnt(0.0, 0.0, 0.0),
                                        gp_Dir(0.0, 0.0, 1.0)),
                                 10.0, 40.0)
            .Shape();
    const QString aCoarseCylinderPath =
        aDir.filePath(QStringLiteral("cylinder_coarse.stl"));
    StlExportOptions aCoarseOptions;
    aCoarseOptions.ascii = true;
    aCoarseOptions.linearDeflection = 0.5;
    check(writeStl(aCylinder, aCoarseCylinderPath, aCoarseOptions, &anError),
          "грубый STL цилиндра не экспортировался: " + anError.toStdString());

    const QString aFinePath = aDir.filePath(QStringLiteral("cylinder_fine.stl"));
    StlExportOptions aFineOptions;
    aFineOptions.ascii = true;
    aFineOptions.linearDeflection = 0.02;
    check(writeStl(aCylinder, aFinePath, aFineOptions, &anError),
          "точный STL не экспортировался: " + anError.toStdString());
    check(facetCount(fileText(aFinePath))
              > facetCount(fileText(aCoarseCylinderPath)),
          "уменьшение отклонения не увеличило число треугольников цилиндра");

    const QString aBinaryPath = aDir.filePath(QStringLiteral("box_inch.stl"));
    StlExportOptions aBinaryOptions;
    aBinaryOptions.unit = LengthUnit::Inch;
    aBinaryOptions.ascii = false;
    aBinaryOptions.linearDeflection = 0.05;
    check(writeStl(aBox, aBinaryPath, aBinaryOptions, &anError),
          "бинарный STL в дюймах не экспортировался: " + anError.toStdString());
    check(!fileText(aBinaryPath).startsWith(QStringLiteral("solid")),
          "бинарный STL записан как ASCII");

    ImportOptions anImport;
    anImport.overrideUnit = true;
    anImport.unit = LengthUnit::Inch;
    anImport.sew = true;
    anImport.sewingTolerance = 0.1;
    const TopoDS_Shape aShape = readStl(aBinaryPath, anImport, &anError);
    check(!aShape.IsNull(), "STL в дюймах не прочитался: " + anError.toStdString());
    if (!aShape.IsNull())
    {
      check(isNear(boxSize(aShape), 40.0, 1.0e-3),
            "размер STL после пересчёта из дюймов не 40 мм");
    }
  }

  // 4. Объединение корней STEP в одно тело.
  {
    const TopoDS_Shape aBox2 =
        BRepPrimAPI_MakeBox(gp_Pnt(30.0, -20.0, -20.0), 40.0, 40.0, 40.0).Shape();
    TopoDS_Compound aCompound;
    BRep_Builder aBuilder;
    aBuilder.MakeCompound(aCompound);
    aBuilder.Add(aCompound, aBox);
    aBuilder.Add(aCompound, aBox2);
    const QString aPath = aDir.filePath(QStringLiteral("two.step"));
    check(writeStep(aCompound, aPath, &anError), "STEP с двумя телами не записался");

    ImportOptions anImport;
    anImport.mergeRoots = true;
    const auto aShapes = readStep(aPath, anImport, &anError);
    check(aShapes.size() == 1, "объединение корней не дало одно тело");
    if (!aShapes.empty())
    {
      check(isNear(volume(aShapes.front()), 128000.0, 1.0),
            "объём объединённых корней не 128000");
    }
  }

  // 5. Схемы STEP.
  {
    struct SchemaCase
    {
      const char* schema;
      const char* header;
    };
    const SchemaCase aCases[] = {
        {"AP203", "CONFIG_CONTROL_DESIGN"},
        {"AP214IS", "AUTOMOTIVE_DESIGN"},
        {"AP242DIS", "AP242_MANAGED_MODEL_BASED_3D_ENGINEERING"}};
    for (const SchemaCase& aCase : aCases)
    {
      const QString aPath =
          aDir.filePath(QStringLiteral("schema_%1.step").arg(aCase.schema));
      StepExportOptions anOptions;
      anOptions.schema = aCase.schema;
      check(writeStep(aBox, aPath, anOptions, &anError),
            std::string("STEP схема ") + aCase.schema + " не записалась: "
                + anError.toStdString());
      const QString aText = fileText(aPath);
      check(aText.contains(QString::fromLatin1(aCase.header)),
            std::string("в STEP нет схемы ") + aCase.header);
    }
  }

  if (myFailures != 0)
  {
    std::cerr << myFailures << " проверок не пройдено" << std::endl;
    return 1;
  }
  std::cout << "Все проверки настроек импорта/экспорта пройдены" << std::endl;
  return 0;
}
