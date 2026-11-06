#pragma once
// Energy totals (design section 10, Phase 3). Pure logic, no hardware or Arduino calls.
// The caller supplies the local day index (consecutive local calendar days), so time zone
// and DST handling stay outside this module.

#include <cstddef>
#include <cstdint>

namespace energy {

struct Period {
  double actualWh;     // measured 12 V feed energy (A28)
  double noControlWh;  // mean measured ON power x elapsed time (A19)
};

struct State {
  uint32_t dayIndex;   // local calendar day of the "today" totals
  bool dayKnown;       // false until the first valid clock tick
  Period today;
  Period yesterday;
  Period continuous;
  double onPowerSumW;  // sum of measured ON power samples, for the mean (not reset)
  uint32_t onSamples;  // count of ON samples (not reset)
  bool writeNow;       // set by a reset; the caller saves to NVS at once, then clears it
};

// Zeroes all totals. The next valid tick sets the day.
void init(State& s);

// One integration step. dtS is the measured elapsed time in seconds since the previous step.
// measured 12 V feed power. Power below zero is clamped to zero. While clockValid is false,
// nothing is added (totals pause, A29).
void tick(State& s, bool clockValid, uint32_t dayIndex, bool cooling, float powerW, float dtS);

// Mean measured ON power, or kEnergyNominalOnW until the first ON sample (A30).
float meanOnPowerW(const State& s);

// Clears the actual and no-control totals for one period only (N3-04). Each sets writeNow.
void resetToday(State& s);
void resetYesterday(State& s);
void resetContinuous(State& s);

// True when flushIntervalS has passed since the last flush. Handles a clock that has not
// advanced (nowS == lastFlushS gives false).
bool flushDue(uint32_t nowS, uint32_t lastFlushS, uint32_t flushIntervalS);

// Formats Wh below 1 kWh and kWh at 1 kWh and above (A31). Returns the length written,
// or 0 if the buffer is too small.
size_t formatEnergy(double wh, char* out, size_t outSize);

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
