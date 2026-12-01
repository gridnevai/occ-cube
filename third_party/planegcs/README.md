# planegcs

Солвер геометрических ограничений из FreeCAD.

- Источник: https://github.com/FreeCAD/FreeCAD
- Каталог: `src/Mod/Sketcher/App/planegcs`
- Взято из ветки `main` (ноябрь 2026).
- Лицензия: **LGPL-2.1-or-later**, текст — в `LICENSE`.
- Изменения при вендоринге: в четырёх файлах include `../../SketcherGlobal.h`
  заменён на `"SketcherGlobal.h"` (локальная заглушка).
- Заглушки FreeCAD (`Base/Console.h`, `Base/Tools.h`, `FCConfig.h`,
  `boost_graph_adjacency_list.hpp`) лежат в `../freecad_compat`.
