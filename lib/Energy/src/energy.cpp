#include "energy.h"

#include <cstdio>

#include "config.h"

namespace energy {

namespace {

constexpr double kSecondsPerHour = 3600.0;

void rollDay(State& s, uint32_t dayIndex) {
  // A jump of more than one day, or a backward clock change, leaves no matching "yesterday".
  if (dayIndex == s.dayIndex + 1) {
    s.yesterday = s.today;
  } else {
    s.yesterday = Period{0.0, 0.0};
  }
  s.today = Period{0.0, 0.0};
  s.dayIndex = dayIndex;
}

}  // namespace

void init(State& s) { s = State{}; }

void tick(State& s, bool clockValid, uint32_t dayIndex, bool cooling, float powerW, float dtS) {
  if (!clockValid) {
    return;
  }
  if (!s.dayKnown) {
    s.dayIndex = dayIndex;
    s.dayKnown = true;
  } else if (dayIndex != s.dayIndex) {
    rollDay(s, dayIndex);
  }

  const double p = powerW < 0.0f ? 0.0 : static_cast<double>(powerW);
  const double dt = dtS < 0.0f ? 0.0 : static_cast<double>(dtS);

  // The mean is updated before the no-control step, so the step uses this sample too.
  if (cooling) {
    s.onPowerSumW += p;
    s.onSamples++;
  }
  const double meanW = static_cast<double>(meanOnPowerW(s));

  const double actualWh = p * dt / kSecondsPerHour;
  const double noControlWh = meanW * dt / kSecondsPerHour;

  s.today.actualWh += actualWh;
  s.today.noControlWh += noControlWh;
  s.continuous.actualWh += actualWh;
  s.continuous.noControlWh += noControlWh;
}

float meanOnPowerW(const State& s) {
  if (s.onSamples == 0) {
    return cfg::kEnergyNominalOnW;
  }
  return static_cast<float>(s.onPowerSumW / static_cast<double>(s.onSamples));
}

void resetToday(State& s) {
  s.today = Period{0.0, 0.0};
  s.writeNow = true;
}

void resetYesterday(State& s) {
  s.yesterday = Period{0.0, 0.0};
  s.writeNow = true;
}

void resetContinuous(State& s) {
  s.continuous = Period{0.0, 0.0};
  s.writeNow = true;
}

bool flushDue(uint32_t nowS, uint32_t lastFlushS, uint32_t flushIntervalS) {
  return (nowS - lastFlushS) >= flushIntervalS;
}

size_t formatEnergy(double wh, char* out, size_t outSize) {
  if (out == nullptr || outSize == 0) {
    return 0;
  }
  // 999.5 Wh rounds to 1000 Wh at %.0f, so switch to kWh just below that.
  const int n = (wh < 999.5)
                    ? std::snprintf(out, outSize, "%.0f Wh", wh)
                    : std::snprintf(out, outSize, "%.2f kWh", wh / 1000.0);
  if (n < 0 || static_cast<size_t>(n) >= outSize) {
    return 0;
  }
  return static_cast<size_t>(n);
}

}  // namespace energy
