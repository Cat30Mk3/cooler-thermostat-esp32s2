#pragma once
// OTA image pre-check and post-update health gate (design section 16.3, 16.4, 16.8).
// Pure logic: the caller reads the uploaded image head and the battery voltage, and
// performs the flash write, the boot-slot switch and the rollback reboot.

#include <stddef.h>
#include <stdint.h>

namespace ota_check {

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

// Post-update health gate (16.3 step 6). After an update the new image must report all
// three health bits within the timeout, then it is marked valid. Otherwise it rolls back.
class HealthGate {
 public:
  enum class Action : uint8_t {
    kNone,
    kMarkValid,  // all health bits held: mark the running image valid (once)
    kRollback,   // timeout passed first: roll back and reboot (once)
  };

  // pendingVerify: the running image was installed by OTA and is not yet marked valid.
  void begin(bool pendingVerify, uint32_t nowMs);

  // Call each pass with the current health bits and millis().
  Action tick(uint32_t nowMs, bool sensorOk, bool schedulerOk, bool webOk);

  bool pending() const { return pending_; }

 private:
  bool pending_ = false;
  uint32_t startMs_ = 0;
};

}  // namespace ota_check
