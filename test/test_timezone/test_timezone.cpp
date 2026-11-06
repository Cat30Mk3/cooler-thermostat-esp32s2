// N3-11 to N3-22 (test-plan section 3.1): time zone conversion, DST transitions, local-to-UTC
// gap and repeat handling, energy day length, rule parser rejection, half-hour zone, round trip
// and table structure. Native only; hardware checks are B3-04 to B3-09.
#include <unity.h>

#include "config.h"
#include "timezone.h"

void setUp(void) {}
void tearDown(void) {}

namespace {

tzone::Civil civil(int y, int mo, int d, int h, int mi) { return tzone::Civil{y, mo, d, h, mi, 0}; }

int64_t utcAt(int y, int mo, int d, int h, int mi) {
  return tzone::civilToEpochNaive(civil(y, mo, d, h, mi));
}

bool sameFields(const tzone::Civil& a, const tzone::Civil& b) {
  return a.year == b.year && a.month == b.month && a.day == b.day && a.hour == b.hour &&
         a.minute == b.minute && a.second == b.second;
}

// Zone index constants from the table in timezone.cpp (design 10.1.1).
constexpr size_t kUtc = 0;
constexpr size_t kNewfoundland = 1;
constexpr size_t kEastern = 3;

}  // namespace

void test_n3_11_fixed_zones_have_no_dst_shift(void) {
  const tzone::Parsed cst = tzone::parse("CST6");
  const tzone::Parsed mdt = tzone::parse("MDT7");
  TEST_ASSERT_TRUE(cst.valid);
  TEST_ASSERT_TRUE(mdt.valid);

  const int64_t janUtc = utcAt(2026, 1, 15, 18, 0);
  const int64_t julUtc = utcAt(2026, 7, 15, 18, 0);
  bool dst = true;

  TEST_ASSERT_TRUE(sameFields(tzone::utcToLocal(janUtc, cst, &dst), civil(2026, 1, 15, 12, 0)));
  TEST_ASSERT_FALSE(dst);
  TEST_ASSERT_TRUE(sameFields(tzone::utcToLocal(julUtc, cst, &dst), civil(2026, 7, 15, 12, 0)));
  TEST_ASSERT_FALSE(dst);

  TEST_ASSERT_TRUE(sameFields(tzone::utcToLocal(janUtc, mdt, &dst), civil(2026, 1, 15, 11, 0)));
  TEST_ASSERT_FALSE(dst);
  TEST_ASSERT_TRUE(sameFields(tzone::utcToLocal(julUtc, mdt, &dst), civil(2026, 7, 15, 11, 0)));
  TEST_ASSERT_FALSE(dst);
}

void test_n3_12_utc_zone_local_equals_utc(void) {
  const tzone::Parsed z = tzone::load(kUtc);
  TEST_ASSERT_TRUE(z.valid);
  const int64_t t = utcAt(2026, 3, 8, 7, 0);
  TEST_ASSERT_TRUE(sameFields(tzone::utcToLocal(t, z), civil(2026, 3, 8, 7, 0)));
}

void test_n3_13_eastern_spring_forward_both_sides(void) {
  const tzone::Parsed z = tzone::load(kEastern);
  TEST_ASSERT_TRUE(z.valid);
  bool dst = true;

  // Transition is 02:00 EST = 07:00 UTC on 2026-03-08.
  TEST_ASSERT_TRUE(sameFields(tzone::utcToLocal(utcAt(2026, 3, 8, 6, 59), z, &dst),
                              civil(2026, 3, 8, 1, 59)));
  TEST_ASSERT_FALSE(dst);
  TEST_ASSERT_TRUE(sameFields(tzone::utcToLocal(utcAt(2026, 3, 8, 7, 0), z, &dst),
                              civil(2026, 3, 8, 3, 0)));
  TEST_ASSERT_TRUE(dst);
}

