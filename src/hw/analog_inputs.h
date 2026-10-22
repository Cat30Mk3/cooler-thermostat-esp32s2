#pragma once
// ADC inputs for the 12 V divider and the ACS712 current output (design sections 1 and 3).

#include <stdint.h>

namespace analog_inputs {

// 12 V divider uses 6 dB (finer steps). ACS712 output uses 11 dB (wider range). See D-65.
void begin();

// Mean of cfg::kAdcSamples calibrated readings on pin, in millivolts at the pin.
float meanMv(uint8_t pin);

}  // namespace analog_inputs
