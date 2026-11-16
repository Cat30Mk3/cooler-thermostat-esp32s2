#include "build_info.h"

#include <Arduino.h>
#include <esp_ota_ops.h>
#include <esp_partition.h>
#include <stdio.h>
#include <string.h>

#include "build_info_gen.h"
#include "config.h"

namespace build_info {

namespace {

// Read from the other slot by scanOtherSlot(). Keep the text exactly as parsed by ota_check::parseBuildMarker.
__attribute__((used)) const char kBuildMarker[] = "@@CTBUILD:" CT_FW_VERSION "|" BUILD_GIT_HASH "|" BUILD_STAMP ":CTBUILD@@";

// Tags are stored one character up ("@@CTBUILD:" becomes "AADUCVJME;") so this file does not
// contain the marker text, which would let the scan find its own tags in the other slot.
constexpr char kStartEnc[] = "AADUCVJME;";
constexpr char kEndEnc[] = ";DUCVJMEAA";
constexpr size_t kTagLen = 10;
constexpr size_t kScanChunk = 4096;
constexpr size_t kPayloadMax = cfg::kBuildVersionCap + cfg::kBuildHashCap + cfg::kBuildStampCap + 2;  // two separators
constexpr size_t kTailLen = kPayloadMax + kTagLen;

SlotInfo g_other;

void decodeTag(const char* enc, char* out) {
  for (size_t i = 0; i < kTagLen; ++i) out[i] = static_cast<char>(enc[i] - 1);
}

// Naive search; the haystack is at most one scan chunk, so this is cheap.
int indexOf(const uint8_t* hay, size_t hayLen, const char* needle, size_t needleLen) {
  if (hayLen < needleLen) return -1;
  for (size_t i = 0; i + needleLen <= hayLen; ++i) {
    if (memcmp(hay + i, needle, needleLen) == 0) return static_cast<int>(i);
  }
  return -1;
}

SlotState scanPartition(const esp_partition_t* p, void (*feedWatchdog)(), ota_check::BuildMarker& out) {
  // Static: the loop task stack is small (same reason as ota_portal's page buffers).
  static uint8_t window[kScanChunk + kTagLen];
  static uint8_t tail[kTailLen];
  char startTag[kTagLen];
  char endTag[kTagLen];
  decodeTag(kStartEnc, startTag);
  decodeTag(kEndEnc, endTag);

  // Each window overlaps the next by kTagLen bytes, so a start tag cannot fall between chunks.
  for (size_t off = 0; off < p->size; off += kScanChunk) {
    const size_t remaining = p->size - off;
    const size_t n = remaining < kScanChunk + kTagLen ? remaining : kScanChunk + kTagLen;
    if (esp_partition_read(p, off, window, n) != ESP_OK) return SlotState::kNoMarker;
    feedWatchdog();
    const int s = indexOf(window, n, startTag, kTagLen);
    if (s < 0) continue;

    const size_t payloadAt = off + static_cast<size_t>(s) + kTagLen;
    const size_t left = p->size - payloadAt;
    const size_t tailN = left < kTailLen ? left : kTailLen;
    if (esp_partition_read(p, payloadAt, tail, tailN) != ESP_OK) return SlotState::kNoMarker;
    const int e = indexOf(tail, tailN, endTag, kTagLen);
    if (e < 0) return SlotState::kNoMarker;
    if (!ota_check::parseBuildMarker(reinterpret_cast<const char*>(tail), static_cast<size_t>(e), out)) {
      return SlotState::kNoMarker;
    }
    return SlotState::kKnown;
  }
  return SlotState::kNoMarker;
}

}  // namespace

const char* gitHash() { return BUILD_GIT_HASH; }

const char* buildStamp() { return BUILD_STAMP; }

bool formatBuildId(char* out, size_t cap) {
  return snprintf(out, cap, "%s|%s", BUILD_GIT_HASH, BUILD_STAMP) < static_cast<int>(cap);
}

int otaSlotIndex(const char* label) {
  if (label == nullptr) return -1;
  if (strcmp(label, "app0") == 0) return 0;
  if (strcmp(label, "app1") == 0) return 1;
  return -1;
}

void scanOtherSlot(void (*feedWatchdog)()) {
  // The linker drops unreferenced data (--gc-sections), which would leave the marker out of the
  // image. Referencing it here keeps it in flash so other slots can find it.
  static const char* volatile s_markerRef = kBuildMarker;
  (void)s_markerRef;

  g_other = SlotInfo();
  const esp_partition_t* p = esp_ota_get_next_update_partition(nullptr);
  if (!p) {
    Serial.println("Other slot: no update partition");
    return;
  }
  snprintf(g_other.label, sizeof(g_other.label), "%s", p->label);
  esp_app_desc_t desc;
  if (esp_ota_get_partition_description(p, &desc) != ESP_OK) {
    g_other.state = SlotState::kNoImage;
  } else {
    g_other.state = scanPartition(p, feedWatchdog, g_other.marker);
  }
  Serial.printf("Other slot %s: %s\n", g_other.label,
                g_other.state == SlotState::kKnown ? g_other.marker.version
                : g_other.state == SlotState::kNoMarker ? "image without build info"
                                                         : "no valid image");
}

const SlotInfo& otherSlot() { return g_other; }

}  // namespace build_info