void test_n3_14_eastern_fall_back_repeated_hour_maps_to_two_utc_times(void) {
  const tzone::Parsed z = tzone::load(kEastern);
  TEST_ASSERT_TRUE(z.valid);
  bool dst = false;

  // Transition is 02:00 EDT = 06:00 UTC on 2026-11-01.
  TEST_ASSERT_TRUE(sameFields(tzone::utcToLocal(utcAt(2026, 11, 1, 5, 59), z, &dst),
                              civil(2026, 11, 1, 1, 59)));
  TEST_ASSERT_TRUE(dst);
  TEST_ASSERT_TRUE(sameFields(tzone::utcToLocal(utcAt(2026, 11, 1, 6, 0), z, &dst),
                              civil(2026, 11, 1, 1, 0)));
  TEST_ASSERT_FALSE(dst);

  // The repeated 01:30 is shown for both UTC instants.
  TEST_ASSERT_TRUE(sameFields(tzone::utcToLocal(utcAt(2026, 11, 1, 5, 30), z, &dst),
                              civil(2026, 11, 1, 1, 30)));
  TEST_ASSERT_TRUE(dst);
  TEST_ASSERT_TRUE(sameFields(tzone::utcToLocal(utcAt(2026, 11, 1, 6, 30), z, &dst),
                              civil(2026, 11, 1, 1, 30)));
  TEST_ASSERT_FALSE(dst);
}

void test_n3_15_local_to_utc_rejects_spring_gap(void) {
  const tzone::Parsed z = tzone::load(kEastern);
  int64_t utc = 12345;
  TEST_ASSERT_EQUAL_INT(static_cast<int>(tzone::LocalResult::kGap),
                        static_cast<int>(tzone::localToUtc(civil(2026, 3, 8, 2, 30), z, utc)));
  TEST_ASSERT_EQUAL_INT64(12345, utc);  // not written on a gap
}

void test_n3_16_local_to_utc_repeat_uses_first_occurrence(void) {
  const tzone::Parsed z = tzone::load(kEastern);
  int64_t utc = 0;
  TEST_ASSERT_EQUAL_INT(static_cast<int>(tzone::LocalResult::kRepeated),
                        static_cast<int>(tzone::localToUtc(civil(2026, 11, 1, 1, 30), z, utc)));
  TEST_ASSERT_EQUAL_INT64(utcAt(2026, 11, 1, 5, 30), utc);
}

void test_n3_17_energy_day_at_23_hour_spring_forward(void) {
  const tzone::Parsed z = tzone::load(kEastern);
  int64_t midnight = 0;
  int64_t nextMidnight = 0;
  TEST_ASSERT_EQUAL_INT(static_cast<int>(tzone::LocalResult::kOk),
                        static_cast<int>(tzone::localToUtc(civil(2026, 3, 8, 0, 0), z, midnight)));
  TEST_ASSERT_EQUAL_INT(static_cast<int>(tzone::LocalResult::kOk),
                        static_cast<int>(tzone::localToUtc(civil(2026, 3, 9, 0, 0), z, nextMidnight)));
  TEST_ASSERT_EQUAL_INT64(23 * 3600, nextMidnight - midnight);

  TEST_ASSERT_EQUAL_INT64(tzone::localDayIndex(midnight - 1, z) + 1, tzone::localDayIndex(midnight, z));
  TEST_ASSERT_EQUAL_INT64(tzone::localDayIndex(midnight, z), tzone::localDayIndex(nextMidnight - 1, z));
}

void test_n3_18_energy_day_at_25_hour_fall_back(void) {
  const tzone::Parsed z = tzone::load(kEastern);
  int64_t midnight = 0;
  int64_t nextMidnight = 0;
  TEST_ASSERT_EQUAL_INT(static_cast<int>(tzone::LocalResult::kOk),
                        static_cast<int>(tzone::localToUtc(civil(2026, 11, 1, 0, 0), z, midnight)));
  TEST_ASSERT_EQUAL_INT(static_cast<int>(tzone::LocalResult::kOk),
                        static_cast<int>(tzone::localToUtc(civil(2026, 11, 2, 0, 0), z, nextMidnight)));
  TEST_ASSERT_EQUAL_INT64(25 * 3600, nextMidnight - midnight);

  TEST_ASSERT_EQUAL_INT64(tzone::localDayIndex(midnight - 1, z) + 1, tzone::localDayIndex(midnight, z));
  TEST_ASSERT_EQUAL_INT64(tzone::localDayIndex(midnight, z), tzone::localDayIndex(nextMidnight - 1, z));
}

