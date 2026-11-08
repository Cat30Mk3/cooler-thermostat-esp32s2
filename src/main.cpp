// Phase 1 firmware: boot sequence (design 6.2), periodic tasks (design 3) and the
// control loop. Hardware access lives in src/hw; the control logic is in lib/Control.

#include <Arduino.h>
#include <Wire.h>

#include "alarm_led.h"
#include "ap_session.h"
#include "calibration.h"
#include "config.h"
#include "control.h"
#include "faults.h"
#include "hw/analog_inputs.h"
#include "hw/app_state.h"
#include "hw/board_io.h"
#include "hw/clock_rtc.h"
#include "hw/nvs_store.h"
#include "hw/serial_cli.h"
#include "hw/temp_sensor.h"
#include "hw/web_portal.h"
#include "scheduler.h"
#include "settings.h"
#include "timezone.h"
#include "wdt_latch.h"

namespace {

app::Live g_live{};
NvsStore g_store;
ClockRtc g_clock;
TempSensor g_sensor;
control::Controller g_controller;
serial_cli::Console g_console(g_live, g_store, g_clock);
ap_session::Session g_apSession;
web_portal::Portal g_portal(g_live, g_apSession, g_store, g_clock);

scheduler::PeriodicTask g_adcTask(cfg::kAdcPeriodMs, 0);
scheduler::PeriodicTask g_clockTask(cfg::kClockPeriodMs, 0);
scheduler::PeriodicTask g_controlTask(cfg::kControlPeriodMs, 0);
scheduler::PeriodicTask g_energyTask(cfg::kEnergyPeriodMs, 0);
scheduler::PeriodicTask g_alarmTask(cfg::kAlarmLedPeriodMs, 0);
scheduler::PeriodicTask g_statusTask(cfg::kSerialStatusPeriodMs, 0);
wdt_latch::Latch g_wdtLatch;
wdt_latch::GapMonitor g_feedGap;
#ifdef TEST_BUILD
// Heartbeat LED is TEST-build only (D-74).
scheduler::PeriodicTask g_heartbeatTask(cfg::kHeartbeatPeriodMs, 0);
bool g_heartbeatOn = false;
#endif

control::Settings controlSettings(const settings::Values& s) {
  return control::Settings{s.minSetC, s.maxSetC, s.lowHardC, s.highHardC,
                           s.lvcCutV, s.lvcRestoreV, s.manualMode, s.manualOn};
}

// The latch flag is stored as "1" (set) or "0" (clear) under cfg::kWdtLatchNvsKey.
bool storeWdtLatch(bool on) { return g_store.write(cfg::kWdtLatchNvsKey, on ? "1" : "0"); }

void updateClock() {
  g_live.clockPresent = g_clock.present();
  g_live.clockValid = false;
  DateTime t;
  if (g_clock.read(t)) {
    g_live.clockNow = t;
    g_live.clockValid = faults::isClockValid(t.year());
  }
}

void updateAnalog() {
  const float voltMv = analog_inputs::meanMv(cfg::kPinVoltage12);
  g_live.voltNominal = voltMv / 1000.0f * cfg::kVoltageDivider;
  g_live.volts = calibration::apply(g_live.voltCal, g_live.voltNominal);
  g_live.voltsValid = faults::isVoltsValid(g_live.volts);

  const float acsMv = analog_inputs::meanMv(cfg::kPinAcsCurrent);
  g_live.ampNominal = calibration::currentFromSensorMv(acsMv * cfg::kAcsDivider, cfg::kAcsZeroNominalMv);
  g_live.amps = calibration::apply(g_live.ampCal, g_live.ampNominal);
  g_live.ampsValid = faults::isCurrentValid(g_live.amps);

#ifdef TEST_BUILD
  if (g_live.simActive) {
    g_live.volts = g_live.simVolts;
    g_live.voltsValid = true;
  }
#endif
}

void serviceSensor(uint32_t nowMs) {
  if (!g_sensor.service(nowMs)) return;
  g_live.rawTempC = g_sensor.lastRawC();
  g_live.rawValid = g_sensor.lastValid();
  if (g_sensor.lastValid()) {
    g_live.tempC = g_live.rawTempC + g_live.settings.tempOffsetC;
    g_live.haveGoodTemp = true;
  }
  g_live.sensorFault = g_sensor.faulted();
}

void runControl(uint32_t nowMs) {
  if (!g_live.bootDone && g_live.settingsLoaded && g_live.clockChecked &&
      (g_live.haveGoodTemp || g_live.sensorFault)) {
    g_live.bootDone = true;
    Serial.println("Boot checks complete; control active");
  }

  control::Inputs in{};
  in.tempC = g_live.tempC;
  in.tempRawC = g_live.rawTempC;
  in.rawValid = g_live.rawValid;
  in.sensorFault = g_live.sensorFault;
  in.volts = g_live.volts;
  in.voltsValid = g_live.voltsValid;
  in.clockValid = g_live.clockValid;
  in.nowS = nowMs / 1000u;
  in.bootDone = g_live.bootDone;
  in.settings = controlSettings(g_live.settings);
  in.wdtLatched = g_live.wdtLatched;

  g_live.out = g_controller.step(in);
  g_live.coolerOn = g_live.out.coolerOn;
  board_io::setCooler(g_live.coolerOn);
}

// Writes the energy totals to NVS. writeNow clears only after a successful write, so a
// failed reset write is retried on the next pass.
void flushEnergy(uint32_t nowS) {
  char text[cfg::kEnergyRecordCap];
  const size_t n = energy::encode(g_live.energyTotals, text, sizeof(text));
  if (n == 0 || !g_store.write(cfg::kEnergyNvsKey, text)) {
    Serial.println("WARNING: could not store energy totals");
    return;
  }
  g_live.energyTotals.writeNow = false;
  g_live.lastEnergyFlushS = nowS;
}

void runEnergy(uint32_t nowMs) {
  const uint32_t nowS = nowMs / 1000u;
  // Totals pause unless the clock, the 12 V reading and the current reading are all valid (A29).
  const bool valid = g_live.clockValid && g_live.voltsValid && g_live.ampsValid;
  // Energy days follow the local zone (design 10.1); the DS3231 itself holds UTC.
  const tzone::Parsed zone = tzone::load(g_live.settings.tzIndex);
  const uint32_t dayIndex =
      valid ? static_cast<uint32_t>(tzone::localDayIndex(static_cast<int64_t>(g_live.clockNow.unixtime()), zone))
            : 0u;
  // UTC unix time for the reset stamps; 0 when the clock is not valid.
  const uint32_t nowUtcS = valid ? static_cast<uint32_t>(g_live.clockNow.unixtime()) : 0u;
  const float powerW = g_live.volts * g_live.amps;
  // Measured elapsed time, so a late pass integrates the time it actually covered.
  // Unsigned subtraction keeps this correct across the 2^32 ms wrap.
  float dtS = 0.0f;
  if (g_live.energyTickSeen) {
    dtS = static_cast<float>(nowMs - g_live.lastEnergyTickMs) / 1000.0f;
  }
  g_live.lastEnergyTickMs = nowMs;
  g_live.energyTickSeen = true;
  energy::tick(g_live.energyTotals, valid, dayIndex, g_live.coolerOn, powerW, dtS, nowUtcS);

  if (g_live.energyTotals.writeNow || energy::flushDue(nowS, g_live.lastEnergyFlushS, cfg::kEnergyFlushS)) {
    flushEnergy(nowS);
  }
}

}  // namespace

