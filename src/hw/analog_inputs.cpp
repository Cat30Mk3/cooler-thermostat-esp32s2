#include "analog_inputs.h"

#include <Arduino.h>

#include "config.h"

namespace analog_inputs {

void begin() {
  analogSetPinAttenuation(cfg::kPinVoltage12, ADC_6db);
  analogSetPinAttenuation(cfg::kPinAcsCurrent, ADC_11db);
}

float meanMv(uint8_t pin) {
  uint32_t sum = 0;
  for (uint8_t i = 0; i < cfg::kAdcSamples; ++i) sum += analogReadMilliVolts(pin);
  return static_cast<float>(sum) / cfg::kAdcSamples;
}

}  // namespace analog_inputs
