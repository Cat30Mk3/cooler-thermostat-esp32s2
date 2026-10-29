#pragma once
// Alarm LED pattern (design section 7). Stateless: the output depends only on the
// alarm mask and the time, so it can be sampled directly in tests.

#include <stdint.h>

#include "faults.h"

namespace alarm_led {

// Active codes are shown in priority order (code 8 first, then 1 to 7), one cycle after
// another. Code k is k blinks (on/off), then a pause. An empty mask keeps the LED off.
bool ledOn(faults::AlarmMask mask, uint32_t tMs);

}  // namespace alarm_led
