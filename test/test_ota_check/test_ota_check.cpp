// OTA pre-check and health gate (design 16.3, 16.4, 16.8).
#include <unity.h>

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
                        static_cast<int>(ota_check::checkImage(12.49f, head, sizeof(head), 500000, kSlot)));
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

void test_ota_gate_does_nothing_when_not_pending(void) {
  ota_check::HealthGate g;
  g.begin(false, 0);
  TEST_ASSERT_EQUAL_INT(static_cast<int>(ota_check::HealthGate::Action::kNone),
                        static_cast<int>(g.tick(cfg::kOtaHealthTimeoutMs * 2, false, false)));
  TEST_ASSERT_FALSE(g.pending());
}

void test_ota_gate_marks_valid_once_sensor_and_scheduler_hold(void) {
  ota_check::HealthGate g;
  g.begin(true, 1000);
  TEST_ASSERT_EQUAL_INT(static_cast<int>(ota_check::HealthGate::Action::kNone),
                        static_cast<int>(g.tick(2000, true, false)));
  TEST_ASSERT_EQUAL_INT(static_cast<int>(ota_check::HealthGate::Action::kMarkValid),
                        static_cast<int>(g.tick(3000, true, true)));
  TEST_ASSERT_EQUAL_INT(static_cast<int>(ota_check::HealthGate::Action::kNone),
                        static_cast<int>(g.tick(4000, true, true)));
  TEST_ASSERT_FALSE(g.pending());
}

void test_ota_gate_reports_timeout_once_and_stays_pending(void) {
  ota_check::HealthGate g;
  g.begin(true, 0);
  TEST_ASSERT_EQUAL_INT(static_cast<int>(ota_check::HealthGate::Action::kNone),
                        static_cast<int>(g.tick(cfg::kOtaHealthTimeoutMs - 1, true, false)));
  TEST_ASSERT_EQUAL_INT(static_cast<int>(ota_check::HealthGate::Action::kTimedOut),
                        static_cast<int>(g.tick(cfg::kOtaHealthTimeoutMs, true, false)));
  TEST_ASSERT_EQUAL_INT(static_cast<int>(ota_check::HealthGate::Action::kNone),
                        static_cast<int>(g.tick(cfg::kOtaHealthTimeoutMs + 1, true, false)));
  TEST_ASSERT_TRUE(g.pending());
  TEST_ASSERT_EQUAL_INT(static_cast<int>(ota_check::HealthGate::Action::kMarkValid),
                        static_cast<int>(g.tick(cfg::kOtaHealthTimeoutMs + 2, true, true)));
}

void test_ota_gate_timeout_is_correct_across_millis_wrap(void) {
  ota_check::HealthGate g;
  const uint32_t start = 0xFFFFFFF0u;
  g.begin(true, start);
  TEST_ASSERT_EQUAL_INT(static_cast<int>(ota_check::HealthGate::Action::kNone),
                        static_cast<int>(g.tick(start + cfg::kOtaHealthTimeoutMs - 1, false, false)));
  TEST_ASSERT_EQUAL_INT(static_cast<int>(ota_check::HealthGate::Action::kTimedOut),
                        static_cast<int>(g.tick(start + cfg::kOtaHealthTimeoutMs, false, false)));
}

int main(void) {
  UNITY_BEGIN();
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
  RUN_TEST(test_ota_gate_does_nothing_when_not_pending);
  RUN_TEST(test_ota_gate_marks_valid_once_sensor_and_scheduler_hold);
  RUN_TEST(test_ota_gate_reports_timeout_once_and_stays_pending);
  RUN_TEST(test_ota_gate_timeout_is_correct_across_millis_wrap);
  return UNITY_END();
}
