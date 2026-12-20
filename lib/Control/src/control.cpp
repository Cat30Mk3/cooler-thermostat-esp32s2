#include "control.h"

#include "config.h"

namespace control {

Output Controller::step(const Inputs& in) {
  const uint32_t deltaS = haveLast_ ? (in.nowS - lastS_) : 0u;
  haveLast_ = true;
  lastS_ = in.nowS;

  updateLvc(in, deltaS);
  updateHighTemp(in, deltaS);

  // Precedence (section 4.2): first matching row sets the output and the alarm.
  const Settings& s = in.settings;
  bool want = on_;
  faults::AlarmMask primary = 0u;
  bool forceOff = false;

  if (!in.bootDone) {
    forceOff = true;
  } else if (in.sensorFault) {
    forceOff = true;
    primary = faults::alarmBit(faults::kAlarmSensor);
  } else if (!in.voltsValid) {
    forceOff = true;
    primary = faults::alarmBit(faults::kAlarmVoltage);
  } else if (lvcTripped_) {
    forceOff = true;
    primary = faults::alarmBit(faults::kAlarmLvc);
  } else if (in.tempC < s.lowHardC || (in.rawValid && in.tempRawC < s.lowHardC)) {
    forceOff = true;
    primary = faults::alarmBit(faults::kAlarmTempLow);
  } else if (s.manualMode) {
    want = s.manualOn;
  } else {
    // Hysteresis: on at or above maxSet, off at or below minSet, otherwise hold.
    if (on_) {
      want = !(in.tempC <= s.minSetC);
    } else {
      want = in.tempC >= s.maxSetC;
    }
  }
  // The latch forces OFF in every mode and does not replace the primary alarm,
  // so a sensor or voltage alarm still shows alongside code 8.
  if (in.wdtLatched) forceOff = true;
  if (forceOff) want = false;

  updateFailToCool(want, in, deltaS);
  on_ = want;

  // Overlays (alarm only, do not change the output).
  faults::AlarmMask alarms = primary;
  if (in.wdtLatched) alarms |= faults::alarmBit(faults::kAlarmWatchdogLatch);
  if (highS_ >= cfg::kHighTempAlarmS) alarms |= faults::alarmBit(faults::kAlarmTempHigh);
  if (ftcAlarm_) alarms |= faults::alarmBit(faults::kAlarmFailToCool);
  if (!in.clockValid) alarms |= faults::alarmBit(faults::kAlarmClock);

  return Output{on_, alarms};
}

void Controller::updateLvc(const Inputs& in, uint32_t deltaS) {
  // Timers hold while the reading is invalid (section 4.3).
  if (!in.voltsValid) return;

  if (in.volts < in.settings.lvcCutV) {
    lvcLowS_ += deltaS;
  } else {
    lvcLowS_ = 0;
  }
  if (in.volts >= in.settings.lvcRestoreV) {
    lvcHighS_ += deltaS;
  } else {
    lvcHighS_ = 0;
  }

  if (!lvcTripped_ && lvcLowS_ >= cfg::kLvcDebounceS) {
    lvcTripped_ = true;
    lvcHighS_ = 0;
  } else if (lvcTripped_ && lvcHighS_ >= cfg::kLvcDebounceS) {
    lvcTripped_ = false;
    lvcLowS_ = 0;
  }
}

void Controller::updateHighTemp(const Inputs& in, uint32_t deltaS) {
  if (in.tempC > in.settings.highHardC) {
    highS_ += deltaS;
  } else {
    highS_ = 0;
  }
}

void Controller::updateFailToCool(bool newOn, const Inputs& in, uint32_t deltaS) {
  // Cooler OFF clears the alarm and the timer (section 4.5).
  if (!newOn) {
    ftcAlarm_ = false;
    ftcS_ = 0;
    return;
  }
  // OFF to ON: start the reference and the timer.
  if (!on_) {
    ftcRefC_ = in.tempC;
    ftcS_ = 0;
    ftcAlarm_ = false;
    return;
  }
  // At or below maxSet the box is in range and a slow pull-down is expected, so the timer
  // and the alarm do not run. The reference follows the temperature for the next check.
  if (in.tempC <= in.settings.maxSetC) {
    ftcRefC_ = in.tempC;
    ftcS_ = 0;
    ftcAlarm_ = false;
    return;
  }
  // A fall of at least kFailToCoolDropC restarts the reference and the timer.
  if (ftcRefC_ - in.tempC >= cfg::kFailToCoolDropC) {
    ftcRefC_ = in.tempC;
    ftcS_ = 0;
    ftcAlarm_ = false;
    return;
  }
  ftcS_ += deltaS;
  if (ftcS_ >= cfg::kFailToCoolS) ftcAlarm_ = true;
}

}  // namespace control
