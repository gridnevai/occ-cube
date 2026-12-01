#ifndef OCCAD_SHAPEIO_H
#define OCCAD_SHAPEIO_H

#include <QString>

#include <TopoDS_Shape.hxx>

#include <string>
#include <vector>

namespace occad
{
//! Единицы длины для обменных форматов. Внутри приложения — миллиметры.
enum class LengthUnit
{
  Millimeter,
  Centimeter,
  Meter,
  Inch
};

//! Строковый идентификатор единицы для OCCT ("MM", "CM", "M", "INCH").
const char* lengthUnitId(LengthUnit theUnit);
//! Сколько миллиметров в одной единице.
double millimetersPerUnit(LengthUnit theUnit);
//! Сколько единиц в одном миллиметре.
double unitsPerMillimeter(LengthUnit theUnit);

struct StepExportOptions
{
  LengthUnit unit = LengthUnit::Millimeter;
  std::string schema = "AP214IS"; //!< AP203, AP214IS, AP242DIS
};

struct IgesExportOptions
{
  LengthUnit unit = LengthUnit::Millimeter;
};

struct StlExportOptions
{
  LengthUnit unit = LengthUnit::Millimeter;
  bool ascii = true;
  double linearDeflection = 0.1;        //!< мм
  double angularDeflectionDegrees = 30.0;
};

//! Импортированный корень вместе с цветом и слоями из STEP.
struct ImportedShapeInfo
{
  TopoDS_Shape shape;
  bool hasColor = false;
  double red = 0.0;
  double green = 0.0;
  double blue = 0.0;
  std::vector<std::string> layers;
};

struct ImportOptions
{
  bool overrideUnit = false;           //!< false — единицы из файла
  LengthUnit unit = LengthUnit::Millimeter;
  bool mergeRoots = false;             //!< все корни в одно тело (compound)
  bool sew = false;                    //!< сшивать поверхности
  double sewingTolerance = 0.01;       //!< мм
};

//! Сериализация формы в base64 (BREP) и обратно — для документа.
QString shapeToBase64(const TopoDS_Shape& theShape);
TopoDS_Shape shapeFromBase64(const QString& theText);

//! Экспорт/импорт обменных форматов.
bool writeStep(const TopoDS_Shape& theShape, const QString& thePath,
               QString* theError = nullptr);
bool writeStep(const TopoDS_Shape& theShape, const QString& thePath,
               const StepExportOptions& theOptions, QString* theError = nullptr);
std::vector<TopoDS_Shape> readStep(const QString& thePath, QString* theError = nullptr);
std::vector<TopoDS_Shape> readStep(const QString& thePath,
                                   const ImportOptions& theOptions,
                                   QString* theError = nullptr);
//! STEP с цветами и слоями (XCAF). Формы уже приведены к мм.
std::vector<ImportedShapeInfo> readStepWithMetadata(
    const QString& thePath, const ImportOptions& theOptions,
    QString* theError = nullptr);

bool writeIges(const TopoDS_Shape& theShape, const QString& thePath,
               QString* theError = nullptr);
bool writeIges(const TopoDS_Shape& theShape, const QString& thePath,
               const IgesExportOptions& theOptions, QString* theError = nullptr);
std::vector<TopoDS_Shape> readIges(const QString& thePath, QString* theError = nullptr);
std::vector<TopoDS_Shape> readIges(const QString& thePath,
                                   const ImportOptions& theOptions,
                                   QString* theError = nullptr);

bool writeBrep(const TopoDS_Shape& theShape, const QString& thePath,
               QString* theError = nullptr);
TopoDS_Shape readBrep(const QString& thePath, QString* theError = nullptr);

bool writeStl(const TopoDS_Shape& theShape, const QString& thePath,
              QString* theError = nullptr);
bool writeStl(const TopoDS_Shape& theShape, const QString& thePath,
              const StlExportOptions& theOptions, QString* theError = nullptr);
TopoDS_Shape readStl(const QString& thePath, QString* theError = nullptr);
TopoDS_Shape readStl(const QString& thePath, const ImportOptions& theOptions,
                     QString* theError = nullptr);

} // namespace occad

#endif // OCCAD_SHAPEIO_H
