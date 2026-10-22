#pragma once
// Periodic task timing (design section 3). Wrap-safe for millis() at 2^32.

#include <stdint.h>

namespace scheduler {

class PeriodicTask {
 public:
  // The first run is due one period after nowMs.
  PeriodicTask(uint32_t periodMs, uint32_t nowMs);

  // True once per period. A late caller gets one run, not a catch-up burst.
  bool due(uint32_t nowMs);

 private:
  uint32_t periodMs_;
  uint32_t lastMs_;
};

}  // namespace scheduler
