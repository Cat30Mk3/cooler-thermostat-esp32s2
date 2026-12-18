#pragma once
// User settings: defaults, validation (design section 8.1), and load/save through a
// key-value store. Values are stored as text, one key each.

#include <stddef.h>
#include <stdint.h>

namespace settings {

struct Values {
  float minSetC;
  float maxSetC;
  float lowHardC;
  float highHardC;
  float lvcCutV;
  float lvcRestoreV;
  float tempOffsetC;
  uint8_t tzIndex;
  uint16_t apTimeoutMin;  // AP closes after this many minutes with no request
  bool manualMode;  // false = AUTO, true = MANUAL
  bool manualOn;
};

// Implemented by the hardware layer (NVS) and by test fakes.
class IKeyValueStore {
 public:
  virtual ~IKeyValueStore() = default;
  // Copies the stored text for key into buf (NUL-terminated). Returns false if absent.
  virtual bool read(const char* key, char* buf, size_t cap) const = 0;
  virtual bool write(const char* key, const char* text) = 0;
};

enum class Error : uint8_t {
  kNone,
  kUnknownKey,
  kParse,
  kRangeMinSet,
  kRangeMaxSet,
  kRangeLowHard,
  kRangeHighHard,
  kRangeLvcCut,
  kRangeLvcRestore,
  kRangeTzIndex,
  kRangeTempOffset,
  kRangeApTimeout,
  kMinSetVsLowHard,
  kMaxSetVsHighHard,
  kMaxSetVsMinSet,
  kLvcRestoreVsCut,
  kStoreWrite,
};

const char* errorText(Error e);
Values defaults();

// Range checks, then cross-rule checks. Returns the first violation found.
Error check(const Values& v);

// Sets one key from text on a copy, then checks the copy. v is unchanged on error.
Error applyKey(Values& v, const char* key, const char* text);

// Sets one key with the range check only. Cross rules are not checked, so a form can set
// several keys and call check() once on the whole candidate. v is unchanged on error.
Error setField(Values& v, const char* key, const char* text);

// True when lvcCut is outside the 11.0-12.0 V band (a warning, not a rejection).
bool lvcCutWarning(float lvcCutV);

// Number of the eleven stored settings whose formatted text differs between a and b.
size_t countDifferences(const Values& a, const Values& b);

// One pending candidate, handed from the portal to the control loop. The loop takes it
// once per pass, so the active settings change between passes only.
class Staged {
 public:
  void stage(const Values& v);
  bool takeStaged(Values& out);
  // Changes the zone of a pending candidate only, so a zone saved elsewhere is not reverted later.
  void amendTzIndex(uint8_t tzIndex);

 private:
  Values value_{};
  bool pending_ = false;
};

// Formats one key into buf. Returns false if buf is too small or the key is unknown.
bool formatField(const Values& v, const char* key, char* buf, size_t cap);

// Loads all keys. A missing key uses its default silently. A bad key uses its default
// and sets the return value to true. A cross-rule failure resets the six limit keys
// (minSet, maxSet, lowHard, highHard, lvcCut, lvcRestore) to defaults.
bool load(const IKeyValueStore& store, Values& out);

// Writes all keys only if check() passes. Returns the first error, or kNone.
Error save(IKeyValueStore& store, const Values& v);

}  // namespace settings
