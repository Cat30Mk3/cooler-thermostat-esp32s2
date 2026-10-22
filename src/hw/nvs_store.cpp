#include "nvs_store.h"

#include <Arduino.h>
#include <math.h>
#include <string.h>

namespace {

constexpr const char* kNamespace = "cooler";
constexpr size_t kCalBufCap = 24;

bool readFloat(const NvsStore& store, const char* key, float& out) {
  char buf[kCalBufCap];
  if (!store.read(key, buf, sizeof buf)) return false;
  char* end = nullptr;
  const float v = strtof(buf, &end);
  if (end == buf || *end != '\0' || !isfinite(v)) return false;
  out = v;
  return true;
}

bool writeFloat(NvsStore& store, const char* key, float v) {
  char buf[kCalBufCap];
  snprintf(buf, sizeof buf, "%.6f", static_cast<double>(v));
  return store.write(key, buf);
}

}  // namespace

bool NvsStore::begin() { return prefs_.begin(kNamespace, false); }

bool NvsStore::read(const char* key, char* buf, size_t cap) const {
  if (!prefs_.isKey(key)) return false;
  const String s = prefs_.getString(key, "");
  if (s.length() == 0 || static_cast<size_t>(s.length()) >= cap) return false;
  strcpy(buf, s.c_str());
  return true;
}

bool NvsStore::write(const char* key, const char* text) {
  return prefs_.putString(key, text) > 0;
}

void loadCalibration(const NvsStore& store, calibration::Linear& volt, calibration::Linear& amp) {
  const calibration::Linear d = calibration::defaults();
  volt = d;
  amp = d;
  float v = 0.0f;
  if (readFloat(store, "volt_gain", v)) volt.gain = v;
  if (readFloat(store, "volt_off", v)) volt.offset = v;
  if (readFloat(store, "amp_gain", v)) amp.gain = v;
  if (readFloat(store, "amp_off", v)) amp.offset = v;
}

bool saveCalibration(NvsStore& store, const calibration::Linear& volt, const calibration::Linear& amp) {
  bool ok = writeFloat(store, "volt_gain", volt.gain);
  ok = writeFloat(store, "volt_off", volt.offset) && ok;
  ok = writeFloat(store, "amp_gain", amp.gain) && ok;
  ok = writeFloat(store, "amp_off", amp.offset) && ok;
  return ok;
}
