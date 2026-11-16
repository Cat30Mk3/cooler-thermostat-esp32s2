#pragma once
// Build identity for the running image and for the other OTA slot (Maintenance page info block).
// The git hash and build stamp come from scripts/build_info.py; the marker is embedded in every image.

#include <stddef.h>
#include <stdint.h>

#include "ota_check.h"

namespace build_info {

enum class SlotState : uint8_t {
  kNoImage,    // slot does not hold a valid application image
  kNoMarker,   // valid image without build identity (built before step 1)
  kKnown,      // build identity read from the image
};

struct SlotInfo {
  SlotState state = SlotState::kNoImage;
  char label[8] = "";                // partition label, e.g. "app1"
  ota_check::BuildMarker marker = {};  // valid only when state is kKnown
};

const char* gitHash();    // short hash of the running build, "-dirty" when the tree had changes
const char* buildStamp();  // local build time, "YYYY-MM-DD HH:MM"

// Writes "hash|stamp" for the running build. Returns false if it does not fit.
bool formatBuildId(char* out, size_t cap);

// Index of an OTA app partition label ("app0" is 0, "app1" is 1), used to key the install records. -1 for any other label.
int otaSlotIndex(const char* label);

// Reads the other OTA slot once at boot. feedWatchdog is called between chunks.
void scanOtherSlot(void (*feedWatchdog)());
const SlotInfo& otherSlot();

}  // namespace build_info
