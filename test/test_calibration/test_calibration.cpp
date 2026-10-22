// N1-22, N1-23: calibration fit and ACS712 current conversion.
#include <unity.h>

#include "calibration.h"

void setUp(void) {}
void tearDown(void) {}

void test_n1_22_two_point_fit_recovers_line(void) {
  calibration::Linear c{};
  TEST_ASSERT_TRUE(calibration::twoPoint(4.0f, 4.2f, 20.0f, 19.6f, c));
  TEST_ASSERT_FLOAT_WITHIN(0.001f, 0.9625f, c.gain);
  TEST_ASSERT_FLOAT_WITHIN(0.001f, 0.35f, c.offset);
  TEST_ASSERT_FLOAT_WITHIN(0.001f, 4.2f, calibration::apply(c, 4.0f));
  TEST_ASSERT_FLOAT_WITHIN(0.001f, 19.6f, calibration::apply(c, 20.0f));
}

void test_n1_22_two_equal_nominal_points_are_rejected(void) {
  calibration::Linear c{};
  TEST_ASSERT_FALSE(calibration::twoPoint(5.0f, 1.0f, 5.0f, 2.0f, c));
}

void test_n1_22_defaults_leave_value_unchanged(void) {
  const calibration::Linear d = calibration::defaults();
  TEST_ASSERT_FLOAT_WITHIN(0.001f, 7.3f, calibration::apply(d, 7.3f));
  TEST_ASSERT_FLOAT_WITHIN(0.001f, -2.0f, calibration::apply(d, -2.0f));
}

void test_n1_23_zero_current_at_measured_zero(void) {
  TEST_ASSERT_FLOAT_WITHIN(0.001f, 0.0f, calibration::currentFromSensorMv(2525.0f, 2525.0f));
}

void test_n1_23_current_is_linear_with_sign_on_both_sides(void) {
  // Sensitivity 185 mV/A (nominal, config.h).
  TEST_ASSERT_FLOAT_WITHIN(0.001f, 3.85f, calibration::currentFromSensorMv(3237.25f, 2525.0f));
  TEST_ASSERT_FLOAT_WITHIN(0.001f, 1.0f, calibration::currentFromSensorMv(2710.0f, 2525.0f));
  TEST_ASSERT_FLOAT_WITHIN(0.001f, -2.0f, calibration::currentFromSensorMv(2155.0f, 2525.0f));
}

int main(void) {
  UNITY_BEGIN();
  RUN_TEST(test_n1_22_two_point_fit_recovers_line);
  RUN_TEST(test_n1_22_two_equal_nominal_points_are_rejected);
  RUN_TEST(test_n1_22_defaults_leave_value_unchanged);
  RUN_TEST(test_n1_23_zero_current_at_measured_zero);
  RUN_TEST(test_n1_23_current_is_linear_with_sign_on_both_sides);
  return UNITY_END();
}
