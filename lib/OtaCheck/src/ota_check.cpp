#include "ota_check.h"

#include <math.h>
#include <string.h>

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

BatteryWindow::BatteryWindow(uint8_t capacity) : capacity_(capacity > kMaxSamples ? kMaxSamples : capacity) {}

void BatteryWindow::push(float volts) {
  if (!(volts == volts)) {  // NaN: no valid reading, start over
    count_ = 0;
    next_ = 0;
    return;
  }
  samples_[next_] = volts;
  next_ = static_cast<uint8_t>((next_ + 1) % capacity_);
  if (count_ < capacity_) ++count_;
}

float BatteryWindow::mean() const {
  if (count_ < capacity_) return NAN;
  float sum = 0.0f;
  for (uint8_t i = 0; i < count_; ++i) sum += samples_[i];
  return sum / static_cast<float>(count_);
}

bool parseBuildMarker(const char* text, size_t len, BuildMarker& out) {
  // Split into three fields on exactly two '|' separators.
  const char* fields[3];
  size_t lens[3];
  size_t field = 0;
  size_t start = 0;
  for (size_t i = 0; i <= len; ++i) {
    if (i == len || text[i] == '|') {
      if (field >= 3) return false;
      fields[field] = text + start;
      lens[field] = i - start;
      ++field;
      start = i + 1;
    }
  }
  if (field != 3) return false;
  if (lens[0] == 0 || lens[0] > cfg::kBuildVersionCap) return false;
  if (lens[1] == 0 || lens[1] > cfg::kBuildHashCap) return false;
  if (lens[2] == 0 || lens[2] > cfg::kBuildStampCap) return false;

  for (size_t i = 0; i < lens[0]; ++i) out.version[i] = fields[0][i];
  out.version[lens[0]] = '\0';
  for (size_t i = 0; i < lens[1]; ++i) out.hash[i] = fields[1][i];
  out.hash[lens[1]] = '\0';
  for (size_t i = 0; i < lens[2]; ++i) out.stamp[i] = fields[2][i];
  out.stamp[lens[2]] = '\0';
  return true;
}

bool recordMatches(const char* record, const char* buildId) {
  if (record == nullptr || buildId == nullptr || record[0] == '\0') return false;
  return strcmp(record, buildId) == 0;
}

}  // namespace ota_check

