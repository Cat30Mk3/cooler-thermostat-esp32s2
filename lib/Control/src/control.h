#pragma once
// Cooler control logic (design section 4). Pure C++, no hardware calls.
// Call step() once per second with the current time in seconds.

#include <stdint.h>

#include "faults.h"

namespace control {

struct Settings {
  float minSetC;
  float maxSetC;
  float lowHardC;
  float highHardC;
  float lvcCutV;
  float lvcRestoreV;
  bool manualMode;  // false = AUTO, true = MANUAL
  bool manualOn;    // used only in MANUAL
};

struct Inputs {
  float tempC;        // last good, corrected temperature
  float tempRawC;     // last good, uncorrected reading (risk 18: low limit only)
  bool rawValid;      // tempRawC is from a good reading; if false, only tempC is checked
  bool sensorFault;   // from faults::SensorFaultCounter
  float volts;        // 12 V reading
  bool voltsValid;    // faults::isVoltsValid(volts)
  bool clockValid;    // faults::isClockValid(year)
  uint32_t nowS;      // seconds, monotonic
  bool bootDone;      // false until boot checks have finished
  bool wdtLatched;    // watchdog latch set (D-75): forces OFF, shows code 8
  Settings settings;
};

struct Output {
  bool coolerOn;
  faults::AlarmMask alarms;
};

class Controller {
 public:
  Output step(const Inputs& in);
  bool lvcTripped() const { return lvcTripped_; }

 private:
  void updateLvc(const Inputs& in, uint32_t deltaS);
  void updateHighTemp(const Inputs& in, uint32_t deltaS);
  void updateFailToCool(bool newOn, const Inputs& in, uint32_t deltaS);

  bool on_ = false;
  bool haveLast_ = false;
  uint32_t lastS_ = 0;
  bool lvcTripped_ = false;
  uint32_t lvcLowS_ = 0;
  uint32_t lvcHighS_ = 0;
  uint32_t highS_ = 0;
  float ftcRefC_ = 0.0f;
  uint32_t ftcS_ = 0;
  bool ftcAlarm_ = false;
};

}  // namespace control
