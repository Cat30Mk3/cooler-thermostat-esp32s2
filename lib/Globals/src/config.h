#pragma once
// Single configuration header for pins, limits, rates and defaults.
// Pure C++: no Arduino or ESP-IDF headers, so the native tests can compile it.

#include <stddef.h>
#include <stdint.h>

namespace cfg {

// ---- Firmware identity ------------------------------------------------------
// Macro so the build marker can join it with string literals (build_info.cpp).
#ifdef TEST_BUILD
#define CT_FW_VERSION "0.4.1-TEST"
#else
#define CT_FW_VERSION "0.7.0"
#endif
constexpr const char* kFwVersion = CT_FW_VERSION;
constexpr const char* kProjectName = "Cooler Thermostat";
// Set to the GitHub repository URL once it is published. Empty shows "not set" on the About page.
constexpr const char* kProjectUrl = "https://github.com/Cat30Mk3/cooler-thermostat-esp32s2";

// ---- Pins (design section 1) ------------------------------------------------
constexpr uint8_t kPinApButton = 37;      // INPUT_PULLUP, active LOW
constexpr uint8_t kPinHeartbeatLed = 15;  // built-in LED
constexpr uint8_t kPinAlarmLed = 21;      // red
constexpr uint8_t kPinApLed = 17;         // yellow
constexpr uint8_t kPinCoolerGate = 36;    // IRLZ44N gate, 150 ohm series, 10k pull-down
constexpr uint8_t kPinDs18b20 = 6;        // 4.7k pull-up
constexpr uint8_t kPinAcsCurrent = 1;     // ADC1_0, ACS712 OUT via divider
constexpr uint8_t kPinVoltage12 = 2;      // ADC1_1, 12 V sense via divider
constexpr uint8_t kPinI2cSda = 33;
constexpr uint8_t kPinI2cScl = 35;
constexpr uint8_t kDs3231Address = 0x68;
constexpr uint32_t kApDebounceMs = 20;           // AP button confirm time after the edge
constexpr uint32_t kSerialWaitMs = 3000;         // boot: longest wait for a USB serial host

// ---- Dividers and sensor constants ------------------------------------------
constexpr float kVoltageDivider = 11.0f;          // 12 V sense
constexpr float kAcsDivider = 1.5f;               // ACS712 OUT to ADC
constexpr float kAcsSensitivityMvPerA = 185.0f;   // nominal; measured gain differs (calibration)
constexpr float kAcsZeroNominalMv = 2500.0f;      // nominal zero; measured zero is a calibration value
constexpr uint8_t kAdcSamples = 16;               // averaged per ADC reading

// ---- Sensor validity (design section 5) -------------------------------------
constexpr float kTempValidMinC = -55.0f;
constexpr float kTempValidMaxC = 125.0f;
constexpr float kTempPowerOnC = 85.0f;
constexpr float kTempDisconnectedC = -127.0f;
constexpr uint8_t kSensorFaultReads = 10;         // consecutive bad reads before sensor fault

// ---- 12 V and current validity ----------------------------------------------
constexpr float kVoltsValidMin = 6.0f;            // inclusive
constexpr float kVoltsValidMax = 16.0f;           // inclusive
constexpr float kCurrentValidMaxA = 5.0f;         // inclusive, both signs (D-45, D-47)
constexpr int kClockMinYear = 2024;

// ---- Energy (design section 10, Phase 3) ------------------------------------
constexpr float kEnergyNominalOnW = 55.0f;        // measured ON power (~4.5 A x 12.3 V), used until the first ON sample (A30, D-152)
constexpr uint32_t kEnergyFlushS = 600;           // NVS flush interval, 10 min (Q5, A18)
constexpr const char* kEnergyNvsKey = "energy";   // one text record, see energy::encode
constexpr size_t kEnergyRecordCap = 384;         // buffer for the energy record text

// ---- Minute log (design section 9, Phase 4) ---------------------------------
constexpr uint32_t kLogRecordsPerFile = 1440;     // one file holds 24 h of minute records (9.2)
constexpr uint32_t kLogFlushMinIntervalS = 60;    // partial batch flush at most this often (risk 33)
constexpr size_t kTrendPointsMax = 576;           // RAM trend ring: 48 h of 5-minute points (design 9.5, D-125)
constexpr size_t kHttpChunkBytes = 1024;      // Trend JSON and CSV are batched into sends of this size (one send per row was ~13 ms each)
constexpr bool kDiagTiming = false;               // serial timing prints for Trend, CSV and rebuild; set false before release
constexpr uint32_t kLogSamplePeriodMs = 1000;     // minute accumulator feed, same rate as the control loop
constexpr int kClockMaxYear = 2099;
constexpr uint32_t kClockSyncMinUnix = 1704067200u;  // 2024-01-01 00:00 UTC, device sync range
constexpr uint32_t kClockSyncMaxUnix = 4102444800u;  // 2100-01-01 00:00 UTC, device sync range

// ---- Control (design section 4) ---------------------------------------------
constexpr uint32_t kLvcDebounceS = 10;            // trip and restore debounce
constexpr uint32_t kHighTempAlarmS = 1800;        // above highHard for 30 min
constexpr uint32_t kFailToCoolS = 3600;           // cooler ON above maxSet with no fall
constexpr float kFailToCoolDropC = 0.2f;          // fall that restarts the reference (slow pull-down is about 0.4 C/h)

// ---- Settings defaults (design section 8.1) ---------------------------------
constexpr float kMinSetDefaultC = 3.0f;
constexpr float kMaxSetDefaultC = 5.0f;
constexpr float kLowHardDefaultC = 1.0f;
constexpr float kHighHardDefaultC = 6.0f;
constexpr float kLvcCutDefaultV = 11.5f;
constexpr float kLvcRestoreDefaultV = 12.5f;
constexpr uint8_t kTzIndexDefault = 3;           // Eastern (lib/TimeZone zone table)
constexpr uint8_t kTzIndexMax = 7;               // zone table has 8 entries (0-7), design 10.1.1
constexpr float kTempOffsetDefaultC = 0.0f;
constexpr float kTempOffsetLimitC = 3.0f;        // +/- limit
constexpr float kTempEntryStepC = 0.01f;         // typed temperature entries are rounded to this step

// Cross-rule margins (design section 8.1)
constexpr float kMinSetAboveLowHardC = 1.0f;
constexpr float kMaxSetBelowHighHardC = 1.0f;
constexpr float kMaxSetAboveMinSetC = 1.0f;
constexpr float kLvcRestoreAboveCutV = 0.5f;

// Release ranges (design section 8.1). minSet/maxSet/lvc ranges are proposed (not in design).
#ifdef TEST_BUILD
constexpr float kLowHardMinC = -10.0f;
constexpr float kLowHardMaxC = 20.0f;
constexpr float kHighHardMinC = 3.0f;
constexpr float kHighHardMaxC = 40.0f;
#else
constexpr float kLowHardMinC = 0.0f;
constexpr float kLowHardMaxC = 5.0f;
constexpr float kHighHardMinC = 3.0f;
constexpr float kHighHardMaxC = 30.0f;
#endif
constexpr float kSetpointMinC = -55.0f;          // minSet and maxSet, proposed: sensor range
constexpr float kSetpointMaxC = 125.0f;
constexpr float kLvcMinV = 10.0f;                // lvcCut and lvcRestore lower bound (design 8.1)
constexpr float kLvcMaxV = 13.0f;                // lvcCut upper bound (design 8.1)
constexpr float kLvcRestoreMaxV = 14.5f;         // lvcRestore upper bound (design 8.1, D-81 / risk 19)
constexpr float kLvcWarnMinV = 11.0f;            // lvcCut outside this band gets a warning, not a rejection
constexpr float kLvcWarnMaxV = 12.0f;
constexpr float kLvcEntryStepV = 0.1f;           // typed lvcCut and lvcRestore entries are rounded to this step

// ---- Alarm LED pattern (design section 7) -----------------------------------
constexpr uint32_t kAlarmBlinkOnMs = 250;
constexpr uint32_t kAlarmBlinkOffMs = 250;
constexpr uint32_t kAlarmPauseMs = 2000;

// ---- Startup indicator (enhancement 001) ------------------------------------
// After setup(), red and yellow alternate for kStartupHoldMs, then the LEDs follow their
// normal rules. Each colour is on for kStartupStepMs, in the order red, off, yellow, off.
constexpr uint32_t kStartupStepMs = 500;
constexpr uint32_t kStartupHoldMs = 5000;

// ---- Main page gauge (enhancement 002) --------------------------------------
// Arc span in degrees, with the gap at the bottom. The pointer starts at kGaugeStartDeg
// (lowHard, 7:30 o'clock) and sweeps clockwise to kGaugeStartDeg + kGaugeSweepDeg (highHard).
constexpr float kGaugeSweepDeg = 270.0f;
constexpr float kGaugeStartDeg = -kGaugeSweepDeg / 2.0f;

// ---- Scheduler periods (design section 3), milliseconds ---------------------
constexpr uint32_t kSensorRequestMs = 2000;
constexpr uint32_t kSensorReadDelayMs = 800;     // DS18B20 conversion wait after request
constexpr uint32_t kSensorRescanMs = 30000;      // re-search for the DS18B20 while none is known
constexpr uint32_t kAdcPeriodMs = 250;
constexpr uint32_t kClockPeriodMs = 1000;
constexpr uint32_t kControlPeriodMs = 1000;
constexpr uint32_t kEnergyPeriodMs = 1000;        // energy integration step (design 3, A32)
constexpr uint32_t kAlarmLedPeriodMs = 20;
constexpr uint32_t kHeartbeatPeriodMs = 500;
constexpr uint32_t kSerialStatusPeriodMs = 5000;
constexpr uint32_t kWatchdogTimeoutS = 10;
// Watchdog latch (D-75): continuous uptime that clears the latch, and its NVS key.
constexpr uint32_t kWdtLatchClearMs = 60000;
constexpr const char* kWdtLatchNvsKey = "wdt_latch";

// ---- OTA update (design section 16, Phase 5) --------------------------------
constexpr float kOtaMinBatteryV = 12.5f; // pre-check: 12 V mean at or above this before a write (16.3 step 3). Equals the LVC restore default, so the cooler load cannot pass the gate.
constexpr uint8_t kOtaBatterySamples = 5;         // rolling mean window for the 12 V gate
constexpr uint32_t kOtaBatterySampleMs = 1000;    // interval between window samples
constexpr size_t kOtaImageHeadBytes = 1024;       // image head read for the header and app descriptor checks
constexpr size_t kOtaSlotBytes = 0x1B0000;        // app0/app1 size in partitions.csv
constexpr uint8_t kOtaImageMagic = 0xE9;          // ESP32 image header magic byte
constexpr size_t kOtaImageHeaderBytes = 24;       // ESP32 image header size
constexpr size_t kOtaChipIdOffset = 12;           // little-endian chip ID in the image header
constexpr uint16_t kOtaChipIdEsp32S2 = 2;
constexpr uint32_t kOtaAppDescMagic = 0xABCD5432u;  // esp_app_desc_t magic word
constexpr size_t kOtaAppDescVersionOffset = 16;   // version field offset inside esp_app_desc_t
constexpr size_t kOtaAppDescVersionLen = 32;
constexpr size_t kOtaAppDescBytes = kOtaAppDescVersionOffset + kOtaAppDescVersionLen;
constexpr uint32_t kOtaRebootDelayMs = 10000;     // countdown shown on the success page after a successful Update or rollback
constexpr uint32_t kOtaRebootMarginMs = 3000;     // device waits this much longer, so the phone's countdown ends first
constexpr const char* kOtaRecordNvsKeys[2] = {"ota_app0", "ota_app1"};  // per slot: build ID of the image last installed by OTA into that slot (index = slot)
constexpr const char* kOtaLegacyNvsKey = "ota_build";  // single record from step 1; read once to migrate to the running slot
constexpr size_t kBuildIdCap = 48;                // "hash|stamp" text, see build_info::buildId
constexpr size_t kBuildVersionCap = 16;           // version text, longest value 0.4.1-TEST
constexpr size_t kBuildHashCap = 24;              // git short hash plus "-dirty"
constexpr size_t kBuildStampCap = 20;             // "YYYY-MM-DD HH:MM"

// ---- Web access point (design section 11, Phase 2) --------------------------
constexpr const char* kApSsid = "CoolerThermostat-AP";
constexpr uint8_t kApChannel = 1;
constexpr uint8_t kApMaxClients = 1;          // one browser at a time, as the matrix clock
constexpr uint32_t kApWaitClientMs = 180000;  // AP closes if no client joins in this time
constexpr uint8_t kApTimeoutDefaultMin = 10;  // AP closes after this long with no request (persisted setting)
constexpr uint8_t kApTimeoutMinMin = 1;
constexpr uint16_t kApTimeoutMaxMin = 1440; // 24 h, for bench testing; production default is kApTimeoutDefaultMin
constexpr uint32_t kApExitDelayMs = 1000;     // lets the exit page reach the browser
constexpr uint32_t kRebootDelayMs = 1500;     // lets the reboot page reach the browser
constexpr uint16_t kWebPort = 80;
constexpr uint16_t kDnsPort = 53;             // captive portal: every name resolves to the AP
constexpr uint8_t kApIp[4] = {192, 168, 4, 1};
constexpr size_t kStatusJsonBytes = 1024;     // fixed buffer for the /status reply
constexpr size_t kSettingsJsonBytes = 768;    // fixed buffer for the /settings reply

}  // namespace cfg
