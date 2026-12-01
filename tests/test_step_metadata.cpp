#include "core/Body.h"
#include "core/Document.h"
#include "core/FeatureRegistry.h"
#include "core/RebuildContext.h"
#include "core/ShapeIO.h"
#include "core/features/ImportedFeature.h"

#include <BRepPrimAPI_MakeBox.hxx>
#include <QFile>
#include <QTemporaryDir>
#include <Quantity_Color.hxx>
#include <STEPCAFControl_Writer.hxx>
#include <TDataStd_Name.hxx>
#include <TDF_LabelSequence.hxx>
#include <TDocStd_Document.hxx>
#include <XCAFDoc_ColorTool.hxx>
#include <XCAFDoc_DocumentTool.hxx>
#include <XCAFDoc_LayerTool.hxx>
#include <XCAFDoc_ShapeTool.hxx>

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

bool hasLayer(const std::vector<std::string>& theLayers, const std::string& theName)
{
  for (const std::string& aLayer : theLayers)
  {
    if (aLayer == theName)
    {
      return true;
    }
  }
  return false;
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

  // Готовим STEP-файл с цветом и слоем через XCAF.
  const TopoDS_Shape aBox =
      BRepPrimAPI_MakeBox(gp_Pnt(-20.0, -20.0, -20.0), 40.0, 40.0, 40.0).Shape();
  const QString aStepPath = aDir.filePath(QStringLiteral("colored.step"));
  {
    Handle(TDocStd_Document) aDocument = new TDocStd_Document("BinXCAF");
    Handle(XCAFDoc_ShapeTool) aShapeTool =
        XCAFDoc_DocumentTool::ShapeTool(aDocument->Main());
    const TDF_Label aLabel = aShapeTool->AddShape(aBox, Standard_False);
    TDataStd_Name::Set(aLabel, TCollection_ExtendedString("Цветная деталь"));

    Handle(XCAFDoc_ColorTool) aColorTool =
        XCAFDoc_DocumentTool::ColorTool(aDocument->Main());
    aColorTool->SetColor(aLabel, Quantity_Color(0.9, 0.2, 0.1, Quantity_TOC_sRGB),
                         XCAFDoc_ColorGen);

    Handle(XCAFDoc_LayerTool) aLayerTool =
        XCAFDoc_DocumentTool::LayerTool(aDocument->Main());
    aLayerTool->SetLayer(aLabel, TCollection_ExtendedString("Layer A"));

    STEPCAFControl_Writer aWriter;
    aWriter.SetColorMode(Standard_True);
    aWriter.SetLayerMode(Standard_True);
    aWriter.SetNameMode(Standard_True);
    check(aWriter.Perform(aDocument, aStepPath.toUtf8().constData()),
          "цветной STEP не записался");
  }

  QString anError;
  const auto aInfos = readStepWithMetadata(aStepPath, ImportOptions{}, &anError);
  check(aInfos.size() == 1, "STEP с метаданными не прочитался: "
                                + anError.toStdString());
  if (aInfos.size() != 1)
  {
    return 1;
  }
  {
    check(aInfos.front().hasColor, "цвет STEP не импортирован");
    check(isNear(aInfos.front().red, 0.9, 0.02), "красный канал цвета неверен");
    check(isNear(aInfos.front().green, 0.2, 0.02), "зелёный канал цвета неверен");
    check(isNear(aInfos.front().blue, 0.1, 0.02), "синий канал цвета неверен");
    check(hasLayer(aInfos.front().layers, "Layer A"), "слой STEP не импортирован");
  }

  // Цвет и слои сохраняются в документе.
  Document aDocument("Цвета и слои");
  Body& aBody = aDocument.addBody("Импорт");
  auto aFeature = FeatureRegistry::instance().create(ImportedFeature::kTypeId,
                                                      aDocument.nextId());
  aFeature->parameters().set("bodyId", static_cast<double>(aBody.id()));
  aFeature->parameters().set("format", std::string("step"));
  aFeature->parameters().set("source", aStepPath.toStdString());
  aBody.addFeature(std::move(aFeature));
  aBody.setCachedShape(aInfos.front().shape);
  aBody.setColor(aInfos.front().red, aInfos.front().green, aInfos.front().blue);
  aBody.setLayers(aInfos.front().layers);

  RebuildContext aContext;
  check(aDocument.rebuild(aContext).success, "импортированное тело не построилось");
  check(aBody.hasColor(), "цвет тела не установлен");
  check(!aBody.layers().empty(), "слои тела не установлены");

  const QString aDocPath = aDir.filePath(QStringLiteral("colored.occcad"));
  check(aDocument.save(aDocPath, &anError),
        "документ с цветом не сохранился: " + anError.toStdString());
  std::unique_ptr<Document> aLoaded = Document::load(aDocPath, &anError);
  check(aLoaded != nullptr, "документ с цветом не загрузился: "
                                + anError.toStdString());
  if (aLoaded && !aLoaded->bodies().empty())
  {
    const Body* aLoadedBody = aLoaded->bodies().front().get();
    check(aLoadedBody->hasColor(), "цвет тела потерялся в JSON");
    check(isNear(aLoadedBody->colorRed(), 0.9, 0.02), "красный канал потерялся");
    check(hasLayer(aLoadedBody->layers(), "Layer A"), "слой потерялся в JSON");
  }

  if (myFailures != 0)
  {
    std::cerr << myFailures << " проверок не пройдено" << std::endl;
    return 1;
  }
  std::cout << "Все проверки цветов и слоёв STEP пройдены" << std::endl;
  return 0;
}
