#include "core/Document.h"
#include "core/Sketch.h"

#include <BinDrivers.hxx>
#include <PCDM_ReaderStatus.hxx>
#include <TDataStd_Name.hxx>
#include <TDF_ChildIterator.hxx>
#include <TDocStd_Application.hxx>
#include <TDataStd_NamedData.hxx>

#include <QByteArray>
#include <QString>

#include <iostream>
#include <memory>
#include <sstream>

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

QString extToQString(const TCollection_ExtendedString& theText)
{
  return QString::fromUtf16(reinterpret_cast<const char16_t*>(theText.ToExtString()));
}

TDF_Label childByName(const TDF_Label& theParent, const char* theName)
{
  for (TDF_ChildIterator anIt(theParent); anIt.More(); anIt.Next())
  {
    Handle(TDataStd_Name) aName;
    if (anIt.Value().FindAttribute(TDataStd_Name::GetID(), aName) && !aName.IsNull()
        && extToQString(aName->Get()) == QString::fromLatin1(theName))
    {
      return anIt.Value();
    }
  }
  return {};
}
} // namespace

int main()
{
  using namespace occad;

  Document aDocument("OCAF-эскиз");
  Sketch& aSketch = aDocument.addSketch(
      "Сплайн и размеры",
      gp_Ax3(gp_Pnt(0.0, 0.0, 0.0), gp_Dir(0.0, 0.0, 1.0),
             gp_Dir(1.0, 0.0, 0.0)));
  const Id p0 = aSketch.addPoint(0.0, 0.0);
  const Id p1 = aSketch.addPoint(10.0, 10.0);
  const Id p2 = aSketch.addPoint(20.0, 0.0);
  const Id p3 = aSketch.addPoint(30.0, 10.0);
  const Id aSpline = aSketch.addSpline({p0, p1, p2, p3});
  const Id aCircle = aSketch.addCircle(15.0, -10.0, 5.0);
  const Id aRadius = aSketch.addRadius(aCircle, 7.0);
  const Id aDistance = aSketch.addDistance(p0, p3, 30.0);
  check(aSpline != InvalidId && aRadius != InvalidId && aDistance != InvalidId,
        "элементы эскиза не создались");

  QString anError;
  const QString anOcaf = aDocument.toOcafBase64(&anError);
  check(!anOcaf.isEmpty(), "OCAF-модель не сохранилась: " + anError.toStdString());
  std::unique_ptr<Document> aLoaded =
      Document::fromOcafBase64(anOcaf, &anError);
  check(aLoaded != nullptr, "OCAF-модель не загрузилась: " + anError.toStdString());
  if (aLoaded && !aLoaded->sketches().empty())
  {
    const Sketch& aLoadedSketch = *aLoaded->sketches().front();
    check(aLoadedSketch.splines().size() == 1, "сплайн потерялся в OCAF");
    if (!aLoadedSketch.splines().empty())
    {
      const auto& aPoints = aLoadedSketch.splines().front().points;
      check(aPoints.size() == 4, "у сплайна потеряны контрольные точки");
      check(aPoints.size() == 4 && aPoints[0] == p0 && aPoints[3] == p3,
            "идентификаторы контрольных точек сплайна не совпали");
    }
    bool hasRadius = false;
    bool hasDistance = false;
    for (const auto& aConstraint : aLoadedSketch.constraints())
    {
      hasRadius = hasRadius || aConstraint.type == Sketch::ConstraintType::Radius;
      hasDistance = hasDistance || aConstraint.type == Sketch::ConstraintType::Distance;
    }
    check(hasRadius, "размер радиуса потерялся в OCAF");
    check(hasDistance, "линейный размер потерялся в OCAF");
  }

  // Проверяем, что в OCAF действительно есть отдельные метки ControlPoints и Dimension.
  {
    const QByteArray aBytes = QByteArray::fromBase64(anOcaf.toLatin1());
    std::istringstream aStream(
        std::string(aBytes.constData(), static_cast<std::size_t>(aBytes.size())));
    Handle(TDocStd_Application) anApp = new TDocStd_Application();
    BinDrivers::DefineFormat(anApp);
    Handle(TDocStd_Document) aDoc;
    check(anApp->Open(aStream, aDoc) == PCDM_RS_OK && !aDoc.IsNull(),
          "OCAF-документ не открылся для проверки меток");
    if (!aDoc.IsNull())
    {
      const TDF_Label aModel = childByName(aDoc->Main(), "Model");
      const TDF_Label aSketches = childByName(aModel, "Sketches");
      const TDF_Label aSketchLabel = childByName(aSketches, "Sketch");
      const TDF_Label aSplines = childByName(aSketchLabel, "Splines");
      const TDF_Label aSplineLabel = childByName(aSplines, "Spline");
      check(!childByName(aSplineLabel, "ControlPoints").IsNull(),
            "в OCAF нет отдельной метки ControlPoints");
      const TDF_Label aConstraints = childByName(aSketchLabel, "Constraints");
      bool hasDimensionLabel = false;
      for (TDF_ChildIterator anIt(aConstraints); anIt.More(); anIt.Next())
      {
        if (!childByName(anIt.Value(), "Dimension").IsNull())
        {
          hasDimensionLabel = true;
        }
      }
      check(hasDimensionLabel, "в OCAF нет отдельной метки Dimension");
    }
  }

  if (myFailures != 0)
  {
    std::cerr << myFailures << " проверок не пройдено" << std::endl;
    return 1;
  }
  std::cout << "Все проверки OCAF-эскиза пройдены" << std::endl;
  return 0;
}