void setup() {
  // Gate LOW before anything else (design 6.2).
  board_io::driveSafeOutputs();
  Serial.begin(115200);
  const uint32_t t0 = millis();
  while (!Serial && millis() - t0 < cfg::kSerialWaitMs) delay(10);
  board_io::startWatchdog();

  Serial.println();
  Serial.printf("Cooler controller %s\n", cfg::kFwVersion);
  Serial.printf("Reset reason: %s\n", board_io::resetReasonText());

  g_live.settings = settings::defaults();
  g_live.settingsLoaded = g_store.begin();
  if (g_live.settingsLoaded) {
    g_live.bootWarning = settings::load(g_store, g_live.settings);
  } else {
    Serial.println("NVS open failed: defaults in use, control stays off");
  }
  if (g_live.bootWarning) {
    Serial.println("WARNING: a stored setting was invalid; defaults in use (see get)");
  }
  // Baseline for the web Save/Cancel logic and the pending-change count.
  g_live.savedSettings = g_live.settings;
  loadCalibration(g_store, g_live.voltCal, g_live.ampCal);

  // Energy totals (Phase 3). A missing record is a normal first boot; a stored record that
  // fails to decode is reported and the totals start from zero.
  energy::init(g_live.energyTotals);
  char energyText[cfg::kEnergyRecordCap];
  if (g_live.settingsLoaded && g_store.read(cfg::kEnergyNvsKey, energyText, sizeof(energyText)) &&
      !energy::decode(energyText, g_live.energyTotals)) {
    Serial.println("WARNING: stored energy totals invalid; totals start from zero");
  }

  // Watchdog latch (D-75). Read before any I2C use, so a DS3231 or bus fault cannot hide it.
  // The reset reason sets the latch on the first task-watchdog reset of an event only.
  char latchText[2] = {0};
  const bool storedLatch = g_live.settingsLoaded &&
                           g_store.read(cfg::kWdtLatchNvsKey, latchText, sizeof(latchText)) &&
                           latchText[0] == '1';
  // "latch SET" prints once per event, only when the flag is written to NVS.
  // "latch active" prints on later boots while the stored flag is still set.
  const bool setNow =
      g_wdtLatch.begin(storedLatch, board_io::resetWasTaskWatchdog()) == wdt_latch::Write::kSet;
  if (setNow) {
    if (storeWdtLatch(true)) {
      Serial.println("Watchdog latch SET (NVS written): cooler held OFF, alarm code 8 (clears after 1 min uptime)");
    } else {
      Serial.println("WARNING: could not store watchdog latch");
    }
  }
  g_live.wdtLatched = g_wdtLatch.latched();
  if (g_live.wdtLatched && !setNow) {
    Serial.println("Watchdog latch active (stored flag, no NVS write): cooler held OFF, alarm code 8");
  }

#ifdef TEST_BUILD
  // B1-21 boot-loop test: holding the AP button through reset stops feeding the watchdog on
  // every boot, so the reset repeats until the button is released.
  if (board_io::apButtonHeldNow()) {
    g_live.wdtHang = true;
    Serial.println("AP button held at boot: watchdog feeding stopped (TEST boot loop)");
  }
#endif

  Wire.begin(cfg::kPinI2cSda, cfg::kPinI2cScl);
  g_clock.begin();
  updateClock();
  g_live.clockChecked = true;
  Serial.printf("DS3231: %s\n", g_live.clockPresent ? "found" : "not found");

  analog_inputs::begin();
  g_sensor.begin();
  board_io::attachApButton();

  Serial.println("Type help for commands.");
}

