// N1-13, N1-14, N1-15, N1-18, N1-24: input validity and sensor fault counting.
#include <math.h>
#include <unity.h>

#include "faults.h"

void setUp(void) {}
void tearDown(void) {}

void test_n1_13_sensor_fault_at_ten_bad_reads(void) {
  faults::SensorFaultCounter c;
  for (int i = 0; i < 9; ++i) c.report(false);
  TEST_ASSERT_FALSE(c.faulted());
  TEST_ASSERT_EQUAL_UINT8(9, c.badCount());

  c.report(false);
  TEST_ASSERT_TRUE(c.faulted());
  TEST_ASSERT_EQUAL_UINT8(10, c.badCount());

  c.report(true);
  TEST_ASSERT_FALSE(c.faulted());
  TEST_ASSERT_EQUAL_UINT8(0, c.badCount());
}

void test_n1_13_one_good_read_clears_partial_count(void) {
  faults::SensorFaultCounter c;
  for (int i = 0; i < 9; ++i) c.report(false);
  c.report(true);
  for (int i = 0; i < 9; ++i) c.report(false);
  TEST_ASSERT_FALSE(c.faulted());
}

void test_n1_14_crc_error_counts_as_bad(void) {
  faults::SensorFaultCounter c;
  c.report(false);
  TEST_ASSERT_EQUAL_UINT8(1, c.badCount());
}

void test_n1_14_bad_temperature_classes_are_invalid(void) {
  TEST_ASSERT_FALSE(faults::isTempReadValid(-127.0f));
  TEST_ASSERT_FALSE(faults::isTempReadValid(85.0f));
  TEST_ASSERT_FALSE(faults::isTempReadValid(-56.0f));
  TEST_ASSERT_FALSE(faults::isTempReadValid(126.0f));
  TEST_ASSERT_FALSE(faults::isTempReadValid(NAN));
}

void test_n1_14_bad_temperature_classes_count_as_bad(void) {
  const float classes[] = {-127.0f, 85.0f, -56.0f, 126.0f};
  for (float v : classes) {
    faults::SensorFaultCounter c;
    c.report(faults::isTempReadValid(v));
    TEST_ASSERT_EQUAL_UINT8(1, c.badCount());
  }
}

void test_n1_14_plausible_temperature_is_valid(void) {
  TEST_ASSERT_TRUE(faults::isTempReadValid(4.0f));
  TEST_ASSERT_TRUE(faults::isTempReadValid(-20.0f));
}

void test_n1_15_volts_boundaries_are_inclusive(void) {
  TEST_ASSERT_FALSE(faults::isVoltsValid(5.9f));
  TEST_ASSERT_TRUE(faults::isVoltsValid(6.0f));
  TEST_ASSERT_TRUE(faults::isVoltsValid(16.0f));
  TEST_ASSERT_FALSE(faults::isVoltsValid(16.1f));
}

void test_n1_18_clock_year_must_be_2024_or_later(void) {
  TEST_ASSERT_FALSE(faults::isClockValid(2023));
  TEST_ASSERT_TRUE(faults::isClockValid(2024));
}

void test_n1_24_current_limit_is_inclusive_both_signs(void) {
  TEST_ASSERT_TRUE(faults::isCurrentValid(5.0f));
  TEST_ASSERT_TRUE(faults::isCurrentValid(-5.0f));
  TEST_ASSERT_FALSE(faults::isCurrentValid(5.1f));
  TEST_ASSERT_FALSE(faults::isCurrentValid(-5.1f));
}

int main(void) {
  UNITY_BEGIN();
  RUN_TEST(test_n1_13_sensor_fault_at_ten_bad_reads);
  RUN_TEST(test_n1_13_one_good_read_clears_partial_count);
  RUN_TEST(test_n1_14_crc_error_counts_as_bad);
  RUN_TEST(test_n1_14_bad_temperature_classes_are_invalid);
  RUN_TEST(test_n1_14_bad_temperature_classes_count_as_bad);
  RUN_TEST(test_n1_14_plausible_temperature_is_valid);
  RUN_TEST(test_n1_15_volts_boundaries_are_inclusive);
  RUN_TEST(test_n1_18_clock_year_must_be_2024_or_later);
  RUN_TEST(test_n1_24_current_limit_is_inclusive_both_signs);
  return UNITY_END();
}
