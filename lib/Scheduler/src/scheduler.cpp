#include "scheduler.h"

namespace scheduler {

PeriodicTask::PeriodicTask(uint32_t periodMs, uint32_t nowMs) : periodMs_(periodMs), lastMs_(nowMs) {}

bool PeriodicTask::due(uint32_t nowMs) {
  // Unsigned subtraction keeps this correct across the 2^32 wrap.
  if (nowMs - lastMs_ < periodMs_) return false;
  lastMs_ = nowMs;
  return true;
}

}  // namespace scheduler