void loop() {
  const uint32_t now = millis();

  // Web Apply staged new settings during the last portal pass. Taking them here, before the
  // control pass, keeps every control pass on one consistent snapshot.
  settings::Values staged;
  if (g_live.stagedSettings.takeStaged(staged)) g_live.settings = staged;

  if (!g_live.wdtHang) {
    board_io::feedWatchdog();
    g_feedGap.feed(now);
    g_live.worstFeedGapMs = g_feedGap.worstMs();
  }

  serviceSensor(now);
  g_console.service();

  if (board_io::apButtonPressed(now)) g_apSession.pressButton(now);

  if (g_wdtLatch.tick(now) == wdt_latch::Write::kClear) {
    if (!storeWdtLatch(false)) Serial.println("WARNING: could not clear watchdog latch in NVS");
    Serial.println("Watchdog latch cleared after 1 min uptime");
  }
  g_live.wdtLatched = g_wdtLatch.latched();

  if (g_adcTask.due(now)) updateAnalog();
  if (g_clockTask.due(now)) updateClock();
  if (g_controlTask.due(now)) runControl(now);
  if (g_energyTask.due(now)) runEnergy(now);
  if (g_alarmTask.due(now)) board_io::setAlarmLed(alarm_led::ledOn(g_live.out.alarms, now));
#ifdef TEST_BUILD
  if (g_heartbeatTask.due(now)) {
    g_heartbeatOn = !g_heartbeatOn;
    board_io::setHeartbeat(g_heartbeatOn);
  }
#endif
  if (g_statusTask.due(now)) serial_cli::printStatus(g_live);
  // Last in the pass so control and alarm tasks never wait behind web traffic.
  g_portal.service(now);
}