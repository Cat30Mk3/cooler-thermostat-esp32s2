#pragma once
// Energy totals (design section 10, Phase 3). Pure logic, no hardware or Arduino calls.
// The caller supplies the local day index (consecutive local calendar days), so time zone
// and DST handling stay outside this module.

#include <cstddef>
#include <cstdint>

namespace energy {

struct Period {
  double actualWh;       // measured 12 V feed energy (A28)
  double noControlWh;    // mean measured ON power of this period x elapsed time (A19)
  uint32_t sinceUtcS;    // UTC unix time the period was last reset or rolled over (0 = not set)
  double onPowerSumW;    // sum of ON power samples in this period (cleared with the period)
  uint32_t onSamples;    // count of ON power samples in this period (cleared with the period)
};

struct State {
  uint32_t dayIndex;   // local calendar day of the "today" totals
  bool dayKnown;       // false until the first valid clock tick
  Period today;
  Period yesterday;
  Period continuous;
  double onPowerSumW;  // sum of measured ON power samples since first use (not reset); fallback mean
  uint32_t onSamples;  // count of those ON samples (not reset)
  bool writeNow;       // set by a reset; the caller saves to NVS at once, then clears it
};

// Zeroes all totals. The next valid tick sets the day.
void init(State& s);

// One integration step. dtS is the measured elapsed time in seconds since the previous step.
// measured 12 V feed power. Power below zero is clamped to zero. While clockValid is false,
// nothing is added (totals pause, A29). nowUtcS is the UTC unix time, used to stamp a rollover.
void tick(State& s, bool clockValid, uint32_t dayIndex, bool cooling, float powerW, float dtS,
          uint32_t nowUtcS = 0);

// Lifetime mean measured ON power, or kEnergyNominalOnW until the first ON sample (A30).
// Used only as the fallback for a period that has no ON sample yet.
float meanOnPowerW(const State& s);

// No control as shown on the page and serial output. Never below Actual (D-151). The stored
// noControlWh keeps the full estimate, so a reading above the mean is not lost.
double displayNoControlWh(const Period& period);

// Clears the actual and no-control totals for one period only (N3-04) and stamps it with
// nowUtcS. Each sets writeNow.
void resetToday(State& s, uint32_t nowUtcS);
void resetYesterday(State& s, uint32_t nowUtcS);
void resetContinuous(State& s, uint32_t nowUtcS);

// True when flushIntervalS has passed since the last flush. Handles a clock that has not
// advanced (nowS == lastFlushS gives false).
bool flushDue(uint32_t nowS, uint32_t lastFlushS, uint32_t flushIntervalS);

// Splits the value into a one-decimal number and its unit: Wh below 1 kWh, kWh at 1 kWh and
// above (A31). The unit is a static string. Returns false if the buffer is too small.
bool formatEnergy(double wh, char* value, size_t valueSize, const char** unit);

// Day index for a local calendar date (days since 1970-01-01). The caller passes the local date
// (firmware derives it from the UTC DS3231 value with the running time zone, design 10.1).
uint32_t dayIndexFromDate(uint16_t year, uint8_t month, uint8_t day);

// Writes the persisted fields as one line of text for NVS (writeNow is not stored). Returns
// the length written, or 0 if the buffer is too small.
size_t encode(const State& s, char* out, size_t outSize);

// Reads a line written by encode(). Returns false, leaving s unchanged, if the text is not a
// valid record. On success writeNow is false.
bool decode(const char* text, State& s);

}  // namespace energy
