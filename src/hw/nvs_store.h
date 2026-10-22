#pragma once
// NVS-backed key-value store for settings and calibration (design section 8).

#include <Preferences.h>

#include "calibration.h"
#include "settings.h"

class NvsStore : public settings::IKeyValueStore {
 public:
  bool begin();
  bool read(const char* key, char* buf, size_t cap) const override;
  bool write(const char* key, const char* text) override;

 private:
  mutable Preferences prefs_;  // Preferences::isKey is not const in the core
};

// Calibration constants live in the same namespace under their own keys, so a factory
// reset of the settings keys does not change them (design section 8.3).
void loadCalibration(const NvsStore& store, calibration::Linear& volt, calibration::Linear& amp);
bool saveCalibration(NvsStore& store, const calibration::Linear& volt, const calibration::Linear& amp);
