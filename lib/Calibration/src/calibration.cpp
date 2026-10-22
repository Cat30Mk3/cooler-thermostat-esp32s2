#include "calibration.h"

#include <math.h>

#include "config.h"

namespace calibration {

namespace {
constexpr float kMinSpan = 1e-6f;
}  // namespace

Linear defaults() { return Linear{1.0f, 0.0f}; }

bool twoPoint(float nominal1, float reference1, float nominal2, float reference2, Linear& out) {
  const float span = nominal2 - nominal1;
  if (fabsf(span) < kMinSpan) return false;
  out.gain = (reference2 - reference1) / span;
  out.offset = reference1 - out.gain * nominal1;
  return true;
}

float apply(const Linear& c, float nominal) { return c.gain * nominal + c.offset; }

float currentFromSensorMv(float sensorMv, float zeroMv) {
  return (sensorMv - zeroMv) / cfg::kAcsSensitivityMvPerA;
}

}  // namespace calibration
