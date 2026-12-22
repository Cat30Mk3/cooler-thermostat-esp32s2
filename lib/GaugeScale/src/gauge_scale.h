#pragma once
// Main page gauge scale (enhancement 002). Pure math, so it runs in the native tests.

namespace gauge_scale {

// Pointer angle in degrees, clockwise from 12 o'clock. lowHardC maps to the start of the arc,
// highHardC to the end. Values outside the range are clamped to the ends of the arc.
// Returns the start angle if the range is empty.
float angleDeg(float valueC, float lowHardC, float highHardC);

}  // namespace gauge_scale
