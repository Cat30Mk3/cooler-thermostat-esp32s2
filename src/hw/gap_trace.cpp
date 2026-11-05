#include "gap_trace.h"

#if GAP_TRACE

#include <Arduino.h>

namespace gap_trace {

namespace {
uint32_t g_passStartMs = 0;
uint32_t g_lastMarkMs = 0;
uint32_t g_worstMs = 0;
const char* g_worstStep = "";
}  // namespace

void beginPass(uint32_t nowMs) {
  g_passStartMs = nowMs;
  g_lastMarkMs = nowMs;
  g_worstMs = 0;
  g_worstStep = "";
}

// Charges the time since the previous mark to the step that just ran.
void mark(const char* step, uint32_t nowMs) {
  const uint32_t spent = nowMs - g_lastMarkMs;
  if (spent > g_worstMs) {
    g_worstMs = spent;
    g_worstStep = step;
  }
  g_lastMarkMs = nowMs;
}

void endPass(const char* step, uint32_t nowMs) {
  mark(step, nowMs);
  const uint32_t passMs = nowMs - g_passStartMs;
  if (passMs >= cfg::kGapTraceMs) {
    Serial.printf("GAP-TRACE pass=%lu ms slowest=%s %lu ms\n", static_cast<unsigned long>(passMs),
                  g_worstStep, static_cast<unsigned long>(g_worstMs));
  }
}

}  // namespace gap_trace

#endif  // GAP_TRACE
