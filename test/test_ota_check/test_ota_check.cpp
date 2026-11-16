// OTA image pre-check (design 16.3, 16.4, 16.8).
#include <unity.h>

#include <math.h>
#include <string.h>

#include "config.h"
#include "ota_check.h"

namespace {

constexpr size_t kSlot = 1700000;

// Builds a plausible ESP32-S2 image head: magic, chip ID, and an app descriptor at 0x20
// with the given version string.
void buildHead(uint8_t* head, size_t len, uint16_t chip, const char* version) {
  memset(head, 0, len);
  head[0] = cfg::kOtaImageMagic;
  head[cfg::kOtaChipIdOffset] = static_cast<uint8_t>(chip & 0xFF);
  head[cfg::kOtaChipIdOffset + 1] = static_cast<uint8_t>(chip >> 8);
  const size_t d = 0x20;
  head[d + 0] = 0x32;
  head[d + 1] = 0x54;
  head[d + 2] = 0xCD;
  head[d + 3] = 0xAB;
  strncpy(reinterpret_cast<char*>(head + d + cfg::kOtaAppDescVersionOffset), version, cfg::kOtaAppDescVersionLen - 1);
}

}  // namespace

void setUp(void) {}
void tearDown(void) {}

void test_ota_battery_below_minimum_is_refused(void) {
  uint8_t head[cfg::kOtaImageHeadBytes];
  buildHead(head, sizeof(head), cfg::kOtaChipIdEsp32S2, "0.4.0");
  TEST_ASSERT_EQUAL_INT(static_cast<int>(ota_check::Reject::kBatteryLow),
                        static_cast<int>(ota_check::checkImage(11.99f, head, sizeof(head), 500000, kSlot)));
}

void test_ota_battery_nan_is_refused(void) {
  uint8_t head[cfg::kOtaImageHeadBytes];
  buildHead(head, sizeof(head), cfg::kOtaChipIdEsp32S2, "0.4.0");
  TEST_ASSERT_EQUAL_INT(static_cast<int>(ota_check::Reject::kBatteryLow),
                        static_cast<int>(ota_check::checkImage(__builtin_nanf(""), head, sizeof(head), 500000, kSlot)));
}

void test_ota_battery_at_minimum_is_accepted(void) {
  uint8_t head[cfg::kOtaImageHeadBytes];
  buildHead(head, sizeof(head), cfg::kOtaChipIdEsp32S2, "0.4.0");
  TEST_ASSERT_EQUAL_INT(static_cast<int>(ota_check::Reject::kNone),
                        static_cast<int>(ota_check::checkImage(cfg::kOtaMinBatteryV, head, sizeof(head), 500000, kSlot)));
}

void test_ota_truncated_header_is_refused(void) {
  uint8_t head[cfg::kOtaImageHeadBytes];
  buildHead(head, sizeof(head), cfg::kOtaChipIdEsp32S2, "0.4.0");
  TEST_ASSERT_EQUAL_INT(static_cast<int>(ota_check::Reject::kTooSmall),
                        static_cast<int>(ota_check::checkImage(13.0f, head, sizeof(head), 10, kSlot)));
}

void test_ota_image_larger_than_slot_is_refused(void) {
  uint8_t head[cfg::kOtaImageHeadBytes];
  buildHead(head, sizeof(head), cfg::kOtaChipIdEsp32S2, "0.4.0");
  TEST_ASSERT_EQUAL_INT(static_cast<int>(ota_check::Reject::kTooLarge),
                        static_cast<int>(ota_check::checkImage(13.0f, head, sizeof(head), kSlot + 1, kSlot)));
  TEST_ASSERT_EQUAL_INT(static_cast<int>(ota_check::Reject::kNone),
                        static_cast<int>(ota_check::checkImage(13.0f, head, sizeof(head), kSlot, kSlot)));
}

void test_ota_bad_magic_is_refused(void) {
  uint8_t head[cfg::kOtaImageHeadBytes];
  buildHead(head, sizeof(head), cfg::kOtaChipIdEsp32S2, "0.4.0");
  head[0] = 0x00;
  TEST_ASSERT_EQUAL_INT(static_cast<int>(ota_check::Reject::kBadMagic),
                        static_cast<int>(ota_check::checkImage(13.0f, head, sizeof(head), 500000, kSlot)));
}

