#pragma once
// Shared live state for the hardware layer. Owned by main.cpp and passed by reference
// to the serial console. Holds RAM copies of settings and calibration, the latest
// readings, and the output of the last control step.

#include <RTClib.h>

#include "calibration.h"
#include "control.h"
#include "energy.h"
#include "settings.h"

namespace app {

// One calibration point: the uncorrected (nominal) reading and the value the user
// measured with a reference meter or known load.
struct CalPoint {
  bool set;
  float nominal;
  float reference;
};

struct Live {
  // Settings and calibration in RAM. Saved to NVS only by Save & Exit (web) and the serial
  // save and factory-reset commands. savedSettings is the last value written to NVS.
  settings::Values settings;
  settings::Values savedSettings;
  settings::Staged stagedSettings;  // web Apply; the control loop takes it at the start of a pass
  bool settingsLoaded;
  bool bootWarning;  // a stored value was defaulted at boot
  calibration::Linear voltCal;
  calibration::Linear ampCal;
  CalPoint volt1;
  CalPoint volt2;
  CalPoint amp1;
  CalPoint amp2;
  bool voltFitReady;
  calibration::Linear voltFit;
  bool ampFitReady;
  calibration::Linear ampFit;

  // Readings
  float rawTempC;
  bool rawValid;  // rawTempC came from a good read (used for the low-limit check)
  float tempC;  // corrected, last good value
  bool haveGoodTemp;
  bool sensorFault;
  float voltNominal;  // uncorrected, used for calibration
  float ampNominal;
  float volts;  // corrected
  float amps;
  bool voltsValid;
  bool ampsValid;
  bool clockPresent;
  bool clockChecked;
  bool clockValid;
  DateTime clockNow;

  // Control
  bool bootDone;
  bool coolerOn;
  bool wdtLatched;  // watchdog latch set (D-75): cooler held OFF, alarm code 8
  uint32_t worstFeedGapMs;  // longest interval between watchdog feeds since boot (B1-20)
  control::Output out;

  // Energy (Phase 3). Totals are flushed to NVS every kEnergyFlushS and on reset.
  energy::State energyTotals;
  uint32_t lastEnergyFlushS;  // uptime seconds of the last flush
  uint32_t lastEnergyTickMs;  // uptime ms of the last integration step (measured dt)
  bool energyTickSeen;        // false until the first step, which adds no energy

  // Test build only (serial commands wdt-hang and lvc-sim)
  bool wdtHang;
  bool simActive;
  float simVolts;
};

}  // namespace app
