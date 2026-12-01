#pragma once

// Заглушка FreeCAD Base/Console.h для автономной сборки planegcs.
// Логирование решателя не нужно приложению.

namespace Base
{
class ConsoleStream
{
public:
  template<typename... Args>
  void log(const char*, Args&&...) const
  {
  }

  template<typename... Args>
  void warning(const char*, Args&&...) const
  {
  }
};

inline ConsoleStream& Console()
{
  static ConsoleStream theConsole;
  return theConsole;
}
} // namespace Base