void test_n3_19_parser_rejects_malformed_and_unsupported(void) {
  TEST_ASSERT_FALSE(tzone::parse("EST").valid);                       // no offset
  TEST_ASSERT_FALSE(tzone::parse("EST5EDT,J60,J300").valid);          // Julian rules
  TEST_ASSERT_FALSE(tzone::parse("").valid);                          // empty
  TEST_ASSERT_FALSE(tzone::parse(nullptr).valid);                     // null
  TEST_ASSERT_FALSE(tzone::parse("EST25").valid);                     // offset over 24 h
  TEST_ASSERT_FALSE(tzone::parse("EST5EDT,M3.2.0").valid);            // missing end rule
  TEST_ASSERT_FALSE(tzone::parse("EST5EDT,M3.2.0,M11.1.0,x").valid);  // trailing text
  TEST_ASSERT_FALSE(tzone::parse("EST5EDT,M13.2.0,M11.1.0").valid);   // month out of range

  // Out-of-range index falls back to UTC with valid=false (warning flag).
  const tzone::Parsed fallback = tzone::load(tzone::zoneCount());
  TEST_ASSERT_FALSE(fallback.valid);
  TEST_ASSERT_EQUAL_INT(0, fallback.stdOffsetS);
  TEST_ASSERT_FALSE(fallback.hasDst);
}

void test_n3_20_newfoundland_half_hour(void) {
  const tzone::Parsed z = tzone::load(kNewfoundland);
  TEST_ASSERT_TRUE(z.valid);
  TEST_ASSERT_EQUAL_INT(-3 * 3600 - 1800, z.stdOffsetS);
  TEST_ASSERT_EQUAL_INT(-2 * 3600 - 1800, z.dstOffsetS);

  TEST_ASSERT_TRUE(sameFields(tzone::utcToLocal(utcAt(2026, 1, 15, 12, 0), z),
                              civil(2026, 1, 15, 8, 30)));
  TEST_ASSERT_TRUE(sameFields(tzone::utcToLocal(utcAt(2026, 7, 15, 12, 0), z),
                              civil(2026, 7, 15, 9, 30)));

  int64_t utc = 0;
  const tzone::Civil local = civil(2026, 7, 15, 9, 30);
  TEST_ASSERT_EQUAL_INT(static_cast<int>(tzone::LocalResult::kOk),
                        static_cast<int>(tzone::localToUtc(local, z, utc)));
  TEST_ASSERT_EQUAL_INT64(utcAt(2026, 7, 15, 12, 0), utc);
  TEST_ASSERT_TRUE(sameFields(tzone::utcToLocal(utc, z), local));
}

void test_n3_21_round_trip_all_zones_2026_to_2028(void) {
  const int64_t start = utcAt(2026, 1, 1, 0, 0);
  const int64_t end = utcAt(2029, 1, 1, 0, 0);
  int failures = 0;

  for (size_t i = 0; i < tzone::zoneCount(); i++) {
    const tzone::Parsed z = tzone::load(i);
    TEST_ASSERT_TRUE_MESSAGE(z.valid, "zone rule must parse");
    for (int64_t t = start; t < end; t += 3600) {
      const tzone::Civil local = tzone::utcToLocal(t, z);
      int64_t back = 0;
      const tzone::LocalResult r = tzone::localToUtc(local, z, back);
      if (r == tzone::LocalResult::kOk) {
        if (back != t) failures++;
      } else if (r == tzone::LocalResult::kRepeated) {
        // First occurrence: same wall time, not later than the original instant.
        if (back > t || !sameFields(tzone::utcToLocal(back, z), local)) failures++;
      } else {
        failures++;  // a time that came from utcToLocal can never be a gap
      }
    }
  }
  TEST_ASSERT_EQUAL_INT_MESSAGE(0, failures, "round trip mismatches");
}

