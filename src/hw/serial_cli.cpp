#include "serial_cli.h"

#include <Arduino.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "calibration.h"
#include "config.h"
#include "energy.h"
#include "faults.h"
#include "local_time.h"
#include "settings.h"
#include "timezone.h"

namespace serial_cli {
namespace {

constexpr const char* kKeyNames[] = {"minSet",  "maxSet",   "lowHard", "highHard", "lvcCut",
                                     "lvcRestore", "mode", "manualOn", "tzIndex", "tempOffset",
                                     "apTimeoutMin"};
constexpr size_t kKeyCount = sizeof(kKeyNames) / sizeof(kKeyNames[0]);
constexpr size_t kMaxTokens = 8;
constexpr size_t kValueCap = 24;

// Splits s in place at spaces. Returns the number of tokens found.
size_t tokenize(char* s, char* tok[], size_t max) {
  size_t n = 0;
  while (*s != '\0' && n < max) {
    while (*s == ' ') ++s;
    if (*s == '\0') break;
    tok[n++] = s;
    while (*s != '\0' && *s != ' ') ++s;
    if (*s == ' ') *s++ = '\0';
  }
  return n;
}

bool parseFloat(const char* s, float& out) {
  char* end = nullptr;
  const float v = strtof(s, &end);
  if (end == s || *end != '\0' || !isfinite(v)) return false;
  out = v;
  return true;
}

// Local time in the running zone, then the zone name in effect (EST or EDT for Eastern).
void printLocal(const DateTime& utc, size_t tzIndex) {
  bool dst = false;
  const tzone::Civil t = local_time::toLocal(utc, tzone::load(tzIndex), dst);
  char abbr[8] = {};
  if (!tzone::abbreviation(tzIndex, dst, abbr, sizeof abbr)) abbr[0] = '\0';
  Serial.printf("%04d-%02d-%02d %02d:%02d:%02d%s%s", t.year, t.month, t.day, t.hour, t.minute, t.second,
                abbr[0] != '\0' ? " " : "", abbr);
}

void printLinear(const char* name, const calibration::Linear& c) {
  Serial.printf("  %s: gain=%.6f offset=%.6f\n", name, static_cast<double>(c.gain),
                static_cast<double>(c.offset));
}

void printPoint(const char* name, const app::CalPoint& p) {
  if (p.set) {
    Serial.printf("  %s: nominal=%.4f reference=%.4f\n", name, static_cast<double>(p.nominal),
                  static_cast<double>(p.reference));
  } else {
    Serial.printf("  %s: not set\n", name);
  }
}

void printHelp() {
  Serial.println("Commands:");
  Serial.println("  help                      this list");
  Serial.println("  status                    one status line now (readings, alarms, clock and zone)");
  Serial.println("  get [key]                 show one setting, or all of them (RAM values)");
  Serial.println("  set <key> <value>         change one setting in RAM (run save to keep it)");
  Serial.println("  save                      store all settings in NVS (checked first)");
  Serial.println("  defaults                  reset settings in RAM to defaults (not saved)");
  Serial.println("  factory-reset             reset stored settings to defaults; asks for RESET");
  Serial.println("  clock                     show local time and zone (DS3231 holds UTC)");
  Serial.println("  clock set YYYY-MM-DD HH:MM:SS   set the DS3231 from local time in the running zone");
  Serial.println("  cal show                  calibration constants and pending points");
  Serial.println("  cal volt1|volt2|amp1|amp2 <reference>   capture a point (nominal read now)");
  Serial.println("  cal fit                   compute gain and offset from two points");
  Serial.println("  cal save                  apply the fit and store calibration in NVS");
  Serial.println("  cal default               calibration to gain 1, offset 0 (run cal save to store)");
  Serial.println("  heap                      free heap, lowest since boot, largest free block");
  Serial.println("  energy                    energy totals (Wh) and the ON-power mean inputs");
#ifdef TEST_BUILD
  Serial.println("  wdt-hang                  stop feeding the watchdog (TEST build)");
  Serial.println("  lvc-sim <volts>|off       simulate the 12 V reading for LVC (TEST build)");
#endif
  Serial.println();
  Serial.println("Settings keys (get / set; set takes a number unless noted):");
  Serial.printf("  minSet       %.1f to %.1f C   cooling setpoint; at least 1 C above lowHard, below maxSet\n",
                static_cast<double>(cfg::kSetpointMinC), static_cast<double>(cfg::kSetpointMaxC));
  Serial.printf("  maxSet       %.1f to %.1f C   upper setpoint; at most 1 C below highHard, above minSet\n",
                static_cast<double>(cfg::kSetpointMinC), static_cast<double>(cfg::kSetpointMaxC));
  Serial.printf("  lowHard      %.1f to %.1f C   low temperature hard limit\n",
                static_cast<double>(cfg::kLowHardMinC), static_cast<double>(cfg::kLowHardMaxC));
  Serial.printf("  highHard     %.1f to %.1f C   high temperature hard limit\n",
                static_cast<double>(cfg::kHighHardMinC), static_cast<double>(cfg::kHighHardMaxC));
  Serial.printf("  lvcCut       %.1f to %.1f V   low-voltage cutout (warning outside %.1f to %.1f V)\n",
                static_cast<double>(cfg::kLvcMinV), static_cast<double>(cfg::kLvcMaxV),
                static_cast<double>(cfg::kLvcWarnMinV), static_cast<double>(cfg::kLvcWarnMaxV));
  Serial.printf("  lvcRestore   %.1f to %.1f V   restore voltage; at least %.1f V above lvcCut\n",
                static_cast<double>(cfg::kLvcMinV), static_cast<double>(cfg::kLvcRestoreMaxV),
                static_cast<double>(cfg::kLvcRestoreAboveCutV));
  Serial.println("  mode         AUTO | MANUAL       text; MANUAL uses manualOn instead of the setpoints");
  Serial.println("  manualOn     ON | OFF           text; cooler state in MANUAL mode");
  Serial.printf("  tempOffset   -%.1f to +%.1f C   temperature calibration offset\n",
                static_cast<double>(cfg::kTempOffsetLimitC), static_cast<double>(cfg::kTempOffsetLimitC));
  Serial.printf("  apTimeoutMin %d to %d min       AP closes after this long with no request (default %d)\n",
                static_cast<int>(cfg::kApTimeoutMinMin), static_cast<int>(cfg::kApTimeoutMaxMin),
                static_cast<int>(cfg::kApTimeoutDefaultMin));
  Serial.println("  tzIndex      0 to 7            time zone (text labels below); DST applied by rule");
  for (size_t i = 0; i <= cfg::kTzIndexMax; ++i) {
    const tzone::Zone* z = tzone::zoneAt(i);
    if (z != nullptr) Serial.printf("                 %u = %s\n", static_cast<unsigned>(i), z->label);
  }
}

}  // namespace

Console::Console(app::Live& live, NvsStore& store, ClockRtc& clock)
    : live_(live), store_(store), clock_(clock), len_(0), overflow_(false), awaitingReset_(false) {}

void Console::service() {
  while (Serial.available() > 0) {
    const int c = Serial.read();
    if (c < 0) break;
    if (c == '\r') continue;
    if (c == '\n') {
      if (overflow_) {
        Serial.println("line too long, ignored");
      } else {
        line_[len_] = '\0';
        runLine(line_);
      }
      len_ = 0;
      overflow_ = false;
      continue;
    }
    if (len_ < sizeof(line_) - 1) {
      line_[len_++] = static_cast<char>(c);
    } else {
      overflow_ = true;
    }
  }
}

void Console::runLine(char* line) {
  if (awaitingReset_) {
    awaitingReset_ = false;
    if (strcmp(line, "RESET") == 0) {
      doFactoryReset();
    } else {
      Serial.println("factory reset cancelled");
    }
    return;
  }

  char* tok[kMaxTokens];
  const size_t n = tokenize(line, tok, kMaxTokens);
  if (n == 0) return;
  const char* cmd = tok[0];

  if (strcmp(cmd, "help") == 0) {
    printHelp();
  } else if (strcmp(cmd, "status") == 0) {
    printStatus(live_);
  } else if (strcmp(cmd, "get") == 0) {
    cmdGet(tok, n);
  } else if (strcmp(cmd, "set") == 0) {
    cmdSet(tok, n);
  } else if (strcmp(cmd, "save") == 0) {
    const settings::Error e = settings::save(store_, live_.settings);
    if (e == settings::Error::kNone) {
      live_.savedSettings = live_.settings;
      Serial.println("settings saved");
    } else {
      Serial.printf("save failed: %s\n", settings::errorText(e));
    }
  } else if (strcmp(cmd, "defaults") == 0) {
    live_.settings = settings::defaults();
    Serial.println("settings reset in RAM to defaults (not saved)");
  } else if (strcmp(cmd, "factory-reset") == 0) {
    cmdFactoryReset();
  } else if (strcmp(cmd, "cal") == 0) {
    cmdCal(tok, n);
  } else if (strcmp(cmd, "clock") == 0) {
    cmdClock(tok, n);
  } else if (strcmp(cmd, "heap") == 0) {
    Serial.printf("heap free=%u min=%u largest=%u\n", static_cast<unsigned>(ESP.getFreeHeap()),
                  static_cast<unsigned>(ESP.getMinFreeHeap()),
                  static_cast<unsigned>(ESP.getMaxAllocHeap()));
  } else if (strcmp(cmd, "energy") == 0) {
    const energy::State& e = live_.energyTotals;
    Serial.printf("energy today actual=%.6f nocontrol=%.6f\n", e.today.actualWh, e.today.noControlWh);
    Serial.printf("energy yesterday actual=%.6f nocontrol=%.6f\n", e.yesterday.actualWh,
                  e.yesterday.noControlWh);
    Serial.printf("energy continuous actual=%.6f nocontrol=%.6f\n", e.continuous.actualWh,
                  e.continuous.noControlWh);
    Serial.printf("energy onPowerSumW=%.6f onSamples=%lu mean=%.6f\n", e.onPowerSumW,
                  static_cast<unsigned long>(e.onSamples), static_cast<double>(energy::meanOnPowerW(e)));
#ifdef TEST_BUILD
  } else if (strcmp(cmd, "wdt-hang") == 0) {
    live_.wdtHang = true;
    Serial.printf("watchdog feeding stopped; expect a reset in about %lu s\n",
                  static_cast<unsigned long>(cfg::kWatchdogTimeoutS));
  } else if (strcmp(cmd, "lvc-sim") == 0) {
    if (n < 2) {
      Serial.println("usage: lvc-sim <volts>|off");
    } else if (strcmp(tok[1], "off") == 0) {
      live_.simActive = false;
      Serial.println("lvc-sim off");
    } else {
      float v = 0.0f;
      if (!parseFloat(tok[1], v) || v < 0.0f || v > 20.0f) {
        Serial.println("volts must be between 0 and 20");
      } else {
        live_.simActive = true;
        live_.simVolts = v;
        Serial.printf("lvc-sim: 12 V reading simulated at %.2f V (status shows SIM)\n",
                      static_cast<double>(v));
      }
    }
#endif
  } else {
    Serial.printf("unknown command: %s (type help)\n", cmd);
  }
}

void Console::cmdGet(char* tok[], size_t n) {
  char buf[kValueCap];
  if (n < 2) {
    for (size_t i = 0; i < kKeyCount; ++i) {
      if (settings::formatField(live_.settings, kKeyNames[i], buf, sizeof buf)) {
        Serial.printf("%s=%s\n", kKeyNames[i], buf);
      }
    }
    return;
  }
  if (!settings::formatField(live_.settings, tok[1], buf, sizeof buf)) {
    Serial.printf("unknown key: %s\n", tok[1]);
    return;
  }
  Serial.printf("%s=%s\n", tok[1], buf);
}

void Console::cmdSet(char* tok[], size_t n) {
  if (n < 3) {
    Serial.println("usage: set <key> <value>");
    return;
  }
  const settings::Error e = settings::applyKey(live_.settings, tok[1], tok[2]);
  if (e != settings::Error::kNone) {
    Serial.printf("rejected: %s\n", settings::errorText(e));
    return;
  }
  Serial.printf("%s set in RAM (run save to keep it)\n", tok[1]);
}

void Console::cmdCal(char* tok[], size_t n) {
  if (n < 2) {
    Serial.println("usage: cal show | volt1|volt2|amp1|amp2 <ref> | fit | save | default");
    return;
  }
  const char* sub = tok[1];

  if (strcmp(sub, "show") == 0) {
    printLinear("volt", live_.voltCal);
    printLinear("amp", live_.ampCal);
    Serial.printf("  nominal now (uncorrected): %.3f V, %.3f A\n", static_cast<double>(live_.voltNominal),
                  static_cast<double>(live_.ampNominal));
    printPoint("volt1", live_.volt1);
    printPoint("volt2", live_.volt2);
    printPoint("amp1", live_.amp1);
    printPoint("amp2", live_.amp2);
    if (live_.voltFitReady) printLinear("volt fit (not stored)", live_.voltFit);
    if (live_.ampFitReady) printLinear("amp fit (not stored)", live_.ampFit);
    return;
  }

  if (strcmp(sub, "default") == 0) {
    live_.voltCal = calibration::defaults();
    live_.ampCal = calibration::defaults();
    live_.volt1.set = live_.volt2.set = live_.amp1.set = live_.amp2.set = false;
    live_.voltFitReady = live_.ampFitReady = false;
    Serial.println("calibration reset in RAM (run cal save to store)");
    return;
  }

  if (strcmp(sub, "fit") == 0) {
    if (live_.volt1.set && live_.volt2.set) {
      live_.voltFitReady = calibration::twoPoint(live_.volt1.nominal, live_.volt1.reference, live_.volt2.nominal,
                                                 live_.volt2.reference, live_.voltFit);
      if (live_.voltFitReady) {
        printLinear("volt fit", live_.voltFit);
      } else {
        Serial.println("volt: both points have the same nominal reading; take volt2 at another voltage");
      }
    } else {
      Serial.println("volt: needs volt1 and volt2");
    }
    if (live_.amp1.set && live_.amp2.set) {
      live_.ampFitReady = calibration::twoPoint(live_.amp1.nominal, live_.amp1.reference, live_.amp2.nominal,
                                                live_.amp2.reference, live_.ampFit);
      if (live_.ampFitReady) {
        printLinear("amp fit", live_.ampFit);
      } else {
        Serial.println("amp: both points have the same nominal reading; take amp2 at another current");
      }
    } else {
      Serial.println("amp: needs amp1 and amp2");
    }
    Serial.println("not stored yet; run cal save to store");
    return;
  }

  if (strcmp(sub, "save") == 0) {
    if (!live_.voltFitReady && !live_.ampFitReady) {
      Serial.println("nothing to save; run cal fit first");
      return;
    }
    if (live_.voltFitReady) {
      live_.voltCal = live_.voltFit;
      live_.voltFitReady = false;
    }
    if (live_.ampFitReady) {
      live_.ampCal = live_.ampFit;
      live_.ampFitReady = false;
    }
    if (saveCalibration(store_, live_.voltCal, live_.ampCal)) {
      live_.volt1.set = live_.volt2.set = live_.amp1.set = live_.amp2.set = false;
      Serial.println("calibration saved");
    } else {
      Serial.println("calibration save failed");
    }
    return;
  }

  app::CalPoint* point = nullptr;
  float nominal = 0.0f;
  if (strcmp(sub, "volt1") == 0) {
    point = &live_.volt1;
    nominal = live_.voltNominal;
  } else if (strcmp(sub, "volt2") == 0) {
    point = &live_.volt2;
    nominal = live_.voltNominal;
  } else if (strcmp(sub, "amp1") == 0) {
    point = &live_.amp1;
    nominal = live_.ampNominal;
  } else if (strcmp(sub, "amp2") == 0) {
    point = &live_.amp2;
    nominal = live_.ampNominal;
  }
  if (point == nullptr) {
    Serial.println("usage: cal show | volt1|volt2|amp1|amp2 <ref> | fit | save | default");
    return;
  }
  float reference = 0.0f;
  if (n < 3 || !parseFloat(tok[2], reference)) {
    Serial.printf("usage: cal %s <reference value>\n", sub);
    return;
  }
  *point = app::CalPoint{true, nominal, reference};
  Serial.printf("%s captured: nominal=%.4f reference=%.4f\n", sub, static_cast<double>(nominal),
                static_cast<double>(reference));
}

void Console::cmdClock(char* tok[], size_t n) {
  const tzone::Parsed zone = tzone::load(live_.settings.tzIndex);
  if (n >= 2 && strcmp(tok[1], "set") == 0) {
    if (n < 4) {
      Serial.println("usage: clock set YYYY-MM-DD HH:MM:SS (local time)");
      return;
    }
    tzone::Civil local{};
    if (sscanf(tok[2], "%d-%d-%d", &local.year, &local.month, &local.day) != 3 ||
        sscanf(tok[3], "%d:%d:%d", &local.hour, &local.minute, &local.second) != 3) {
      Serial.println("format is YYYY-MM-DD HH:MM:SS");
      return;
    }
    if (local.year < cfg::kClockMinYear || local.year > cfg::kClockMaxYear || local.month < 1 ||
        local.month > 12 || local.day < 1 || local.day > 31 || local.hour < 0 || local.hour > 23 ||
        local.minute < 0 || local.minute > 59 || local.second < 0 || local.second > 59) {
      Serial.println("date or time out of range");
      return;
    }
    if (!clock_.present()) {
      Serial.println("clock: DS3231 not found");
      return;
    }
    DateTime utc;
    if (!local_time::fromLocal(local, zone, utc)) {
      Serial.println("that local time does not exist (clocks go forward in spring); clock not set");
      return;
    }
    clock_.set(utc);
    Serial.println("clock set");
    return;
  }

  if (!clock_.present()) {
    Serial.println("clock: DS3231 not found");
    return;
  }
  DateTime t;
  if (!clock_.read(t)) {
    Serial.println("clock: read failed");
    return;
  }
  Serial.print("clock: ");
  printLocal(t, live_.settings.tzIndex);
  Serial.println(live_.clockValid ? "" : "  (INVALID: year before 2024, set the clock)");
}

void Console::cmdFactoryReset() {
  Serial.println("Factory reset sets these settings to defaults:");
  const settings::Values d = settings::defaults();
  char buf[kValueCap];
  for (size_t i = 0; i < kKeyCount; ++i) {
    if (settings::formatField(d, kKeyNames[i], buf, sizeof buf)) {
      Serial.printf("  %s = %s\n", kKeyNames[i], buf);
    }
  }
  Serial.println("Not changed: calibration, energy totals, 48 h log, clock time.");
  Serial.println("Type RESET to confirm. Any other line cancels.");
  awaitingReset_ = true;
}

void Console::doFactoryReset() {
  const settings::Error e = settings::save(store_, settings::defaults());
  if (e != settings::Error::kNone) {
    Serial.printf("factory reset failed: %s\n", settings::errorText(e));
    return;
  }
  Serial.println("Factory reset done. Rebooting.");
  Serial.flush();
  ESP.restart();
}

void printStatus(const app::Live& live) {
  Serial.printf("[%lu s] ", static_cast<unsigned long>(millis() / 1000u));
  if (live.haveGoodTemp) {
    Serial.printf("T=%.2fC ", static_cast<double>(live.tempC));
  } else {
    Serial.print("T=-- ");
  }
  if (live.sensorFault) Serial.print("SENSOR-FAULT ");
  if (live.voltsValid) {
    Serial.printf("12V=%.2fV ", static_cast<double>(live.volts));
  } else {
    Serial.print("12V=-- ");
  }
  if (live.ampsValid) {
    Serial.printf("I=%.2fA ", static_cast<double>(live.amps));
  } else {
    Serial.print("I=-- ");
  }
  if (live.voltsValid && live.ampsValid) {
    Serial.printf("P=%.1fW ", static_cast<double>(live.volts * live.amps));
  }
  Serial.printf("COOL=%s ", live.coolerOn ? "ON" : "OFF");
  if (live.settings.manualMode) {
    Serial.printf("MODE=MANUAL(%s) ", live.settings.manualOn ? "ON" : "OFF");
  } else {
    Serial.print("MODE=AUTO ");
  }
  if (!live.bootDone) Serial.print("BOOT=pending ");
  if (live.bootWarning) Serial.print("BOOT-WARN ");
#ifdef TEST_BUILD
  if (live.simActive) Serial.print("SIM ");
  if (live.wdtHang) Serial.print("WDT-HANG ");
#endif
  Serial.printf("GAP=%lums ", static_cast<unsigned long>(live.worstFeedGapMs));
  // Today's actual energy, so a timed test can be read from the status line.
  char todayValue[16];
  const char* todayUnit = "";
  if (energy::formatEnergy(live.energyTotals.today.actualWh, todayValue, sizeof todayValue, &todayUnit)) {
    Serial.printf("E=%s%s ", todayValue, todayUnit);
  } else {
    Serial.print("E=-- ");
  }

  Serial.print("ALARMS=");
  bool any = false;
  for (uint8_t code = 1; code <= faults::kAlarmCount; ++code) {
    if (faults::alarmActive(live.out.alarms, code)) {
      Serial.printf("%s%s", any ? "," : "", faults::alarmName(code));
      any = true;
    }
  }
  if (!any) Serial.print("none");

  Serial.print(" CLK=");
  if (live.clockValid) {
    printLocal(live.clockNow, live.settings.tzIndex);
  } else {
    Serial.print("INVALID");
  }
  Serial.println();
}

}  // namespace serial_cli
