#include "alarm_led.h"

#include "config.h"

namespace alarm_led {

namespace {

constexpr uint8_t kMaxCode = 31;  // bit positions in AlarmMask

constexpr uint32_t blinkCycleMs() { return cfg::kAlarmBlinkOnMs + cfg::kAlarmBlinkOffMs; }

// One code: k blinks, then the pause. Each blink includes its own off time.
constexpr uint32_t codeSegmentMs(uint8_t code) {
  return static_cast<uint32_t>(code) * blinkCycleMs() + cfg::kAlarmPauseMs;
}

}  // namespace

bool ledOn(faults::AlarmMask mask, uint32_t tMs) {
  if (mask == 0u) return false;

  uint32_t cycleMs = 0;
  for (uint8_t code = 1; code <= kMaxCode; ++code) {
    if (faults::alarmActive(mask, code)) cycleMs += codeSegmentMs(code);
  }

  uint32_t t = tMs % cycleMs;
  for (uint8_t code = 1; code <= kMaxCode; ++code) {
    if (!faults::alarmActive(mask, code)) continue;
    const uint32_t blinksMs = static_cast<uint32_t>(code) * blinkCycleMs();
    const uint32_t segMs = codeSegmentMs(code);
    if (t < segMs) {
      if (t >= blinksMs) return false;  // pause
      return (t % blinkCycleMs()) < cfg::kAlarmBlinkOnMs;
    }
    t -= segMs;
  }
  return false;
}

}  // namespace alarm_led
