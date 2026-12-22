#include "gauge_scale.h"

#include "config.h"

namespace gauge_scale {

float angleDeg(float valueC, float lowHardC, float highHardC) {
  if (!(highHardC > lowHardC)) return cfg::kGaugeStartDeg;
  float f = (valueC - lowHardC) / (highHardC - lowHardC);
  if (!(f > 0.0f)) f = 0.0f;  // also catches NaN
  if (f > 1.0f) f = 1.0f;
  return cfg::kGaugeStartDeg + f * cfg::kGaugeSweepDeg;
}

}  // namespace gauge_scale
