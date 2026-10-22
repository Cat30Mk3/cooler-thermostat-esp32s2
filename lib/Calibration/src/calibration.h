#pragma once
// Two-point calibration (design section 8.5). Pure functions, no hardware access.

namespace calibration {

struct Linear {
  float gain;
  float offset;
};

// corrected = gain * nominal + offset. Defaults leave the value unchanged.
Linear defaults();

// Fits the line through two (nominal, reference) points. Returns false if the two
// nominal values are equal, which leaves no slope to fit.
bool twoPoint(float nominal1, float reference1, float nominal2, float reference2, Linear& out);

float apply(const Linear& c, float nominal);

// ACS712 current in amps from the sensor voltage after the divider, in mV.
float currentFromSensorMv(float sensorMv, float zeroMv);

}  // namespace calibration
