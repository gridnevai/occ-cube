#include "core/Body.h"
#include "core/Document.h"
#include "core/FeatureRegistry.h"
#include "core/OcafUndo.h"
#include "core/RebuildContext.h"
#include "core/features/BoxFeature.h"
#include "core/features/FilletFeature.h"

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
} // namespace

int main()
{
  using namespace occad;

  Document aDocument("Undo");
  Body& aBody = aDocument.addBody("Куб");
  auto aBox = FeatureRegistry::instance().create(BoxFeature::kTypeId,
                                                 aDocument.nextId());
  aBody.addFeature(std::move(aBox));

  OcafUndo anUndo;
  check(anUndo.push(aDocument, "до скругления"), "снимок Undo не создался");
  check(anUndo.canUndo(), "Undo недоступен после снимка");

  auto aFillet = FeatureRegistry::instance().create(FilletFeature::kTypeId,
                                                     aDocument.nextId());
  aFillet->parameters().set("radius", 3.0);
  aBody.addFeature(std::move(aFillet));

  QString aLabel;
  QString anError;
  std::unique_ptr<Document> anUndone = anUndo.undo(aDocument, &aLabel, &anError);
  check(anUndone != nullptr, "Undo не сработал: " + anError.toStdString());
  check(aLabel == QStringLiteral("до скругления"), "метка Undo неверна");
  check(anUndo.canRedo(), "Redo недоступен после Undo");
  if (anUndone)
  {
    check(!anUndone->bodies().empty(), "после Undo нет тела");
    if (!anUndone->bodies().empty())
    {
      check(anUndone->bodies().front()->features().size() == 1,
            "после Undo осталась лишняя операция");
    }
  }

  if (anUndone)
  {
    std::unique_ptr<Document> aRedone = anUndo.redo(*anUndone, &aLabel, &anError);
    check(aRedone != nullptr, "Redo не сработал: " + anError.toStdString());
    if (aRedone && !aRedone->bodies().empty())
    {
      check(aRedone->bodies().front()->features().size() == 2,
            "после Redo не восстановилась операция");
    }
  }

  if (myFailures != 0)
  {
    std::cerr << myFailures << " проверок не пройдено" << std::endl;
    return 1;
  }
  std::cout << "Все проверки OCAF Undo/Redo пройдены" << std::endl;
  return 0;
}
