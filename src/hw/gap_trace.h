// Temporary loop-gap trace (D-90). Marks split one loop pass into steps. A pass that takes
// longer than cfg::kGapTraceMs prints its slowest step. Compiled out unless GAP_TRACE is 1.
#pragma once

#include <stdint.h>

#include "config.h"

namespace gap_trace {

#if GAP_TRACE
void beginPass(uint32_t nowMs);
void mark(const char* step, uint32_t nowMs);
void endPass(const char* step, uint32_t nowMs);

#define GAP_BEGIN() ::gap_trace::beginPass(millis())
#define GAP_MARK(step) ::gap_trace::mark((step), millis())
#define GAP_END(step) ::gap_trace::endPass((step), millis())
#else
#define GAP_BEGIN() ((void)0)
#define GAP_MARK(step) ((void)0)
#define GAP_END(step) ((void)0)
#endif

}  // namespace gap_trace
