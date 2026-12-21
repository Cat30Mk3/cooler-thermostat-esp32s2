#pragma once
// Startup success indicator (enhancement 001). Stateless: the output depends only on the
// time and the time initialization finished, so it can be sampled directly in tests.

#include <stdint.h>

namespace startup_indicator {

// True while the indicator owns the red and yellow LEDs: from initDoneMs for kStartupHoldMs.
bool active(uint32_t nowMs, uint32_t initDoneMs);

// Red is on in the first step, yellow in the third step, both off in the second and fourth.
bool redOn(uint32_t nowMs, uint32_t initDoneMs);
bool yellowOn(uint32_t nowMs, uint32_t initDoneMs);

}  // namespace startup_indicator
