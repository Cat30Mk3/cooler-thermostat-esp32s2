#pragma once
// Watchdog latch state (design section 6.3, D-75). Pure logic: the caller supplies the
// stored NVS flag, whether the last reset was a task watchdog, and the uptime. The caller
// performs the NVS write that this logic asks for.

#include <stdint.h>

namespace wdt_latch {

enum class Write : uint8_t {
  kNone,
  kSet,    // store the flag (task watchdog reset while the flag was clear)
  kClear,  // clear the flag (1 min continuous uptime while latched)
};

class Latch {
 public:
  // Call once at boot, before any I2C use. stored: the NVS flag. taskWdtReset: the reset
  // reason was a task watchdog. Returns kSet only for the first reset of an event.
  Write begin(bool stored, bool taskWdtReset);

  // Call with the uptime since boot in ms. Returns kClear once, when the latch clears.
  Write tick(uint32_t uptimeMs);

  bool latched() const { return latched_; }

 private:
  bool latched_ = false;
};

// Longest interval between watchdog feeds since boot, in ms (RAM only, B1-20 margin).
class GapMonitor {
 public:
  // Call at each feed with millis(). Unsigned subtraction keeps the gap correct across wrap.
  void feed(uint32_t nowMs);

  uint32_t worstMs() const { return worstMs_; }

 private:
  bool started_ = false;
  uint32_t lastMs_ = 0;
  uint32_t worstMs_ = 0;
};

}  // namespace wdt_latch