void test_ota_wrong_chip_is_refused(void) {
  uint8_t head[cfg::kOtaImageHeadBytes];
  buildHead(head, sizeof(head), 5, "0.4.0");  // 5 = ESP32-C3
  TEST_ASSERT_EQUAL_INT(static_cast<int>(ota_check::Reject::kWrongChip),
                        static_cast<int>(ota_check::checkImage(13.0f, head, sizeof(head), 500000, kSlot)));
}

void test_ota_missing_app_descriptor_is_refused(void) {
  uint8_t head[cfg::kOtaImageHeadBytes];
  buildHead(head, sizeof(head), cfg::kOtaChipIdEsp32S2, "0.4.0");
  memset(head + 0x20, 0, 4);
  TEST_ASSERT_EQUAL_INT(static_cast<int>(ota_check::Reject::kNoAppDesc),
                        static_cast<int>(ota_check::checkImage(13.0f, head, sizeof(head), 500000, kSlot)));
}

void test_ota_truncated_app_descriptor_is_refused(void) {
  uint8_t head[cfg::kOtaImageHeadBytes];
  buildHead(head, sizeof(head), cfg::kOtaChipIdEsp32S2, "0.4.0");
  // Head ends inside the descriptor version field.
  TEST_ASSERT_EQUAL_INT(static_cast<int>(ota_check::Reject::kNoAppDesc),
                        static_cast<int>(ota_check::checkImage(13.0f, head, 0x20 + 20, 500000, kSlot)));
}

void test_ota_test_version_is_refused(void) {
  uint8_t head[cfg::kOtaImageHeadBytes];
  buildHead(head, sizeof(head), cfg::kOtaChipIdEsp32S2, "0.4.0-TEST");
  TEST_ASSERT_EQUAL_INT(static_cast<int>(ota_check::Reject::kTestBuild),
                        static_cast<int>(ota_check::checkImage(13.0f, head, sizeof(head), 500000, kSlot)));
}

void test_ota_release_version_is_accepted(void) {
  uint8_t head[cfg::kOtaImageHeadBytes];
  buildHead(head, sizeof(head), cfg::kOtaChipIdEsp32S2, "0.4.1");
  TEST_ASSERT_EQUAL_INT(static_cast<int>(ota_check::Reject::kNone),
                        static_cast<int>(ota_check::checkImage(13.0f, head, sizeof(head), 500000, kSlot)));
}

void test_ota_test_word_after_version_terminator_is_ignored(void) {
  uint8_t head[cfg::kOtaImageHeadBytes];
  buildHead(head, sizeof(head), cfg::kOtaChipIdEsp32S2, "0.4.1");
  memcpy(head + 0x20 + cfg::kOtaAppDescVersionOffset + 8, "TEST", 4);  // after the NUL
  TEST_ASSERT_EQUAL_INT(static_cast<int>(ota_check::Reject::kNone),
                        static_cast<int>(ota_check::checkImage(13.0f, head, sizeof(head), 500000, kSlot)));
}

void test_battery_window_is_nan_until_full(void) {
  ota_check::BatteryWindow w(cfg::kOtaBatterySamples);
  for (int i = 0; i < cfg::kOtaBatterySamples - 1; ++i) w.push(12.7f);
  TEST_ASSERT_TRUE(isnan(w.mean()));
  w.push(12.7f);
  TEST_ASSERT_FLOAT_WITHIN(0.001f, 12.7f, w.mean());
}

void test_battery_window_mean_follows_rolling_samples(void) {
  ota_check::BatteryWindow w(3);
  w.push(12.0f);
  w.push(12.3f);
  w.push(12.6f);
  TEST_ASSERT_FLOAT_WITHIN(0.001f, 12.3f, w.mean());
  w.push(13.2f);  // drops 12.0
  TEST_ASSERT_FLOAT_WITHIN(0.001f, 12.7f, w.mean());
}

void test_battery_window_nan_restarts_the_window(void) {
  ota_check::BatteryWindow w(2);
  w.push(12.8f);
  w.push(NAN);
  w.push(12.8f);
  TEST_ASSERT_TRUE(isnan(w.mean()));
  w.push(12.8f);
  TEST_ASSERT_FLOAT_WITHIN(0.001f, 12.8f, w.mean());
}

