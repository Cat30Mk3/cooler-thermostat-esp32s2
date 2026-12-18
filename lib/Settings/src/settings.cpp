#include "settings.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "config.h"

namespace settings {

namespace {

enum class Field : uint8_t {
  kMinSet,
  kMaxSet,
  kLowHard,
  kHighHard,
  kLvcCut,
  kLvcRestore,
  kMode,
  kManualOn,
  kTzIndex,
  kTempOffset,
  kApTimeout,
  kCount
};

constexpr size_t kFieldCount = static_cast<size_t>(Field::kCount);
constexpr const char* kKeys[kFieldCount] = {
    "minSet", "maxSet", "lowHard", "highHard", "lvcCut",
    "lvcRestore", "mode", "manualOn", "tzIndex", "tempOffset", "apTimeoutMin"};

// Fields reset together when a cross-rule check fails on load.
constexpr Field kLimitFields[] = {Field::kMinSet,  Field::kMaxSet,    Field::kLowHard,
                                  Field::kHighHard, Field::kLvcCut,   Field::kLvcRestore};

constexpr float kEps = 0.001f;
constexpr size_t kBufCap = 24;

bool inRange(float x, float lo, float hi) { return x >= lo && x <= hi; }

bool findField(const char* key, Field& f) {
  for (size_t i = 0; i < kFieldCount; ++i) {
    if (strcmp(key, kKeys[i]) == 0) {
      f = static_cast<Field>(i);
      return true;
    }
  }
  return false;
}

bool parseFloat(const char* text, float& out) {
  if (text == nullptr || *text == '\0') return false;
  char* end = nullptr;
  const float v = strtof(text, &end);
  if (end == text || *end != '\0' || !isfinite(v)) return false;
  out = v;
  return true;
}

// Rounds an in-range value to a fixed step, half away from zero. Out-of-range values are left as
// parsed so checkField rejects them. Rounding is done in double so 0.45 (stored as 0.4499999)
// gives 0.45.
bool parseRounded(const char* text, float& out, float lo, float hi, float step) {
  float v = 0.0f;
  if (!parseFloat(text, v)) return false;
  if (inRange(v, lo, hi)) {
    const double s = static_cast<double>(step);
    v = static_cast<float>(lround(static_cast<double>(v) / s) * s);
  }
  out = v;
  return true;
}

// Digits only. Values above 255 are clamped so the range check reports them.
bool parseUint8(const char* text, uint8_t& out) {
  if (text == nullptr || *text == '\0') return false;
  unsigned value = 0;
  for (const char* p = text; *p != '\0'; ++p) {
    if (*p < '0' || *p > '9') return false;
    value = value * 10u + static_cast<unsigned>(*p - '0');
    if (value > 255u) value = 255u;
  }
  out = static_cast<uint8_t>(value);
  return true;
}

// Digits only. Values above 65535 are clamped so the range check reports them.
bool parseUint16(const char* text, uint16_t& out) {
  if (text == nullptr || *text == '\0') return false;
  unsigned value = 0;
  for (const char* p = text; *p != '\0'; ++p) {
    if (*p < '0' || *p > '9') return false;
    value = value * 10u + static_cast<unsigned>(*p - '0');
    if (value > 65535u) value = 65535u;
  }
  out = static_cast<uint16_t>(value);
  return true;
}

// Writes the field only on success, so a failed parse leaves v unchanged.
bool parseField(Values& v, Field f, const char* text) {
  switch (f) {
    case Field::kMinSet:
      return parseRounded(text, v.minSetC, cfg::kSetpointMinC, cfg::kSetpointMaxC, cfg::kTempEntryStepC);
    case Field::kMaxSet:
      return parseRounded(text, v.maxSetC, cfg::kSetpointMinC, cfg::kSetpointMaxC, cfg::kTempEntryStepC);
    case Field::kLowHard:
      return parseRounded(text, v.lowHardC, cfg::kLowHardMinC, cfg::kLowHardMaxC, cfg::kTempEntryStepC);
    case Field::kHighHard:
      return parseRounded(text, v.highHardC, cfg::kHighHardMinC, cfg::kHighHardMaxC, cfg::kTempEntryStepC);
    case Field::kLvcCut:
      return parseRounded(text, v.lvcCutV, cfg::kLvcMinV, cfg::kLvcMaxV, cfg::kLvcEntryStepV);
    case Field::kLvcRestore:
      return parseRounded(text, v.lvcRestoreV, cfg::kLvcMinV, cfg::kLvcRestoreMaxV, cfg::kLvcEntryStepV);
    case Field::kTempOffset:
      return parseRounded(text, v.tempOffsetC, -cfg::kTempOffsetLimitC, cfg::kTempOffsetLimitC,
                          cfg::kTempEntryStepC);
    case Field::kTzIndex: return parseUint8(text, v.tzIndex);
    case Field::kApTimeout: return parseUint16(text, v.apTimeoutMin);
    case Field::kMode:
      if (strcmp(text, "AUTO") == 0) { v.manualMode = false; return true; }
      if (strcmp(text, "MANUAL") == 0) { v.manualMode = true; return true; }
      return false;
    case Field::kManualOn:
      if (strcmp(text, "ON") == 0) { v.manualOn = true; return true; }
      if (strcmp(text, "OFF") == 0) { v.manualOn = false; return true; }
      return false;
    case Field::kCount: break;
  }
  return false;
}

Error checkField(const Values& v, Field f) {
  switch (f) {
    case Field::kMinSet:
      return inRange(v.minSetC, cfg::kSetpointMinC, cfg::kSetpointMaxC) ? Error::kNone
                                                                        : Error::kRangeMinSet;
    case Field::kMaxSet:
      return inRange(v.maxSetC, cfg::kSetpointMinC, cfg::kSetpointMaxC) ? Error::kNone
                                                                        : Error::kRangeMaxSet;
    case Field::kLowHard:
      return inRange(v.lowHardC, cfg::kLowHardMinC, cfg::kLowHardMaxC) ? Error::kNone
                                                                       : Error::kRangeLowHard;
    case Field::kHighHard:
      return inRange(v.highHardC, cfg::kHighHardMinC, cfg::kHighHardMaxC) ? Error::kNone
                                                                          : Error::kRangeHighHard;
    case Field::kLvcCut:
      return inRange(v.lvcCutV, cfg::kLvcMinV, cfg::kLvcMaxV) ? Error::kNone : Error::kRangeLvcCut;
    case Field::kLvcRestore:
      return inRange(v.lvcRestoreV, cfg::kLvcMinV, cfg::kLvcRestoreMaxV) ? Error::kNone
                                                                         : Error::kRangeLvcRestore;
    case Field::kTzIndex:
      return v.tzIndex <= cfg::kTzIndexMax ? Error::kNone : Error::kRangeTzIndex;
    case Field::kApTimeout:
      return v.apTimeoutMin >= cfg::kApTimeoutMinMin && v.apTimeoutMin <= cfg::kApTimeoutMaxMin
                 ? Error::kNone
                 : Error::kRangeApTimeout;
    case Field::kTempOffset:
      return inRange(v.tempOffsetC, -cfg::kTempOffsetLimitC, cfg::kTempOffsetLimitC)
                 ? Error::kNone
                 : Error::kRangeTempOffset;
    case Field::kMode:
    case Field::kManualOn:
    case Field::kCount:
      break;
  }
  return Error::kNone;
}

Error checkRanges(const Values& v) {
  for (size_t i = 0; i < kFieldCount; ++i) {
    const Error e = checkField(v, static_cast<Field>(i));
    if (e != Error::kNone) return e;
  }
  return Error::kNone;
}

Error checkCross(const Values& v) {
  if (v.minSetC < v.lowHardC + cfg::kMinSetAboveLowHardC - kEps) return Error::kMinSetVsLowHard;
  if (v.maxSetC > v.highHardC - cfg::kMaxSetBelowHighHardC + kEps) return Error::kMaxSetVsHighHard;
  if (v.maxSetC < v.minSetC + cfg::kMaxSetAboveMinSetC - kEps) return Error::kMaxSetVsMinSet;
  if (v.lvcRestoreV < v.lvcCutV + cfg::kLvcRestoreAboveCutV - kEps) return Error::kLvcRestoreVsCut;
  return Error::kNone;
}

void copyField(Values& dst, const Values& src, Field f) {
  switch (f) {
    case Field::kMinSet: dst.minSetC = src.minSetC; break;
    case Field::kMaxSet: dst.maxSetC = src.maxSetC; break;
    case Field::kLowHard: dst.lowHardC = src.lowHardC; break;
    case Field::kHighHard: dst.highHardC = src.highHardC; break;
    case Field::kLvcCut: dst.lvcCutV = src.lvcCutV; break;
    case Field::kLvcRestore: dst.lvcRestoreV = src.lvcRestoreV; break;
    case Field::kMode: dst.manualMode = src.manualMode; break;
    case Field::kManualOn: dst.manualOn = src.manualOn; break;
    case Field::kTzIndex: dst.tzIndex = src.tzIndex; break;
    case Field::kApTimeout: dst.apTimeoutMin = src.apTimeoutMin; break;
    case Field::kTempOffset: dst.tempOffsetC = src.tempOffsetC; break;
    case Field::kCount: break;
  }
}

bool formatValue(const Values& v, Field f, char* buf, size_t cap) {
  int n = -1;
  switch (f) {
    case Field::kMinSet: n = snprintf(buf, cap, "%.2f", v.minSetC); break;
    case Field::kMaxSet: n = snprintf(buf, cap, "%.2f", v.maxSetC); break;
    case Field::kLowHard: n = snprintf(buf, cap, "%.2f", v.lowHardC); break;
    case Field::kHighHard: n = snprintf(buf, cap, "%.2f", v.highHardC); break;
    case Field::kLvcCut: n = snprintf(buf, cap, "%.2f", v.lvcCutV); break;
    case Field::kLvcRestore: n = snprintf(buf, cap, "%.2f", v.lvcRestoreV); break;
    case Field::kMode: n = snprintf(buf, cap, "%s", v.manualMode ? "MANUAL" : "AUTO"); break;
    case Field::kManualOn: n = snprintf(buf, cap, "%s", v.manualOn ? "ON" : "OFF"); break;
    case Field::kTzIndex: n = snprintf(buf, cap, "%u", static_cast<unsigned>(v.tzIndex)); break;
    case Field::kApTimeout: n = snprintf(buf, cap, "%u", static_cast<unsigned>(v.apTimeoutMin)); break;
    case Field::kTempOffset: n = snprintf(buf, cap, "%.2f", v.tempOffsetC); break;
    case Field::kCount: break;
  }
  return n >= 0 && static_cast<size_t>(n) < cap;
}

}  // namespace

const char* errorText(Error e) {
  switch (e) {
    case Error::kNone: return "ok";
    case Error::kUnknownKey: return "unknown key";
    case Error::kParse: return "bad value";
    case Error::kRangeMinSet: return "minSet out of range";
    case Error::kRangeMaxSet: return "maxSet out of range";
    case Error::kRangeLowHard: return "lowHard out of range";
    case Error::kRangeHighHard: return "highHard out of range";
    case Error::kRangeLvcCut: return "lvcCut out of range";
    case Error::kRangeLvcRestore: return "lvcRestore out of range";
    case Error::kRangeTzIndex: return "tzIndex out of range";
    case Error::kRangeTempOffset: return "tempOffset out of range";
    case Error::kRangeApTimeout: return "apTimeoutMin out of range";
    case Error::kMinSetVsLowHard: return "minSet must be at least lowHard + 1.0";
    case Error::kMaxSetVsHighHard: return "maxSet must be at most highHard - 1.0";
    case Error::kMaxSetVsMinSet: return "maxSet must be at least minSet + 1.0";
    case Error::kLvcRestoreVsCut: return "lvcRestore must be at least lvcCut + 0.5";
    case Error::kStoreWrite: return "store write failed";
  }
  return "unknown error";
}

Values defaults() {
  Values v{};
  v.minSetC = cfg::kMinSetDefaultC;
  v.maxSetC = cfg::kMaxSetDefaultC;
  v.lowHardC = cfg::kLowHardDefaultC;
  v.highHardC = cfg::kHighHardDefaultC;
  v.lvcCutV = cfg::kLvcCutDefaultV;
  v.lvcRestoreV = cfg::kLvcRestoreDefaultV;
  v.tempOffsetC = cfg::kTempOffsetDefaultC;
  v.tzIndex = cfg::kTzIndexDefault;
  v.apTimeoutMin = cfg::kApTimeoutDefaultMin;
  v.manualMode = false;
  v.manualOn = false;
  return v;
}

Error check(const Values& v) {
  const Error e = checkRanges(v);
  if (e != Error::kNone) return e;
  return checkCross(v);
}

Error applyKey(Values& v, const char* key, const char* text) {
  Field f = Field::kMinSet;
  if (!findField(key, f)) return Error::kUnknownKey;
  Values candidate = v;
  if (!parseField(candidate, f, text)) return Error::kParse;
  const Error e = check(candidate);
  if (e != Error::kNone) return e;
  v = candidate;
  return Error::kNone;
}

Error setField(Values& v, const char* key, const char* text) {
  Field f = Field::kMinSet;
  if (!findField(key, f)) return Error::kUnknownKey;
  Values candidate = v;
  if (!parseField(candidate, f, text)) return Error::kParse;
  const Error e = checkField(candidate, f);
  if (e != Error::kNone) return e;
  v = candidate;
  return Error::kNone;
}

bool lvcCutWarning(float lvcCutV) {
  return lvcCutV < cfg::kLvcWarnMinV || lvcCutV > cfg::kLvcWarnMaxV;
}

size_t countDifferences(const Values& a, const Values& b) {
  size_t n = 0;
  for (size_t i = 0; i < kFieldCount; ++i) {
    char textA[kBufCap];
    char textB[kBufCap];
    const Field f = static_cast<Field>(i);
    formatValue(a, f, textA, sizeof textA);
    formatValue(b, f, textB, sizeof textB);
    if (strcmp(textA, textB) != 0) ++n;
  }
  return n;
}

void Staged::stage(const Values& v) {
  value_ = v;
  pending_ = true;
}

bool Staged::takeStaged(Values& out) {
  if (!pending_) return false;
  out = value_;
  pending_ = false;
  return true;
}

void Staged::amendTzIndex(uint8_t tzIndex) {
  if (pending_) value_.tzIndex = tzIndex;
}

bool formatField(const Values& v, const char* key, char* buf, size_t cap) {
  Field f = Field::kMinSet;
  if (!findField(key, f)) return false;
  return formatValue(v, f, buf, cap);
}

bool load(const IKeyValueStore& store, Values& out) {
  out = defaults();
  const Values d = defaults();
  bool warned = false;

  for (size_t i = 0; i < kFieldCount; ++i) {
    const Field f = static_cast<Field>(i);
    char buf[kBufCap];
    if (!store.read(kKeys[i], buf, sizeof buf)) continue;  // missing: default, silent
    if (!parseField(out, f, buf) || checkField(out, f) != Error::kNone) {
      copyField(out, d, f);
      warned = true;
    }
  }

  if (checkCross(out) != Error::kNone) {
    for (Field f : kLimitFields) copyField(out, d, f);
    warned = true;
  }
  return warned;
}

Error save(IKeyValueStore& store, const Values& v) {
  const Error e = check(v);
  if (e != Error::kNone) return e;
  for (size_t i = 0; i < kFieldCount; ++i) {
    char buf[kBufCap];
    const Field f = static_cast<Field>(i);
    if (!formatValue(v, f, buf, sizeof buf)) return Error::kStoreWrite;
    if (!store.write(kKeys[i], buf)) return Error::kStoreWrite;
  }
  return Error::kNone;
}

}  // namespace settings
