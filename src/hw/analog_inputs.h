#pragma once
// ADC inputs for the 12 V divider and the ACS712 current output (design sections 1 and 3).

#include <stdint.h>

namespace analog_inputs {

// 12 V sense uses 6 dB attenuation (D-45). The ACS712 channel uses 11 dB.
void begin();

// Mean of cfg::kAdcSamples calibrated readings on pin, in millivolts at the pin.
float meanMv(uint8_t pin);

}  // namespace analog_inputs
