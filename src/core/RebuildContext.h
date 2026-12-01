#ifndef OCCAD_REBUILDCONTEXT_H
#define OCCAD_REBUILDCONTEXT_H

#include "core/TopoHistory.h"
#include "core/Types.h"

#include <QString>

#include <atomic>
#include <functional>
#include <utility>

namespace occad
{
class Document;

//! Контекст перестроения: отмена и отчёты о прогрессе.
//! Передаётся в Feature::compute, чтобы долгие операции могли
//! остановиться и сообщить о состоянии интерфейсу.
class RebuildContext
{
public:
  using ProgressCallback = std::function<void(int percent, const QString& stage)>;

  RebuildContext() = default;
  explicit RebuildContext(ProgressCallback theCallback)
      : myProgress(std::move(theCallback))
  {
  }

  void setProgressCallback(ProgressCallback theCallback) { myProgress = std::move(theCallback); }

  void requestCancel() { myCancelled.store(true, std::memory_order_relaxed); }
  bool isCancelled() const { return myCancelled.load(std::memory_order_relaxed); }

  void reportProgress(int thePercent, const QString& theStage) const
  {
    if (myProgress)
    {
      myProgress(thePercent, theStage);
    }
  }

  //! Документ, в котором идёт перестроение (для ссылок между фичами).
  const Document* document() const { return myDocument; }
  void setDocument(const Document* theDocument) { myDocument = theDocument; }

  // --- История топологических имён -------------------------------------
  //! Перед вызовом Feature::compute: id фичи и карта имён входной формы.
  void beginFeature(Id theFeatureId, const TopoNameMap* theInputNames)
  {
    myFeatureId = theFeatureId;
    myInputNames = theInputNames;
    myOutputNames.clear();
    myHasOutputNames = false;
  }

  Id featureId() const { return myFeatureId; }
  const TopoNameMap* inputNames() const { return myInputNames; }

  //! Фича с историей сообщает карту имён своего результата.
  void setOutputNames(TopoNameMap theNames)
  {
    myOutputNames = std::move(theNames);
    myHasOutputNames = true;
  }
  bool hasOutputNames() const { return myHasOutputNames; }
  TopoNameMap takeOutputNames()
  {
    myHasOutputNames = false;
    return std::move(myOutputNames);
  }

private:
  std::atomic<bool> myCancelled{false};
  ProgressCallback myProgress;
  const Document* myDocument = nullptr;

  Id myFeatureId = InvalidId;
  const TopoNameMap* myInputNames = nullptr;
  TopoNameMap myOutputNames;
  bool myHasOutputNames = false;
};

} // namespace occad

#endif // OCCAD_REBUILDCONTEXT_H