void test_n3_22_table_structure(void) {
  TEST_ASSERT_EQUAL_INT(static_cast<int>(cfg::kTzIndexMax) + 1, static_cast<int>(tzone::zoneCount()));
  TEST_ASSERT_NOT_NULL(tzone::zoneAt(tzone::zoneCount() - 1));
  TEST_ASSERT_NULL(tzone::zoneAt(tzone::zoneCount()));
  TEST_ASSERT_TRUE(tzone::zoneAt(cfg::kTzIndexDefault) != nullptr);
  for (size_t i = 0; i < tzone::zoneCount(); i++) {
    TEST_ASSERT_NOT_NULL(tzone::zoneAt(i)->label);
    TEST_ASSERT_TRUE_MESSAGE(tzone::load(i).valid, "every table entry must parse");
  }
}

void test_daysFromCivil_known_dates(void) {
  TEST_ASSERT_EQUAL_INT64(0, tzone::daysFromCivil(1970, 1, 1));
  TEST_ASSERT_EQUAL_INT64(11017, tzone::daysFromCivil(2000, 3, 1));
  int y = 0, mo = 0, d = 0;
  tzone::civilFromDays(11017, y, mo, d);
  TEST_ASSERT_EQUAL_INT(2000, y);
  TEST_ASSERT_EQUAL_INT(3, mo);
  TEST_ASSERT_EQUAL_INT(1, d);
}

void test_abbreviation_follows_dst(void) {
  char out[8];
  TEST_ASSERT_TRUE(tzone::abbreviation(3, false, out, sizeof out));
  TEST_ASSERT_EQUAL_STRING("EST", out);
  TEST_ASSERT_TRUE(tzone::abbreviation(3, true, out, sizeof out));
  TEST_ASSERT_EQUAL_STRING("EDT", out);
  TEST_ASSERT_TRUE(tzone::abbreviation(1, true, out, sizeof out));
  TEST_ASSERT_EQUAL_STRING("NDT", out);
}

void test_abbreviation_fixed_zones_and_bounds(void) {
  char out[8];
  TEST_ASSERT_TRUE(tzone::abbreviation(0, false, out, sizeof out));
  TEST_ASSERT_EQUAL_STRING("UTC", out);
  TEST_ASSERT_TRUE(tzone::abbreviation(4, true, out, sizeof out));
  TEST_ASSERT_EQUAL_STRING("CDT", out);
  TEST_ASSERT_FALSE(tzone::abbreviation(tzone::zoneCount(), false, out, sizeof out));
  TEST_ASSERT_FALSE(tzone::abbreviation(3, true, out, 3));
}

int main(void) {
  UNITY_BEGIN();
  RUN_TEST(test_abbreviation_follows_dst);
  RUN_TEST(test_abbreviation_fixed_zones_and_bounds);
  RUN_TEST(test_n3_11_fixed_zones_have_no_dst_shift);
  RUN_TEST(test_n3_12_utc_zone_local_equals_utc);
  RUN_TEST(test_n3_13_eastern_spring_forward_both_sides);
  RUN_TEST(test_n3_14_eastern_fall_back_repeated_hour_maps_to_two_utc_times);
  RUN_TEST(test_n3_15_local_to_utc_rejects_spring_gap);
  RUN_TEST(test_n3_16_local_to_utc_repeat_uses_first_occurrence);
  RUN_TEST(test_n3_17_energy_day_at_23_hour_spring_forward);
  RUN_TEST(test_n3_18_energy_day_at_25_hour_fall_back);
  RUN_TEST(test_n3_19_parser_rejects_malformed_and_unsupported);
  RUN_TEST(test_n3_20_newfoundland_half_hour);
  RUN_TEST(test_n3_21_round_trip_all_zones_2026_to_2028);
  RUN_TEST(test_n3_22_table_structure);
  RUN_TEST(test_daysFromCivil_known_dates);
  return UNITY_END();
}
