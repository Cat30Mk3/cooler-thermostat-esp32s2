#include "wdt_latch.h"

#include "config.h"

namespace wdt_latch {

Write Latch::begin(bool stored, bool taskWdtReset) {
  latched_ = stored || taskWdtReset;
  if (taskWdtReset && !stored) return Write::kSet;
  return Write::kNone;
}

Write Latch::tick(uint32_t uptimeMs) {
  if (latched_ && uptimeMs >= cfg::kWdtLatchClearMs) {
    latched_ = false;
    return Write::kClear;
  }
  return Write::kNone;
}

void GapMonitor::feed(uint32_t nowMs) {
  if (started_) {
    const uint32_t gapMs = nowMs - lastMs_;
    if (gapMs > worstMs_) worstMs_ = gapMs;
  }
  started_ = true;
  lastMs_ = nowMs;
}

}  // namespace wdt_latch
