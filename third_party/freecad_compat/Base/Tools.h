#pragma once

// Заглушка FreeCAD Base/Tools.h: planegcs использует только TimeElapsed
// для замера времени решения.

#include <chrono>

namespace Base
{
struct TimeElapsed
{
  std::chrono::steady_clock::time_point start = std::chrono::steady_clock::now();

  static double diffTimeF(const TimeElapsed& theStart, const TimeElapsed& theEnd)
  {
    return std::chrono::duration<double>(theEnd.start - theStart.start).count();
  }
};
} // namespace Base
