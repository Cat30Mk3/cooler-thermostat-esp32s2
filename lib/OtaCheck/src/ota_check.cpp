#include "ota_check.h"

#include "config.h"

namespace ota_check {

namespace {

// esp_app_desc_t magic word 0xABCD5432, little-endian in the image.
constexpr uint8_t kAppDescMagicBytes[4] = {0x32, 0x54, 0xCD, 0xAB};

// True if the NUL-terminated version field contains "TEST".
bool versionHasTest(const uint8_t* v, size_t n) {
  size_t len = 0;
  while (len < n && v[len] != 0) ++len;
  for (size_t i = 0; i + 4 <= len; ++i) {
    if (v[i] == 'T' && v[i + 1] == 'E' && v[i + 2] == 'S' && v[i + 3] == 'T') return true;
  }
  return false;
}

}  // namespace

Reject checkImage(float batteryV, const uint8_t* head, size_t headLen, size_t imageSize, size_t slotSize) {
  // Written so that a NaN voltage is rejected.
  if (!(batteryV >= cfg::kOtaMinBatteryV)) return Reject::kBatteryLow;
  if (imageSize < cfg::kOtaImageHeaderBytes || headLen < cfg::kOtaImageHeaderBytes) return Reject::kTooSmall;
  if (imageSize > slotSize) return Reject::kTooLarge;
  if (head[0] != cfg::kOtaImageMagic) return Reject::kBadMagic;

  const uint16_t chip = static_cast<uint16_t>(head[cfg::kOtaChipIdOffset] | (head[cfg::kOtaChipIdOffset + 1] << 8));
  if (chip != cfg::kOtaChipIdEsp32S2) return Reject::kWrongChip;

  for (size_t i = 0; i + 4 <= headLen; ++i) {
    if (head[i] != kAppDescMagicBytes[0] || head[i + 1] != kAppDescMagicBytes[1] ||
        head[i + 2] != kAppDescMagicBytes[2] || head[i + 3] != kAppDescMagicBytes[3]) {
      continue;
    }
    if (i + cfg::kOtaAppDescBytes > headLen) return Reject::kNoAppDesc;
    const uint8_t* version = head + i + cfg::kOtaAppDescVersionOffset;
    if (versionHasTest(version, cfg::kOtaAppDescVersionLen)) return Reject::kTestBuild;
    return Reject::kNone;
  }
  return Reject::kNoAppDesc;
}

void HealthGate::begin(bool pendingVerify, uint32_t nowMs) {
  pending_ = pendingVerify;
  timeoutReported_ = false;
  startMs_ = nowMs;
}

HealthGate::Action HealthGate::tick(uint32_t nowMs, bool sensorOk, bool schedulerOk) {
  if (!pending_) return Action::kNone;
  if (sensorOk && schedulerOk) {
    pending_ = false;
    return Action::kMarkValid;
  }
  // Unsigned subtraction keeps the elapsed time correct across millis() wrap.
  if (!timeoutReported_ && static_cast<uint32_t>(nowMs - startMs_) >= cfg::kOtaHealthTimeoutMs) {
    timeoutReported_ = true;
    return Action::kTimedOut;
  }
  return Action::kNone;
}

}  // namespace ota_check
