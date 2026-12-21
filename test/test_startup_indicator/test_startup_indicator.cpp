// Enhancement 001: startup success indicator timing (red and yellow alternate after init).
#include <stdint.h>
#include <unity.h>

#include "config.h"
#include "startup_indicator.h"

namespace {

constexpr uint32_t kInitDone = 123456u;  // an arbitrary boot time, not zero

void test_active_for_hold_period_only() {
  TEST_ASSERT_TRUE(startup_indicator::active(kInitDone, kInitDone));
  TEST_ASSERT_TRUE(startup_indicator::active(kInitDone + cfg::kStartupHoldMs - 1u, kInitDone));
  TEST_ASSERT_FALSE(startup_indicator::active(kInitDone + cfg::kStartupHoldMs, kInitDone));
  TEST_ASSERT_FALSE(startup_indicator::active(kInitDone + 60000u, kInitDone));
}

void test_time_before_init_is_inactive() {
  TEST_ASSERT_FALSE(startup_indicator::active(kInitDone - 1u, kInitDone));
  TEST_ASSERT_FALSE(startup_indicator::redOn(kInitDone - 1u, kInitDone));
  TEST_ASSERT_FALSE(startup_indicator::yellowOn(kInitDone - 1u, kInitDone));
}

void test_sequence_is_red_off_yellow_off() {
  const uint32_t s = cfg::kStartupStepMs;
  // Step 0: red on, yellow off.
  TEST_ASSERT_TRUE(startup_indicator::redOn(kInitDone, kInitDone));
  TEST_ASSERT_FALSE(startup_indicator::yellowOn(kInitDone, kInitDone));
  // Step 1: both off.
  TEST_ASSERT_FALSE(startup_indicator::redOn(kInitDone + s, kInitDone));
  TEST_ASSERT_FALSE(startup_indicator::yellowOn(kInitDone + s, kInitDone));
  // Step 2: yellow on, red off.
  TEST_ASSERT_FALSE(startup_indicator::redOn(kInitDone + 2u * s, kInitDone));
  TEST_ASSERT_TRUE(startup_indicator::yellowOn(kInitDone + 2u * s, kInitDone));
  // Step 3: both off.
  TEST_ASSERT_FALSE(startup_indicator::redOn(kInitDone + 3u * s, kInitDone));
  TEST_ASSERT_FALSE(startup_indicator::yellowOn(kInitDone + 3u * s, kInitDone));
  // Next cycle starts with red again.
  TEST_ASSERT_TRUE(startup_indicator::redOn(kInitDone + 4u * s, kInitDone));
}

void test_hold_period_has_expected_red_and_yellow_time() {
  // 5000 ms is ten 500 ms steps. Red is on in steps 0, 4 and 8 (3 steps). Yellow is on in
  // steps 2 and 6 (2 steps). Sampling every 10 ms gives 50 samples per step.
  uint32_t redSamples = 0;
  uint32_t yellowSamples = 0;
  for (uint32_t t = 0; t < cfg::kStartupHoldMs; t += 10u) {
    if (startup_indicator::redOn(kInitDone + t, kInitDone)) ++redSamples;
    if (startup_indicator::yellowOn(kInitDone + t, kInitDone)) ++yellowSamples;
  }
  TEST_ASSERT_EQUAL_UINT32(3u * 50u, redSamples);
  TEST_ASSERT_EQUAL_UINT32(2u * 50u, yellowSamples);
}

void test_colours_never_on_together() {
  for (uint32_t t = 0; t < cfg::kStartupHoldMs + 2000u; t += 10u) {
    TEST_ASSERT_FALSE(startup_indicator::redOn(kInitDone + t, kInitDone) &&
                      startup_indicator::yellowOn(kInitDone + t, kInitDone));
  }
}

void test_colours_off_after_hold() {
  for (uint32_t t = cfg::kStartupHoldMs; t < cfg::kStartupHoldMs + 4000u; t += 50u) {
    TEST_ASSERT_FALSE(startup_indicator::redOn(kInitDone + t, kInitDone));
    TEST_ASSERT_FALSE(startup_indicator::yellowOn(kInitDone + t, kInitDone));
  }
}

}  // namespace

void setUp(void) {}
void tearDown(void) {}

int main(void) {
  UNITY_BEGIN();
  RUN_TEST(test_active_for_hold_period_only);
  RUN_TEST(test_time_before_init_is_inactive);
  RUN_TEST(test_sequence_is_red_off_yellow_off);
  RUN_TEST(test_hold_period_has_expected_red_and_yellow_time);
  RUN_TEST(test_colours_never_on_together);
  RUN_TEST(test_colours_off_after_hold);
  return UNITY_END();
}
