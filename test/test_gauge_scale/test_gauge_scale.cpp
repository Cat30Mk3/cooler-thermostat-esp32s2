// Enhancement 002: main page gauge pointer angle (arc start, end, middle, clamping, empty range).
#include <math.h>
#include <unity.h>

#include "config.h"
#include "gauge_scale.h"

namespace {

constexpr float kLow = 1.0f;
constexpr float kHigh = 30.0f;

void test_low_and_high_limits_are_arc_ends() {
  TEST_ASSERT_FLOAT_WITHIN(0.01f, cfg::kGaugeStartDeg, gauge_scale::angleDeg(kLow, kLow, kHigh));
  TEST_ASSERT_FLOAT_WITHIN(0.01f, cfg::kGaugeStartDeg + cfg::kGaugeSweepDeg,
                           gauge_scale::angleDeg(kHigh, kLow, kHigh));
}

void test_midpoint_is_twelve_o_clock() {
  TEST_ASSERT_FLOAT_WITHIN(0.01f, 0.0f, gauge_scale::angleDeg(15.5f, kLow, kHigh));
}

void test_mockup_reading_is_near_nine_o_clock() {
  // 5.9 C on the 1..30 C scale sits just past 7:30 o'clock, about -89 degrees.
  TEST_ASSERT_FLOAT_WITHIN(0.1f, -89.4f, gauge_scale::angleDeg(5.9f, kLow, kHigh));
}

void test_values_beyond_the_arc_are_clamped() {
  TEST_ASSERT_FLOAT_WITHIN(0.01f, cfg::kGaugeStartDeg, gauge_scale::angleDeg(-5.0f, kLow, kHigh));
  TEST_ASSERT_FLOAT_WITHIN(0.01f, cfg::kGaugeStartDeg + cfg::kGaugeSweepDeg,
                           gauge_scale::angleDeg(45.0f, kLow, kHigh));
}

void test_nan_and_empty_range_use_the_start_angle() {
  TEST_ASSERT_FLOAT_WITHIN(0.01f, cfg::kGaugeStartDeg, gauge_scale::angleDeg(NAN, kLow, kHigh));
  TEST_ASSERT_FLOAT_WITHIN(0.01f, cfg::kGaugeStartDeg, gauge_scale::angleDeg(5.0f, kHigh, kHigh));
}

}  // namespace

void setUp(void) {}
void tearDown(void) {}

int main(void) {
  UNITY_BEGIN();
  RUN_TEST(test_low_and_high_limits_are_arc_ends);
  RUN_TEST(test_midpoint_is_twelve_o_clock);
  RUN_TEST(test_mockup_reading_is_near_nine_o_clock);
  RUN_TEST(test_values_beyond_the_arc_are_clamped);
  RUN_TEST(test_nan_and_empty_range_use_the_start_angle);
  return UNITY_END();
}
