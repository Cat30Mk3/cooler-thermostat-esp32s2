#include "energy.h"

#include <cmath>
#include <cstdio>
#include <cstdlib>

#include "config.h"

namespace energy {

namespace {

constexpr double kSecondsPerHour = 3600.0;

void rollDay(State& s, uint32_t dayIndex, uint32_t nowUtcS) {
  // A jump of more than one day, or a backward clock change, leaves no matching "yesterday".
  if (dayIndex == s.dayIndex + 1) {
    s.yesterday = s.today;
  } else {
    s.yesterday = Period{};
  }
  // Both registers are stamped with the rollover time: yesterday since it became yesterday,
  // and the new today since the day started.
  s.yesterday.sinceUtcS = nowUtcS;
  s.today = Period{};
  s.today.sinceUtcS = nowUtcS;
  s.dayIndex = dayIndex;
}

// Mean ON power of one period. Until the period has an ON sample, the lifetime mean is used.
float periodMeanOnPowerW(const Period& period, const State& s) {
  if (period.onSamples == 0) {
    return meanOnPowerW(s);
  }
  return static_cast<float>(period.onPowerSumW / static_cast<double>(period.onSamples));
}

}  // namespace

double displayNoControlWh(const Period& period) {
  return period.noControlWh < period.actualWh ? period.actualWh : period.noControlWh;
}

void init(State& s) { s = State{}; }

void tick(State& s, bool clockValid, uint32_t dayIndex, bool cooling, float powerW, float dtS,
          uint32_t nowUtcS) {
  if (!clockValid) {
    return;
  }
  if (!s.dayKnown) {
    s.dayIndex = dayIndex;
    s.dayKnown = true;
    s.today.sinceUtcS = nowUtcS;
  } else if (dayIndex != s.dayIndex) {
    rollDay(s, dayIndex, nowUtcS);
  }

  const double p = powerW < 0.0f ? 0.0 : static_cast<double>(powerW);
  const double dt = dtS < 0.0f ? 0.0 : static_cast<double>(dtS);

  // The means are updated before the no-control step, so the step uses this sample too.
  if (cooling) {
    s.onPowerSumW += p;
    s.onSamples++;
    s.today.onPowerSumW += p;
    s.today.onSamples++;
    s.continuous.onPowerSumW += p;
    s.continuous.onSamples++;
  }
  const double todayMeanW = static_cast<double>(periodMeanOnPowerW(s.today, s));
  const double continuousMeanW = static_cast<double>(periodMeanOnPowerW(s.continuous, s));

  const double actualWh = p * dt / kSecondsPerHour;

  s.today.actualWh += actualWh;
  s.today.noControlWh += todayMeanW * dt / kSecondsPerHour;
  s.continuous.actualWh += actualWh;
  s.continuous.noControlWh += continuousMeanW * dt / kSecondsPerHour;
}

float meanOnPowerW(const State& s) {
  if (s.onSamples == 0) {
    return cfg::kEnergyNominalOnW;
  }
  return static_cast<float>(s.onPowerSumW / static_cast<double>(s.onSamples));
}


void resetToday(State& s, uint32_t nowUtcS) {
  s.today = Period{};
  s.today.sinceUtcS = nowUtcS;
  s.writeNow = true;
}

void resetYesterday(State& s, uint32_t nowUtcS) {
  s.yesterday = Period{};
  s.yesterday.sinceUtcS = nowUtcS;
  s.writeNow = true;
}

void resetContinuous(State& s, uint32_t nowUtcS) {
  s.continuous = Period{};
  s.continuous.sinceUtcS = nowUtcS;
  s.writeNow = true;
}

bool flushDue(uint32_t nowS, uint32_t lastFlushS, uint32_t flushIntervalS) {
  return (nowS - lastFlushS) >= flushIntervalS;
}

bool formatEnergy(double wh, char* value, size_t valueSize, const char** unit) {
  if (value == nullptr || valueSize == 0 || unit == nullptr) {
    return false;
  }
  // 999.95 Wh rounds to 1000.0 Wh at %.1f, so switch to kWh just below that.
  const bool kWh = wh >= 999.95;
  const int n = std::snprintf(value, valueSize, "%.1f", kWh ? wh / 1000.0 : wh);
  if (n < 0 || static_cast<size_t>(n) >= valueSize) {
    return false;
  }
  *unit = kWh ? "kWh" : "Wh";
  return true;
}

uint32_t dayIndexFromDate(uint16_t year, uint8_t month, uint8_t day) {
  // Days-from-civil (proleptic Gregorian). Valid for the clock range (years 2024 to 2099).
  const int y = (month <= 2) ? year - 1 : year;
  const int era = y / 400;
  const unsigned yoe = static_cast<unsigned>(y - era * 400);
  const unsigned mp = (static_cast<unsigned>(month) + 9u) % 12u;  // March = 0
  const unsigned doy = (153u * mp + 2u) / 5u + static_cast<unsigned>(day) - 1u;
  const unsigned doe = yoe * 365u + yoe / 4u - yoe / 100u + doy;
  return static_cast<uint32_t>(era * 146097 + static_cast<int>(doe) - 719468);
}

namespace {

// Record version. Bump it if the field list changes, so an old record is not misread.
// Version 1 had no reset times; version 2 had none for the period means. Both are still read
// (missing fields start at 0).
constexpr unsigned long kRecordVersion = 3;
constexpr unsigned long kRecordVersionStamps = 2;
constexpr unsigned long kRecordVersionNoStamps = 1;

bool nextDouble(const char*& p, double& v) {
  char* end = nullptr;
  v = std::strtod(p, &end);
  if (end == p || !std::isfinite(v) || v < 0.0) {
    return false;
  }
  p = end;
  return true;
}

bool nextUlong(const char*& p, unsigned long& v) {
  if (*p == '-' || *p == '+') {
    return false;
  }
  char* end = nullptr;
  v = std::strtoul(p, &end, 10);
  if (end == p) {
    return false;
  }
  p = end;
  return true;
}

}  // namespace

size_t encode(const State& s, char* out, size_t outSize) {
  if (out == nullptr || outSize == 0) {
    return 0;
  }
  const int n = std::snprintf(out, outSize,
                              "%lu %lu %d %.6f %.6f %.6f %.6f %.6f %.6f %.1f %lu %lu %lu %lu "
                              "%.1f %lu %.1f %lu %.1f %lu",
                              kRecordVersion, static_cast<unsigned long>(s.dayIndex),
                              s.dayKnown ? 1 : 0, s.today.actualWh, s.today.noControlWh,
                              s.yesterday.actualWh, s.yesterday.noControlWh,
                              s.continuous.actualWh, s.continuous.noControlWh, s.onPowerSumW,
                              static_cast<unsigned long>(s.onSamples),
                              static_cast<unsigned long>(s.today.sinceUtcS),
                              static_cast<unsigned long>(s.yesterday.sinceUtcS),
                              static_cast<unsigned long>(s.continuous.sinceUtcS),
                              s.today.onPowerSumW, static_cast<unsigned long>(s.today.onSamples),
                              s.yesterday.onPowerSumW, static_cast<unsigned long>(s.yesterday.onSamples),
                              s.continuous.onPowerSumW,
                              static_cast<unsigned long>(s.continuous.onSamples));
  if (n < 0 || static_cast<size_t>(n) >= outSize) {
    return 0;
  }
  return static_cast<size_t>(n);
}

bool decode(const char* text, State& s) {
  if (text == nullptr) {
    return false;
  }
  const char* p = text;
  unsigned long version = 0;
  unsigned long dayIndex = 0;
  unsigned long dayKnown = 0;
  unsigned long onSamples = 0;
  unsigned long todaySince = 0;
  unsigned long yesterdaySince = 0;
  unsigned long continuousSince = 0;
  State t{};
  if (!nextUlong(p, version) || (version != kRecordVersion && version != kRecordVersionStamps &&
                                 version != kRecordVersionNoStamps)) {
    return false;
  }
  if (!nextUlong(p, dayIndex)) return false;
  if (!nextUlong(p, dayKnown) || dayKnown > 1) return false;
  double todayA = 0.0, todayN = 0.0, yestA = 0.0, yestN = 0.0, contA = 0.0, contN = 0.0, sum = 0.0;
  if (!nextDouble(p, todayA) || !nextDouble(p, todayN) || !nextDouble(p, yestA) ||
      !nextDouble(p, yestN) || !nextDouble(p, contA) || !nextDouble(p, contN) ||
      !nextDouble(p, sum)) {
    return false;
  }
  if (!nextUlong(p, onSamples)) return false;
  if (version >= kRecordVersionStamps) {
    if (!nextUlong(p, todaySince) || !nextUlong(p, yesterdaySince) || !nextUlong(p, continuousSince)) {
      return false;
    }
  }
  double todaySum = 0.0, yestSum = 0.0, contSum = 0.0;
  unsigned long todayCount = 0, yestCount = 0, contCount = 0;
  if (version == kRecordVersion) {
    if (!nextDouble(p, todaySum) || !nextUlong(p, todayCount) || !nextDouble(p, yestSum) ||
        !nextUlong(p, yestCount) || !nextDouble(p, contSum) || !nextUlong(p, contCount)) {
      return false;
    }
  }
  while (*p == ' ') p++;
  if (*p != '\0') return false;

  t.dayIndex = static_cast<uint32_t>(dayIndex);
  t.dayKnown = dayKnown == 1;
  t.today = Period{todayA, todayN, static_cast<uint32_t>(todaySince), todaySum,
                   static_cast<uint32_t>(todayCount)};
  t.yesterday = Period{yestA, yestN, static_cast<uint32_t>(yesterdaySince), yestSum,
                       static_cast<uint32_t>(yestCount)};
  t.continuous = Period{contA, contN, static_cast<uint32_t>(continuousSince), contSum,
                        static_cast<uint32_t>(contCount)};
  t.onPowerSumW = sum;
  t.onSamples = static_cast<uint32_t>(onSamples);
  t.writeNow = false;
  s = t;
  return true;
}

}  // namespace energy
