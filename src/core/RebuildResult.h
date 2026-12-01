#ifndef OCCAD_REBUILDRESULT_H
#define OCCAD_REBUILDRESULT_H

#include <string>
#include <utility>

namespace occad
{
//! Результат перестроения тела или документа.
struct RebuildResult
{
  bool success = true;
  bool cancelled = false;
  std::string error;

  explicit operator bool() const { return success && !cancelled; }

  static RebuildResult failure(std::string message)
  {
    RebuildResult aResult;
    aResult.success = false;
    aResult.error = std::move(message);
    return aResult;
  }

  static RebuildResult cancel()
  {
    RebuildResult aResult;
    aResult.success = false;
    aResult.cancelled = true;
    aResult.error = "Операция отменена";
    return aResult;
  }
};

} // namespace occad

#endif // OCCAD_REBUILDRESULT_H
