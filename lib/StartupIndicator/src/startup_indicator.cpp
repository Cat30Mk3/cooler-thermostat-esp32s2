#include "startup_indicator.h"

#include "config.h"

namespace startup_indicator {

namespace {

constexpr uint32_t kCycleMs = 4u * cfg::kStartupStepMs;

// Position in the four-step cycle, counted from initDoneMs.
uint32_t stepOf(uint32_t nowMs, uint32_t initDoneMs) {
  return ((nowMs - initDoneMs) % kCycleMs) / cfg::kStartupStepMs;
}

}  // namespace

bool active(uint32_t nowMs, uint32_t initDoneMs) {
  // Unsigned subtraction: a time before initDoneMs wraps to a large value and reads as inactive.
  return (nowMs - initDoneMs) < cfg::kStartupHoldMs;
}

bool redOn(uint32_t nowMs, uint32_t initDoneMs) {
  return active(nowMs, initDoneMs) && stepOf(nowMs, initDoneMs) == 0u;
}

bool yellowOn(uint32_t nowMs, uint32_t initDoneMs) {
  return active(nowMs, initDoneMs) && stepOf(nowMs, initDoneMs) == 2u;
}

}  // namespace startup_indicator
