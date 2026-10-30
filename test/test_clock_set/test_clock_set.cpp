// B2-19 (risk 22): Clock page date/time text is parsed strictly; bad input is rejected.
#include <string.h>
#include <unity.h>

#include "clock_set.h"

namespace {

using clockset::LocalTime;

bool parses(const char* text) {
  LocalTime t{};
  return clockset::parseLocal(text, t);
}

void test_b2_19_valid_minute_and_second_forms(void) {
  LocalTime t{};
  TEST_ASSERT_TRUE(clockset::parseLocal("2026-10-02T14:05", t));
  TEST_ASSERT_EQUAL(2026, t.year);
  TEST_ASSERT_EQUAL(10, t.month);
  TEST_ASSERT_EQUAL(2, t.day);
  TEST_ASSERT_EQUAL(14, t.hour);
  TEST_ASSERT_EQUAL(5, t.minute);
  TEST_ASSERT_EQUAL(0, t.second);

  TEST_ASSERT_TRUE(clockset::parseLocal("2026-10-02T23:59:58", t));
  TEST_ASSERT_EQUAL(58, t.second);
}

void test_b2_19_year_bounds_are_2024_to_2099(void) {
  TEST_ASSERT_TRUE(parses("2024-01-01T00:00"));
  TEST_ASSERT_TRUE(parses("2099-12-31T23:59"));
  TEST_ASSERT_FALSE(parses("2023-12-31T23:59"));
  TEST_ASSERT_FALSE(parses("2100-01-01T00:00"));
  TEST_ASSERT_FALSE(parses("1970-01-01T00:00"));
}

void test_b2_19_leap_days(void) {
  TEST_ASSERT_TRUE(clockset::isLeapYear(2024));
  TEST_ASSERT_TRUE(clockset::isLeapYear(2000));  // divisible by 400
  TEST_ASSERT_FALSE(clockset::isLeapYear(2026));
  TEST_ASSERT_TRUE(parses("2028-02-29T12:00"));
  TEST_ASSERT_FALSE(parses("2026-02-29T12:00"));
}

void test_b2_19_month_and_day_limits(void) {
  TEST_ASSERT_EQUAL(31, clockset::daysInMonth(2026, 1));
  TEST_ASSERT_EQUAL(30, clockset::daysInMonth(2026, 4));
  TEST_ASSERT_EQUAL(0, clockset::daysInMonth(2026, 13));
  TEST_ASSERT_FALSE(parses("2026-04-31T00:00"));
  TEST_ASSERT_TRUE(parses("2026-04-30T00:00"));
  TEST_ASSERT_FALSE(parses("2026-00-10T00:00"));
  TEST_ASSERT_FALSE(parses("2026-13-10T00:00"));
  TEST_ASSERT_FALSE(parses("2026-06-00T00:00"));
}

void test_b2_19_time_limits(void) {
  TEST_ASSERT_TRUE(parses("2026-06-01T00:00:00"));
  TEST_ASSERT_FALSE(parses("2026-06-01T24:00"));
  TEST_ASSERT_FALSE(parses("2026-06-01T12:60"));
  TEST_ASSERT_FALSE(parses("2026-06-01T12:00:60"));
}

void test_b2_19_bad_text_rejected_and_out_unchanged(void) {
  LocalTime t{};
  t.year = 1111;
  TEST_ASSERT_FALSE(clockset::parseLocal(nullptr, t));
  TEST_ASSERT_FALSE(clockset::parseLocal("", t));
  TEST_ASSERT_FALSE(clockset::parseLocal("2026-10-02 14:05", t));  // space, not T
  TEST_ASSERT_FALSE(clockset::parseLocal("2026/10/02T14:05", t));
  TEST_ASSERT_FALSE(clockset::parseLocal("2026-10-02T14-05", t));
  TEST_ASSERT_FALSE(clockset::parseLocal("2026-10-02T14:05:", t));
  TEST_ASSERT_FALSE(clockset::parseLocal("2026-10-02T14:05 ", t));
  TEST_ASSERT_FALSE(clockset::parseLocal("20x6-10-02T14:05", t));
  TEST_ASSERT_FALSE(clockset::parseLocal("2026-10-02T14:0x", t));
  TEST_ASSERT_FALSE(clockset::parseLocal("2026-10-02T14:05:0", t));
  TEST_ASSERT_EQUAL(1111, t.year);
}

void test_b2_19_format_round_trips(void) {
  LocalTime t{};
  TEST_ASSERT_TRUE(clockset::parseLocal("2027-03-09T07:08:09", t));
  char buf[24];
  TEST_ASSERT_TRUE(clockset::formatLocal(t, buf, sizeof buf));
  TEST_ASSERT_EQUAL_STRING("2027-03-09T07:08:09", buf);

  char small[8];
  TEST_ASSERT_FALSE(clockset::formatLocal(t, small, sizeof small));
}

}  // namespace

int main(void) {
  UNITY_BEGIN();
  RUN_TEST(test_b2_19_valid_minute_and_second_forms);
  RUN_TEST(test_b2_19_year_bounds_are_2024_to_2099);
  RUN_TEST(test_b2_19_leap_days);
  RUN_TEST(test_b2_19_month_and_day_limits);
  RUN_TEST(test_b2_19_time_limits);
  RUN_TEST(test_b2_19_bad_text_rejected_and_out_unchanged);
  RUN_TEST(test_b2_19_format_round_trips);
  return UNITY_END();
}
