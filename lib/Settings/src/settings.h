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

// Formats one key into buf. Returns false if buf is too small or the key is unknown.
bool formatField(const Values& v, const char* key, char* buf, size_t cap);

// Loads all keys. A missing key uses its default silently. A bad key uses its default
// and sets the return value to true. A cross-rule failure resets the six limit keys
// (minSet, maxSet, lowHard, highHard, lvcCut, lvcRestore) to defaults.
bool load(const IKeyValueStore& store, Values& out);

// Writes all keys only if check() passes. Returns the first error, or kNone.
Error save(IKeyValueStore& store, const Values& v);

}  // namespace settings