void test_build_marker_parses_version_hash_and_stamp(void) {
  const char* text = "0.4.10|a1b2c3d-dirty|2026-11-16 08:43";
  ota_check::BuildMarker m;
  TEST_ASSERT_TRUE(ota_check::parseBuildMarker(text, strlen(text), m));
  TEST_ASSERT_EQUAL_STRING("0.4.10", m.version);
  TEST_ASSERT_EQUAL_STRING("a1b2c3d-dirty", m.hash);
  TEST_ASSERT_EQUAL_STRING("2026-11-16 08:43", m.stamp);
}

void test_build_marker_rejects_missing_field(void) {
  const char* text = "0.4.10|a1b2c3d";
  ota_check::BuildMarker m;
  TEST_ASSERT_FALSE(ota_check::parseBuildMarker(text, strlen(text), m));
}

void test_build_marker_rejects_extra_field(void) {
  const char* text = "0.4.10|a1b2c3d|2026-11-16 08:43|extra";
  ota_check::BuildMarker m;
  TEST_ASSERT_FALSE(ota_check::parseBuildMarker(text, strlen(text), m));
}

void test_build_marker_rejects_empty_field(void) {
  const char* text = "0.4.10||2026-11-16 08:43";
  ota_check::BuildMarker m;
  TEST_ASSERT_FALSE(ota_check::parseBuildMarker(text, strlen(text), m));
}

void test_build_marker_rejects_overlong_field(void) {
  const char* text = "0.4.10|a1b2c3d|2026-11-16 08:43 and more text here";
  ota_check::BuildMarker m;
  TEST_ASSERT_FALSE(ota_check::parseBuildMarker(text, strlen(text), m));
}

void test_record_matches_same_build_id(void) {
  TEST_ASSERT_TRUE(ota_check::recordMatches("6295203|2026-11-16 11:08:05", "6295203|2026-11-16 11:08:05"));
}

void test_record_differs_on_stamp(void) {
  TEST_ASSERT_FALSE(ota_check::recordMatches("6295203|2026-11-16 11:06:00", "6295203|2026-11-16 11:08:05"));
}

void test_record_differs_on_hash(void) {
  TEST_ASSERT_FALSE(ota_check::recordMatches("b816503|2026-11-16 11:08:05", "6295203|2026-11-16 11:08:05"));
}

void test_empty_record_never_matches(void) {
  TEST_ASSERT_FALSE(ota_check::recordMatches("", "6295203|2026-11-16 11:08:05"));
  TEST_ASSERT_FALSE(ota_check::recordMatches(nullptr, "6295203|2026-11-16 11:08:05"));
}

int main(void) {
  UNITY_BEGIN();
  RUN_TEST(test_record_matches_same_build_id);
  RUN_TEST(test_record_differs_on_stamp);
  RUN_TEST(test_record_differs_on_hash);
  RUN_TEST(test_empty_record_never_matches);
  RUN_TEST(test_ota_battery_below_minimum_is_refused);
  RUN_TEST(test_ota_battery_nan_is_refused);
  RUN_TEST(test_ota_battery_at_minimum_is_accepted);
  RUN_TEST(test_ota_truncated_header_is_refused);
  RUN_TEST(test_ota_image_larger_than_slot_is_refused);
  RUN_TEST(test_ota_bad_magic_is_refused);
  RUN_TEST(test_ota_wrong_chip_is_refused);
  RUN_TEST(test_ota_missing_app_descriptor_is_refused);
  RUN_TEST(test_ota_truncated_app_descriptor_is_refused);
  RUN_TEST(test_ota_test_version_is_refused);
  RUN_TEST(test_ota_release_version_is_accepted);
  RUN_TEST(test_ota_test_word_after_version_terminator_is_ignored);
  RUN_TEST(test_battery_window_is_nan_until_full);
  RUN_TEST(test_battery_window_mean_follows_rolling_samples);
  RUN_TEST(test_battery_window_nan_restarts_the_window);
  RUN_TEST(test_build_marker_parses_version_hash_and_stamp);
  RUN_TEST(test_build_marker_rejects_missing_field);
  RUN_TEST(test_build_marker_rejects_extra_field);
  RUN_TEST(test_build_marker_rejects_empty_field);
  RUN_TEST(test_build_marker_rejects_overlong_field);
  return UNITY_END();
}
