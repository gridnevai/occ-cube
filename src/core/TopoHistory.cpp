#include "core/TopoHistory.h"

#include <BRepBuilderAPI_MakeShape.hxx>
#include <Standard_Failure.hxx>
#include <TopExp.hxx>
#include <TopTools_IndexedMapOfShape.hxx>
#include <TopTools_ListOfShape.hxx>
#include <TopoDS.hxx>

#include <QJsonArray>
#include <QJsonObject>
#include <QString>

namespace occad
{
namespace
{
TopoName makeBaseName(Id theFeatureId, TopAbs_ShapeEnum theType, int theIndex)
{
  const char aType = theType == TopAbs_VERTEX  ? 'V'
                     : theType == TopAbs_EDGE    ? 'E'
                     : theType == TopAbs_FACE    ? 'F'
                     : theType == TopAbs_SOLID   ? 'S'
                     : theType == TopAbs_SHELL   ? 'H'
                                                 : 'X';
  return "F" + std::to_string(theFeatureId) + ":" + aType + std::to_string(theIndex);
}

bool sameShapeInMap(const TopoDS_Shape& theShape, const TopTools_IndexedMapOfShape& theMap)
{
  for (Standard_Integer i = 1; i <= theMap.Extent(); ++i)
  {
    if (theMap(i).IsSame(theShape))
    {
      return true;
    }
  }
  return false;
}

using ShapeMaps = std::map<TopAbs_ShapeEnum, TopTools_IndexedMapOfShape>;

ShapeMaps mapSubShapes(const TopoDS_Shape& theShape)
{
  ShapeMaps aMaps;
  for (const TopAbs_ShapeEnum aType : {TopAbs_VERTEX, TopAbs_EDGE, TopAbs_FACE,
                                       TopAbs_SHELL, TopAbs_SOLID})
  {
    TopTools_IndexedMapOfShape aMap;
    TopExp::MapShapes(theShape, aType, aMap);
    aMaps[aType] = aMap;
  }
  return aMaps;
}

bool belongsToOutput(const TopoDS_Shape& theShape, const ShapeMaps& theMaps)
{
  const auto anIt = theMaps.find(theShape.ShapeType());
  return anIt != theMaps.end() && sameShapeInMap(theShape, anIt->second);
}

void addNewBaseNames(Id theFeatureId, const TopoDS_Shape& theOutputShape,
                     TopoNameMap& theOutputNames)
{
  ShapeMaps aNamedShapes;
  for (const auto& [aName, aShapes] : theOutputNames.entries())
  {
    (void)aName;
    for (const TopoDS_Shape& aShape : aShapes)
    {
      aNamedShapes[aShape.ShapeType()].Add(aShape);
    }
  }

  for (const TopAbs_ShapeEnum aType : {TopAbs_VERTEX, TopAbs_EDGE, TopAbs_FACE,
                                       TopAbs_SHELL, TopAbs_SOLID})
  {
    TopTools_IndexedMapOfShape aMap;
    TopExp::MapShapes(theOutputShape, aType, aMap);
    TopTools_IndexedMapOfShape& aNamed = aNamedShapes[aType];
    for (Standard_Integer i = 1; i <= aMap.Extent(); ++i)
    {
      if (!aNamed.Contains(aMap(i)))
      {
        theOutputNames.add(makeBaseName(theFeatureId, aType, i), aMap(i));
        aNamed.Add(aMap(i));
      }
    }
  }
}
} // namespace

void TopoNameMap::add(const TopoName& theName, const TopoDS_Shape& theShape)
{
  if (theName.empty() || theShape.IsNull())
  {
    return;
  }
  std::vector<TopoDS_Shape>& aShapes = myEntries[theName];
  for (const TopoDS_Shape& aShape : aShapes)
  {
    if (aShape.IsSame(theShape))
    {
      return;
    }
  }
  aShapes.push_back(theShape);
}

void TopoNameMap::merge(const TopoNameMap& theOther)
{
  for (const auto& [aName, aShapes] : theOther.myEntries)
  {
    for (const auto& aShape : aShapes)
    {
      add(aName, aShape);
    }
  }
}

const std::vector<TopoDS_Shape>* TopoNameMap::find(const TopoName& theName) const
{
  const auto anIt = myEntries.find(theName);
  return anIt == myEntries.end() ? nullptr : &anIt->second;
}

TopoDS_Shape TopoNameMap::first(const TopoName& theName) const
{
  const auto* aShapes = find(theName);
  if (!aShapes || aShapes->empty())
  {
    return {};
  }
  return aShapes->front();
}

TopoName TopoNameMap::nameOf(const TopoDS_Shape& theShape) const
{
  if (theShape.IsNull())
  {
    return {};
  }
  for (const auto& [aName, aShapes] : myEntries)
  {
    for (const auto& aShape : aShapes)
    {
      if (aShape.IsSame(theShape))
      {
        return aName;
      }
    }
  }
  return {};
}

void assignBaseNames(Id theFeatureId, const TopoDS_Shape& theShape, TopoNameMap& theNames)
{
  if (theShape.IsNull())
  {
    return;
  }
  for (const TopAbs_ShapeEnum aType : {TopAbs_VERTEX, TopAbs_EDGE, TopAbs_FACE,
                                       TopAbs_SHELL, TopAbs_SOLID})
  {
    TopTools_IndexedMapOfShape aMap;
    TopExp::MapShapes(theShape, aType, aMap);
    for (Standard_Integer i = 1; i <= aMap.Extent(); ++i)
    {
      theNames.add(makeBaseName(theFeatureId, aType, i), aMap(i));
    }
  }
}

void propagateNames(BRepBuilderAPI_MakeShape& theHistory,
                    const TopoDS_Shape& theOutputShape,
                    Id theFeatureId,
                    const TopoNameMap& theInputNames,
                    TopoNameMap& theOutputNames)
{
  if (theOutputShape.IsNull())
  {
    return;
  }

  const ShapeMaps anOutputMaps = mapSubShapes(theOutputShape);
  for (const auto& [aName, aShapes] : theInputNames.entries())
  {
    for (const auto& anInput : aShapes)
    {
      if (anInput.IsNull())
      {
        continue;
      }

      try
      {
        if (theHistory.IsDeleted(anInput))
        {
          continue;
        }
      }
      catch (const Standard_Failure&)
      {
        continue;
      }

      bool isPropagated = false;
      const auto propagate = [&](const TopTools_ListOfShape& theShapes)
      {
        for (const TopoDS_Shape& aShape : theShapes)
        {
          // Имя ребра не должно переходить на грань скругления и т.п.:
          // историческая ссылка сохраняет тип подэлемента.
          if (!aShape.IsNull() && aShape.ShapeType() == anInput.ShapeType()
              && belongsToOutput(aShape, anOutputMaps))
          {
            theOutputNames.add(aName, aShape);
            isPropagated = true;
          }
        }
      };
      try
      {
        propagate(theHistory.Modified(anInput));
        propagate(theHistory.Generated(anInput));
      }
      catch (const Standard_Failure&)
      {
        // Часть истории может отсутствовать; ниже сработает запасной путь.
      }
      if (isPropagated)
      {
        continue;
      }

      // Неизменённый элемент: ищем тот же TShape в результате.
      if (belongsToOutput(anInput, anOutputMaps))
      {
        theOutputNames.add(aName, anInput);
      }
    }
  }

  // Новые элементы (пересечения, фаски и т.п.) получают имена по фиче и индексу.
  addNewBaseNames(theFeatureId, theOutputShape, theOutputNames);
}

namespace
{
const char* shapeTypeCode(TopAbs_ShapeEnum theType)
{
  switch (theType)
  {
  case TopAbs_VERTEX: return "V";
  case TopAbs_EDGE: return "E";
  case TopAbs_FACE: return "F";
  case TopAbs_SHELL: return "H";
  case TopAbs_SOLID: return "S";
  default: return "";
  }
}

TopAbs_ShapeEnum shapeTypeFromCode(const QString& theCode)
{
  if (theCode == QStringLiteral("V")) return TopAbs_VERTEX;
  if (theCode == QStringLiteral("E")) return TopAbs_EDGE;
  if (theCode == QStringLiteral("F")) return TopAbs_FACE;
  if (theCode == QStringLiteral("H")) return TopAbs_SHELL;
  if (theCode == QStringLiteral("S")) return TopAbs_SOLID;
  return TopAbs_SHAPE;
}
} // namespace

QJsonArray topoNamesToJson(const TopoNameMap& theNames, const TopoDS_Shape& theShape)
{
  QJsonArray aNames;
  if (theShape.IsNull())
  {
    return aNames;
  }

  for (const auto& [aName, aShapes] : theNames.entries())
  {
    QJsonArray aReferences;
    for (const TopoDS_Shape& aSubShape : aShapes)
    {
      if (aSubShape.IsNull())
      {
        continue;
      }
      const char* aCode = shapeTypeCode(aSubShape.ShapeType());
      if (!aCode[0])
      {
        continue;
      }
      TopTools_IndexedMapOfShape aMap;
      TopExp::MapShapes(theShape, aSubShape.ShapeType(), aMap);
      for (Standard_Integer i = 1; i <= aMap.Extent(); ++i)
      {
        if (aMap(i).IsSame(aSubShape))
        {
          QJsonObject aReference;
          aReference["type"] = QString::fromLatin1(aCode);
          aReference["index"] = i;
          aReferences.append(aReference);
          break;
        }
      }
    }
    if (!aReferences.isEmpty())
    {
      QJsonObject aEntry;
      aEntry["name"] = QString::fromStdString(aName);
      aEntry["shapes"] = aReferences;
      aNames.append(aEntry);
    }
  }
  return aNames;
}

void topoNamesFromJson(const QJsonArray& theJson, const TopoDS_Shape& theShape,
                       TopoNameMap& theNames)
{
  if (theShape.IsNull())
  {
    return;
  }
  for (const QJsonValue& aValue : theJson)
  {
    const QJsonObject anEntry = aValue.toObject();
    const std::string aName = anEntry.value("name").toString().toStdString();
    if (aName.empty())
    {
      continue;
    }
    for (const QJsonValue& aReferenceValue : anEntry.value("shapes").toArray())
    {
      const QJsonObject aReference = aReferenceValue.toObject();
      const TopAbs_ShapeEnum aType =
          shapeTypeFromCode(aReference.value("type").toString());
      const int anIndex = aReference.value("index").toInt();
      if (aType == TopAbs_SHAPE || anIndex <= 0)
      {
        continue;
      }
      TopTools_IndexedMapOfShape aMap;
      TopExp::MapShapes(theShape, aType, aMap);
      if (anIndex <= aMap.Extent())
      {
        theNames.add(aName, aMap(anIndex));
      }
    }
  }
}

void propagateUnchanged(const TopoDS_Shape& theInputShape,
                        const TopoDS_Shape& theOutputShape,
                        Id theFeatureId,
                        const TopoNameMap& theInputNames,
                        TopoNameMap& theOutputNames)
{
  if (theOutputShape.IsNull())
  {
    return;
  }

  const ShapeMaps anOutputMaps = mapSubShapes(theOutputShape);
  for (const auto& [aName, aShapes] : theInputNames.entries())
  {
    for (const auto& aShape : aShapes)
    {
      if (!aShape.IsNull() && belongsToOutput(aShape, anOutputMaps))
      {
        theOutputNames.add(aName, aShape);
      }
    }
  }
  (void)theInputShape;
  addNewBaseNames(theFeatureId, theOutputShape, theOutputNames);
}

} // namespace occad
