#pragma once
// OTA image pre-check and post-update health gate (design section 16.3, 16.4, 16.8).
// Pure logic: the caller reads the uploaded image head and the battery voltage, and
// performs the flash write, the boot-slot switch and the rollback reboot.

#include <stddef.h>
#include <stdint.h>

#include "config.h"

namespace ota_check {

// Build identity stored in each image as "version|hash|stamp" (see src/hw/build_info.cpp).
struct BuildMarker {
  char version[cfg::kBuildVersionCap + 1];
  char hash[cfg::kBuildHashCap + 1];
  char stamp[cfg::kBuildStampCap + 1];
};

// Parses the payload between the marker tags. Returns false unless all three fields are
// present, non-empty and within their caps.
bool parseBuildMarker(const char* text, size_t len, BuildMarker& out);

// True when a stored install record equals the build ID ("hash|stamp"). An empty record never matches.
bool recordMatches(const char* record, const char* buildId);

enum class Reject : uint8_t {
  kNone,
  kBatteryLow,  // 12 V below the minimum for an update (16.3 step 3)
  kTooSmall,    // image shorter than the ESP32 image header
  kTooLarge,    // image does not fit the inactive slot
  kBadMagic,    // first byte is not the ESP32 image magic
  kWrongChip,   // header chip ID is not ESP32-S2
  kNoAppDesc,   // application descriptor not found in the image head
  kTestBuild,   // version string contains "TEST" (design 8.6)
};

// Checks in the order the user sees them. head: the first headLen bytes of the image.
// imageSize: total upload size. slotSize: size of the inactive app slot.
Reject checkImage(float batteryV, const uint8_t* head, size_t headLen, size_t imageSize, size_t slotSize);

// Rolling mean of 12 V readings. mean() is NaN until `capacity` valid samples have been
// pushed, so one reading cannot open the update gate. A NaN push clears the window.
class BatteryWindow {
 public:
  explicit BatteryWindow(uint8_t capacity);
  void push(float volts);
  float mean() const;

 private:
  static constexpr uint8_t kMaxSamples = 16;
  float samples_[kMaxSamples] = {};
  uint8_t capacity_;
  uint8_t count_ = 0;
  uint8_t next_ = 0;
};

}  // namespace ota_check
