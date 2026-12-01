#include "core/ShapeIO.h"
#include "core/Log.h"

#include <BRepBuilderAPI_Sewing.hxx>
#include <DESTEP_Parameters.hxx>
#include <BRepBuilderAPI_Transform.hxx>
#include <BRepMesh_IncrementalMesh.hxx>
#include <BRepTools.hxx>
#include <BRep_Builder.hxx>
#include <IFSelect_ReturnStatus.hxx>
#include <IGESControl_Reader.hxx>
#include <IGESControl_Writer.hxx>
#include <IGESData_IGESModel.hxx>
#include <UnitsMethods.hxx>
#include <STEPControl_Reader.hxx>
#include <STEPControl_StepModelType.hxx>
#include <STEPCAFControl_Reader.hxx>
#include <STEPControl_Writer.hxx>
#include <Standard_Failure.hxx>
#include <StlAPI_Reader.hxx>
#include <StlAPI_Writer.hxx>
#include <TDataStd_Name.hxx>
#include <TDF_LabelSequence.hxx>
#include <TDocStd_Document.hxx>
#include <TColStd_HSequenceOfExtendedString.hxx>
#include <XCAFDoc_ColorTool.hxx>
#include <XCAFDoc_DocumentTool.hxx>
#include <XCAFDoc_LayerTool.hxx>
#include <XCAFDoc_ShapeTool.hxx>
#include <TColStd_SequenceOfAsciiString.hxx>
#include <TopoDS_Compound.hxx>
#include <gp_Pnt.hxx>
#include <Quantity_Color.hxx>
#include <TCollection_ExtendedString.hxx>
#include <gp_Trsf.hxx>

#include <QByteArray>
#include <QString>

#include <algorithm>
#include <cmath>
#include <sstream>
#include <string>
#include <vector>

