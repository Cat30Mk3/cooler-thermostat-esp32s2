#include "faults.h"

#include <math.h>

#include "config.h"

namespace faults {

namespace {

constexpr const char* kShortNames[] = {"",          "SENSOR",  "LVC",       "TEMP-LOW", "TEMP-HIGH",
                                       "FAIL-TO-COOL", "CLOCK", "VOLTAGE",   "WDT-LATCH"};
constexpr const char* kTitles[] = {"",
                                   "Temperature sensor fault",
                                   "Low voltage cutoff",
                                   "Temperature below low limit",
                                   "Temperature above high limit",
                                   "Cooler not cooling",
                                   "Clock fault",
                                   "12 V supply out of range",
                                   "Watchdog reset latched"};
constexpr uint8_t kNameCount = sizeof(kShortNames) / sizeof(kShortNames[0]);

}  // namespace

const char* alarmName(uint8_t code) {
  return code < kNameCount ? kShortNames[code] : "";
}

const char* alarmTitle(uint8_t code) {
  return code < kNameCount ? kTitles[code] : "";
}

bool isTempReadValid(float tempC) {
  if (!isfinite(tempC)) return false;
  if (tempC == cfg::kTempDisconnectedC) return false;  // CRC error or no response
  if (tempC == cfg::kTempPowerOnC) return false;       // power-on value, never converted
  return tempC >= cfg::kTempValidMinC && tempC <= cfg::kTempValidMaxC;
}

bool isVoltsValid(float volts) {
  if (!isfinite(volts)) return false;
  return volts >= cfg::kVoltsValidMin && volts <= cfg::kVoltsValidMax;
}

bool isCurrentValid(float amps) {
  if (!isfinite(amps)) return false;
  return fabsf(amps) <= cfg::kCurrentValidMaxA;
}

bool isClockValid(int year) {
  return year >= cfg::kClockMinYear;
}

void SensorFaultCounter::report(bool readValid) {
  if (readValid) {
    bad_ = 0;
  } else if (bad_ < 255) {
    ++bad_;
  }
}

bool SensorFaultCounter::faulted() const {
  return bad_ >= cfg::kSensorFaultReads;
}

uint8_t SensorFaultCounter::badCount() const {
  return bad_;
}

}  // namespace faults