namespace occad
{
namespace
{
QString failureText(const Standard_Failure& theFailure)
{
  return QString::fromUtf8(theFailure.GetMessageString());
}

TopoDS_Shape scaleShape(const TopoDS_Shape& theShape, double theFactor)
{
  if (theShape.IsNull() || std::abs(theFactor - 1.0) <= 1.0e-15)
  {
    return theShape;
  }
  gp_Trsf aTransform;
  aTransform.SetScale(gp_Pnt(0.0, 0.0, 0.0), theFactor);
  BRepBuilderAPI_Transform aMover(theShape, aTransform, Standard_True);
  if (!aMover.IsDone() || aMover.Shape().IsNull())
  {
    return theShape;
  }
  return aMover.Shape();
}

TopoDS_Shape sewShape(const TopoDS_Shape& theShape, double theTolerance)
{
  if (theShape.IsNull() || theTolerance <= 0.0)
  {
    return theShape;
  }
  try
  {
    BRepBuilderAPI_Sewing aSewing(theTolerance);
    aSewing.Add(theShape);
    aSewing.Perform();
    const TopoDS_Shape aSewed = aSewing.SewedShape();
    return aSewed.IsNull() ? theShape : aSewed;
  }
  catch (const Standard_Failure&)
  {
    return theShape;
  }
}

TopoDS_Shape mergeShapes(const std::vector<TopoDS_Shape>& theShapes)
{
  if (theShapes.empty())
  {
    return {};
  }
  if (theShapes.size() == 1)
  {
    return theShapes.front();
  }
  TopoDS_Compound aCompound;
  BRep_Builder aBuilder;
  aBuilder.MakeCompound(aCompound);
  for (const TopoDS_Shape& aShape : theShapes)
  {
    if (!aShape.IsNull())
    {
      aBuilder.Add(aCompound, aShape);
    }
  }
  return aCompound;
}

double stepUnitScaleToMillimeters(const char* theUnitName)
{
  if (!theUnitName)
  {
    return 1.0;
  }
  const QString aName = QString::fromLatin1(theUnitName).trimmed().toLower();
  if (aName.isEmpty())
  {
    return 1.0;
  }
  if (aName.contains(QStringLiteral("micro")))
  {
    return 0.001;
  }
  if (aName.contains(QStringLiteral("milli")) || aName == QStringLiteral("mm"))
  {
    return 1.0;
  }
  if (aName.contains(QStringLiteral("centi")) || aName == QStringLiteral("cm"))
  {
    return 10.0;
  }
  if (aName.contains(QStringLiteral("deci")) || aName == QStringLiteral("dm"))
  {
    return 100.0;
  }
  if (aName.contains(QStringLiteral("inch")) || aName == QStringLiteral("in"))
  {
    return 25.4;
  }
  if (aName.contains(QStringLiteral("foot")) || aName == QStringLiteral("feet")
      || aName == QStringLiteral("ft"))
  {
    return 304.8;
  }
  if (aName.contains(QStringLiteral("metre")) || aName.contains(QStringLiteral("meter"))
      || aName == QStringLiteral("m"))
  {
    return 1000.0;
  }
  return 1.0;
}

std::vector<TopoDS_Shape> postProcessImport(std::vector<TopoDS_Shape> theShapes,
                                             const ImportOptions& theOptions,
                                             double theDetectedScale)
{
  if (theShapes.empty())
  {
    return theShapes;
  }

  const double aScale = theOptions.overrideUnit
                            ? millimetersPerUnit(theOptions.unit)
                            : theDetectedScale;

  if (theOptions.mergeRoots)
  {
    TopoDS_Shape aMerged = mergeShapes(theShapes);
    aMerged = scaleShape(aMerged, aScale);
    if (theOptions.sew)
    {
      aMerged = sewShape(aMerged, theOptions.sewingTolerance);
    }
    return aMerged.IsNull() ? std::vector<TopoDS_Shape>{}
                            : std::vector<TopoDS_Shape>{aMerged};
  }

  for (TopoDS_Shape& aShape : theShapes)
  {
    aShape = scaleShape(aShape, aScale);
    if (theOptions.sew)
    {
      aShape = sewShape(aShape, theOptions.sewingTolerance);
    }
  }
  return theShapes;
}

bool writeStepImpl(const TopoDS_Shape& theShape, const QString& thePath,
                   const StepExportOptions& theOptions, QString* theError)
{
  if (theShape.IsNull())
  {
    if (theError)
    {
      *theError = QStringLiteral("Нет геометрии для экспорта STEP");
    }
    return false;
  }
  try
  {
    const TopoDS_Shape aShapeToWrite =
        scaleShape(theShape, unitsPerMillimeter(theOptions.unit));

    DESTEP_Parameters aParams;
    switch (theOptions.unit)
    {
    case LengthUnit::Centimeter:
      aParams.WriteUnit = UnitsMethods_LengthUnit_Centimeter;
      break;
    case LengthUnit::Meter:
      aParams.WriteUnit = UnitsMethods_LengthUnit_Meter;
      break;
    case LengthUnit::Inch:
      aParams.WriteUnit = UnitsMethods_LengthUnit_Inch;
      break;
    case LengthUnit::Millimeter:
      aParams.WriteUnit = UnitsMethods_LengthUnit_Millimeter;
      break;
    }
    if (theOptions.schema == "AP203")
    {
      aParams.WriteSchema = DESTEP_Parameters::WriteMode_StepSchema_AP203;
    }
    else if (theOptions.schema == "AP242DIS")
    {
      aParams.WriteSchema = DESTEP_Parameters::WriteMode_StepSchema_AP242DIS;
    }
    else
    {
      aParams.WriteSchema = DESTEP_Parameters::WriteMode_StepSchema_AP214IS;
    }

    STEPControl_Writer aWriter;
    if (aWriter.Transfer(aShapeToWrite, STEPControl_AsIs, aParams) != IFSelect_RetDone)
    {
      if (theError)
      {
        *theError = QStringLiteral("STEP: не удалось передать форму в writer");
      }
      return false;
    }
    if (aWriter.Write(thePath.toUtf8().constData()) != IFSelect_RetDone)
    {
      if (theError)
      {
        *theError = QStringLiteral("STEP: ошибка записи файла");
      }
      return false;
    }
    return true;
  }
  catch (const Standard_Failure& theFailure)
  {
    if (theError)
    {
      *theError = failureText(theFailure);
    }
    return false;
  }
}

std::vector<TopoDS_Shape> readStepImpl(const QString& thePath,
                                       const ImportOptions& theOptions,
                                       QString* theError)
{
  std::vector<TopoDS_Shape> aShapes;
  try
  {
    STEPControl_Reader aReader;
    if (aReader.ReadFile(thePath.toUtf8().constData()) != IFSelect_RetDone)
    {
      if (theError)
      {
        *theError = QStringLiteral("STEP: не удалось прочитать файл");
      }
      return aShapes;
    }
    TColStd_SequenceOfAsciiString aLengthUnits;
    TColStd_SequenceOfAsciiString anAngleUnits;
    TColStd_SequenceOfAsciiString aSolidAngleUnits;
    aReader.FileUnits(aLengthUnits, anAngleUnits, aSolidAngleUnits);
    const double aDetectedScale =
        aLengthUnits.IsEmpty() ? 1.0
                               : stepUnitScaleToMillimeters(aLengthUnits.First().ToCString());

    aReader.TransferRoots();
    for (int i = 1; i <= aReader.NbShapes(); ++i)
    {
      const TopoDS_Shape aShape = aReader.Shape(i);
      if (!aShape.IsNull())
      {
        aShapes.push_back(aShape);
      }
    }
    if (aShapes.empty())
    {
      if (theError)
      {
        *theError = QStringLiteral("STEP: в файле нет геометрии");
      }
      return aShapes;
    }
    return postProcessImport(std::move(aShapes), theOptions, aDetectedScale);
  }
  catch (const Standard_Failure& theFailure)
  {
    if (theError)
    {
      *theError = failureText(theFailure);
    }
    return {};
  }
}

bool writeIgesImpl(const TopoDS_Shape& theShape, const QString& thePath,
                   const IgesExportOptions& theOptions, QString* theError)
{
  if (theShape.IsNull())
  {
    if (theError)
    {
      *theError = QStringLiteral("Нет геометрии для экспорта IGES");
    }
    return false;
  }
  try
  {
    const TopoDS_Shape aShapeToWrite =
        scaleShape(theShape, unitsPerMillimeter(theOptions.unit));
    IGESControl_Writer aWriter(lengthUnitId(theOptions.unit), 1);
    if (!aWriter.AddShape(aShapeToWrite))
    {
      if (theError)
      {
        *theError = QStringLiteral("IGES: не удалось добавить форму");
      }
      return false;
    }
    if (!aWriter.Write(thePath.toUtf8().constData()))
    {
      if (theError)
      {
        *theError = QStringLiteral("IGES: ошибка записи файла");
      }
      return false;
    }
    return true;
  }
  catch (const Standard_Failure& theFailure)
  {
    if (theError)
    {
      *theError = failureText(theFailure);
    }
    return false;
  }
}

std::vector<TopoDS_Shape> readIgesImpl(const QString& thePath,
                                       const ImportOptions& theOptions,
                                       QString* theError)
{
  std::vector<TopoDS_Shape> aShapes;
  try
  {
    IGESControl_Reader aReader;
    if (aReader.ReadFile(thePath.toUtf8().constData()) != IFSelect_RetDone)
    {
      if (theError)
      {
        *theError = QStringLiteral("IGES: не удалось прочитать файл");
      }
      return aShapes;
    }
    double aDetectedScale = 1.0;
    if (!aReader.IGESModel().IsNull())
    {
      const IGESData_GlobalSection& aSection =
          aReader.IGESModel()->GlobalSection();
      const int aUnitFlag = aSection.UnitFlag();
      if (aUnitFlag >= 1 && aUnitFlag <= 11)
      {
        aDetectedScale = UnitsMethods::GetLengthFactorValue(aUnitFlag);
      }
      else if (aSection.UnitValue() > 0.0)
      {
        aDetectedScale = aSection.UnitValue();
      }
    }

    aReader.TransferRoots();
    for (int i = 1; i <= aReader.NbShapes(); ++i)
    {
      const TopoDS_Shape aShape = aReader.Shape(i);
      if (!aShape.IsNull())
      {
        aShapes.push_back(aShape);
      }
    }
    if (aShapes.empty())
    {
      if (theError)
      {
        *theError = QStringLiteral("IGES: в файле нет геометрии");
      }
      return aShapes;
    }
    return postProcessImport(std::move(aShapes), theOptions, aDetectedScale);
  }
  catch (const Standard_Failure& theFailure)
  {
    if (theError)
    {
      *theError = failureText(theFailure);
    }
    return {};
  }
}
QString extendedToString(const TCollection_ExtendedString& theText)
{
  return QString::fromUtf16(reinterpret_cast<const char16_t*>(theText.ToExtString()));
}

void appendLayers(const Handle(XCAFDoc_LayerTool)& theLayerTool, const TDF_Label& theLabel,
                  std::vector<std::string>& theLayers)
{
  if (theLayerTool.IsNull())
  {
    return;
  }
  const Handle(TColStd_HSequenceOfExtendedString) aNames =
      theLayerTool->GetLayers(theLabel);
  if (aNames.IsNull())
  {
    return;
  }
  for (Standard_Integer i = 1; i <= aNames->Length(); ++i)
  {
    const std::string aLayer = extendedToString(aNames->Value(i)).toStdString();
    if (!aLayer.empty()
        && std::find(theLayers.begin(), theLayers.end(), aLayer) == theLayers.end())
    {
      theLayers.push_back(aLayer);
    }
  }
}

void collectLayers(const Handle(XCAFDoc_ShapeTool)& theShapeTool,
                   const Handle(XCAFDoc_LayerTool)& theLayerTool,
                   const TDF_Label& theLabel, std::vector<std::string>& theLayers)
{
  appendLayers(theLayerTool, theLabel, theLayers);
  TDF_LabelSequence aComponents;
  if (XCAFDoc_ShapeTool::GetComponents(theLabel, aComponents, Standard_True))
  {
    for (Standard_Integer i = 1; i <= aComponents.Length(); ++i)
    {
      appendLayers(theLayerTool, aComponents.Value(i), theLayers);
    }
  }
}

bool getLabelColor(const TDF_Label& theLabel, Quantity_Color& theColor)
{
  return XCAFDoc_ColorTool::GetColor(theLabel, XCAFDoc_ColorGen, theColor)
         || XCAFDoc_ColorTool::GetColor(theLabel, XCAFDoc_ColorSurf, theColor)
         || XCAFDoc_ColorTool::GetColor(theLabel, XCAFDoc_ColorCurv, theColor);
}

bool findColorRecursive(const Handle(XCAFDoc_ShapeTool)& theShapeTool,
                        const TDF_Label& theLabel, Quantity_Color& theColor)
{
  if (getLabelColor(theLabel, theColor))
  {
    return true;
  }
  TDF_LabelSequence aComponents;
  if (XCAFDoc_ShapeTool::GetComponents(theLabel, aComponents, Standard_True))
  {
    for (Standard_Integer i = 1; i <= aComponents.Length(); ++i)
    {
      if (getLabelColor(aComponents.Value(i), theColor))
      {
        return true;
      }
    }
  }
  return false;
}

std::vector<ImportedShapeInfo> readStepMetadataImpl(
    const QString& thePath, const ImportOptions& theOptions, QString* theError)
{
  std::vector<ImportedShapeInfo> aResult;
  try
  {
    STEPCAFControl_Reader aReader;
    aReader.SetColorMode(Standard_True);
    aReader.SetLayerMode(Standard_True);
    aReader.SetNameMode(Standard_True);
    if (aReader.ReadFile(thePath.toUtf8().constData()) != IFSelect_RetDone)
    {
      if (theError)
      {
        *theError = QStringLiteral("STEP: не удалось прочитать файл");
      }
      return aResult;
    }

    TColStd_SequenceOfAsciiString aLengthUnits;
    TColStd_SequenceOfAsciiString anAngleUnits;
    TColStd_SequenceOfAsciiString aSolidAngleUnits;
    aReader.ChangeReader().FileUnits(aLengthUnits, anAngleUnits, aSolidAngleUnits);
    const double aDetectedScale =
        aLengthUnits.IsEmpty()
            ? 1.0
            : stepUnitScaleToMillimeters(aLengthUnits.First().ToCString());

    Handle(TDocStd_Document) aDocument = new TDocStd_Document("BinXCAF");
    if (!aReader.Transfer(aDocument))
    {
      if (theError)
      {
        *theError = QStringLiteral("STEP: не удалось перенести геометрию в XCAF");
      }
      return aResult;
    }

    const Handle(XCAFDoc_ShapeTool) aShapeTool =
        XCAFDoc_DocumentTool::ShapeTool(aDocument->Main());
    const Handle(XCAFDoc_ColorTool) aColorTool =
        XCAFDoc_DocumentTool::ColorTool(aDocument->Main());
    const Handle(XCAFDoc_LayerTool) aLayerTool =
        XCAFDoc_DocumentTool::LayerTool(aDocument->Main());
    if (aShapeTool.IsNull())
    {
      if (theError)
      {
        *theError = QStringLiteral("STEP: в XCAF-документе нет ShapeTool");
      }
      return aResult;
    }

    TDF_LabelSequence aLabels;
    aShapeTool->GetFreeShapes(aLabels);
    if (aLabels.IsEmpty())
    {
      aShapeTool->GetShapes(aLabels);
    }

    const double aScale =
        theOptions.overrideUnit ? millimetersPerUnit(theOptions.unit) : aDetectedScale;
    for (Standard_Integer i = 1; i <= aLabels.Length(); ++i)
    {
      const TDF_Label aLabel = aLabels.Value(i);
      ImportedShapeInfo anInfo;
      anInfo.shape = aShapeTool->GetShape(aLabel);
      if (anInfo.shape.IsNull())
      {
        continue;
      }

      Quantity_Color aColor;
      if (findColorRecursive(aShapeTool, aLabel, aColor))
      {
        anInfo.hasColor = true;
        // XCAF хранит линейные RGB; в документе и интерфейсе — sRGB.
        anInfo.red = Quantity_Color::Convert_LinearRGB_To_sRGB(aColor.Red());
        anInfo.green = Quantity_Color::Convert_LinearRGB_To_sRGB(aColor.Green());
        anInfo.blue = Quantity_Color::Convert_LinearRGB_To_sRGB(aColor.Blue());
      }
      collectLayers(aShapeTool, aLayerTool, aLabel, anInfo.layers);
      anInfo.shape = scaleShape(anInfo.shape, aScale);
      if (theOptions.sew)
      {
        anInfo.shape = sewShape(anInfo.shape, theOptions.sewingTolerance);
      }
      aResult.push_back(std::move(anInfo));
    }

    if (aResult.empty())
    {
      if (theError)
      {
        *theError = QStringLiteral("STEP: в файле нет геометрии");
      }
      return aResult;
    }

    if (theOptions.mergeRoots && aResult.size() > 1)
    {
      std::vector<TopoDS_Shape> aShapes;
      aShapes.reserve(aResult.size());
      for (const ImportedShapeInfo& anInfo : aResult)
      {
        aShapes.push_back(anInfo.shape);
      }
      ImportedShapeInfo aMerged;
      aMerged.shape = mergeShapes(aShapes);
      std::vector<std::string>& aLayers = aMerged.layers;
      for (const ImportedShapeInfo& anInfo : aResult)
      {
        for (const std::string& aLayer : anInfo.layers)
        {
          if (std::find(aLayers.begin(), aLayers.end(), aLayer) == aLayers.end())
          {
            aLayers.push_back(aLayer);
          }
        }
      }
      if (aResult.front().hasColor)
      {
        aMerged.hasColor = true;
        aMerged.red = aResult.front().red;
        aMerged.green = aResult.front().green;
        aMerged.blue = aResult.front().blue;
      }
      aResult = {std::move(aMerged)};
    }
    return aResult;
  }
  catch (const Standard_Failure& theFailure)
  {
    if (theError)
    {
      *theError = failureText(theFailure);
    }
    return {};
  }
}
} // namespace

const char* lengthUnitId(LengthUnit theUnit)
{
  switch (theUnit)
  {
  case LengthUnit::Centimeter: return "CM";
  case LengthUnit::Meter: return "M";
  case LengthUnit::Inch: return "INCH";
  case LengthUnit::Millimeter: break;
  }
  return "MM";
}

double millimetersPerUnit(LengthUnit theUnit)
{
  switch (theUnit)
  {
  case LengthUnit::Centimeter: return 10.0;
  case LengthUnit::Meter: return 1000.0;
  case LengthUnit::Inch: return 25.4;
  case LengthUnit::Millimeter: break;
  }
  return 1.0;
}

double unitsPerMillimeter(LengthUnit theUnit)
{
  return 1.0 / millimetersPerUnit(theUnit);
}

QString shapeToBase64(const TopoDS_Shape& theShape)
{
  std::ostringstream aStream;
  BRepTools::Write(theShape, aStream);
  const std::string aData = aStream.str();
  const QByteArray aBytes(aData.data(), static_cast<int>(aData.size()));
  return QString::fromLatin1(aBytes.toBase64());
}

TopoDS_Shape shapeFromBase64(const QString& theText)
{
  const QByteArray aBytes = QByteArray::fromBase64(theText.toLatin1());
  std::istringstream aStream(std::string(aBytes.constData(),
                                         static_cast<std::size_t>(aBytes.size())));
  TopoDS_Shape aShape;
  BRep_Builder aBuilder;
  try
  {
    BRepTools::Read(aShape, aStream, aBuilder);
  }
  catch (const Standard_Failure& theFailure)
  {
    qCWarning(occadLog) << "Не удалось прочитать BREP-кэш:" << failureText(theFailure);
    return {};
  }
  return aShape;
}

bool writeStep(const TopoDS_Shape& theShape, const QString& thePath, QString* theError)
{
  return writeStepImpl(theShape, thePath, StepExportOptions{}, theError);
}

bool writeStep(const TopoDS_Shape& theShape, const QString& thePath,
               const StepExportOptions& theOptions, QString* theError)
{
  return writeStepImpl(theShape, thePath, theOptions, theError);
}

std::vector<TopoDS_Shape> readStep(const QString& thePath, QString* theError)
{
  return readStepImpl(thePath, ImportOptions{}, theError);
}

std::vector<TopoDS_Shape> readStep(const QString& thePath,
                                   const ImportOptions& theOptions,
                                   QString* theError)
{
  return readStepImpl(thePath, theOptions, theError);
}

std::vector<ImportedShapeInfo> readStepWithMetadata(
    const QString& thePath, const ImportOptions& theOptions, QString* theError)
{
  return readStepMetadataImpl(thePath, theOptions, theError);
}

bool writeIges(const TopoDS_Shape& theShape, const QString& thePath, QString* theError)
{
  return writeIgesImpl(theShape, thePath, IgesExportOptions{}, theError);
}

bool writeIges(const TopoDS_Shape& theShape, const QString& thePath,
               const IgesExportOptions& theOptions, QString* theError)
{
  return writeIgesImpl(theShape, thePath, theOptions, theError);
}

std::vector<TopoDS_Shape> readIges(const QString& thePath, QString* theError)
{
  return readIgesImpl(thePath, ImportOptions{}, theError);
}

std::vector<TopoDS_Shape> readIges(const QString& thePath,
                                   const ImportOptions& theOptions,
                                   QString* theError)
{
  return readIgesImpl(thePath, theOptions, theError);
}

bool writeBrep(const TopoDS_Shape& theShape, const QString& thePath, QString* theError)
{
  if (theShape.IsNull())
  {
    if (theError)
    {
      *theError = QStringLiteral("Нет геометрии для экспорта BREP");
    }
    return false;
  }
  try
  {
    if (!BRepTools::Write(theShape, thePath.toUtf8().constData()))
    {
      if (theError)
      {
        *theError = QStringLiteral("BREP: ошибка записи файла");
      }
      return false;
    }
    return true;
  }
  catch (const Standard_Failure& theFailure)
  {
    if (theError)
    {
      *theError = failureText(theFailure);
    }
    return false;
  }
}

TopoDS_Shape readBrep(const QString& thePath, QString* theError)
{
  TopoDS_Shape aShape;
  BRep_Builder aBuilder;
  try
  {
    if (!BRepTools::Read(aShape, thePath.toUtf8().constData(), aBuilder)
        || aShape.IsNull())
    {
      if (theError)
      {
        *theError = QStringLiteral("BREP: не удалось прочитать файл");
      }
      return {};
    }
  }
  catch (const Standard_Failure& theFailure)
  {
    if (theError)
    {
      *theError = failureText(theFailure);
    }
    return {};
  }
  return aShape;
}

bool writeStl(const TopoDS_Shape& theShape, const QString& thePath, QString* theError)
{
  return writeStl(theShape, thePath, StlExportOptions{}, theError);
}

bool writeStl(const TopoDS_Shape& theShape, const QString& thePath,
              const StlExportOptions& theOptions, QString* theError)
{
  if (theShape.IsNull())
  {
    if (theError)
    {
      *theError = QStringLiteral("Нет геометрии для экспорта STL");
    }
    return false;
  }
  try
  {
    const double aScale = unitsPerMillimeter(theOptions.unit);
    const TopoDS_Shape aShapeToWrite = scaleShape(theShape, aScale);
    const double aLinearDeflection =
        std::max(1.0e-6, theOptions.linearDeflection * aScale);
    const double anAngularDeflection =
        std::max(1.0e-6, theOptions.angularDeflectionDegrees * 3.14159265358979323846
                             / 180.0);
    BRepMesh_IncrementalMesh aMesher(aShapeToWrite, aLinearDeflection, Standard_False,
                                     anAngularDeflection, Standard_True);
    StlAPI_Writer aWriter;
    aWriter.ASCIIMode() = theOptions.ascii ? Standard_True : Standard_False;
    if (!aWriter.Write(aShapeToWrite, thePath.toUtf8().constData()))
    {
      if (theError)
      {
        *theError = QStringLiteral("STL: ошибка записи файла");
      }
      return false;
    }
    return true;
  }
  catch (const Standard_Failure& theFailure)
  {
    if (theError)
    {
      *theError = failureText(theFailure);
    }
    return false;
  }
}

TopoDS_Shape readStl(const QString& thePath, QString* theError)
{
  return readStl(thePath, ImportOptions{}, theError);
}

TopoDS_Shape readStl(const QString& thePath, const ImportOptions& theOptions,
                     QString* theError)
{
  TopoDS_Shape aShape;
  try
  {
    StlAPI_Reader aReader;
    if (!aReader.Read(aShape, thePath.toUtf8().constData()) || aShape.IsNull())
    {
      if (theError)
      {
        *theError = QStringLiteral("STL: не удалось прочитать файл");
      }
      return {};
    }
    const std::vector<TopoDS_Shape> aProcessed =
        postProcessImport({aShape}, theOptions, 1.0);
    return aProcessed.empty() ? TopoDS_Shape{} : aProcessed.front();
  }
  catch (const Standard_Failure& theFailure)
  {
    if (theError)
    {
      *theError = failureText(theFailure);
    }
    return {};
  }
}

} // namespace occad
