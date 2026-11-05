// N3-01 to N3-10 (test-plan section 3.1): energy integration, days, resets, theoretical
// energy, flush timing and power-cut restore. Plus clamping and display formatting.
#include <unity.h>

#include <cstring>

#include "energy.h"
#include "config.h"

void setUp(void) {}
void tearDown(void) {}

void test_n3_01_integration_12v_4a_for_one_hour_is_48wh(void) {
  energy::State s{};
  energy::init(s);
  for (int i = 0; i < 3600; i++) {
    energy::tick(s, true, 10, true, 48.0f, 1.0f);  // 12 V x 4 A
  }
  TEST_ASSERT_DOUBLE_WITHIN(0.001, 48.0, s.today.actualWh);
  TEST_ASSERT_DOUBLE_WITHIN(0.001, 48.0, s.continuous.actualWh);
}

void test_n3_02_day_boundary_moves_today_to_yesterday(void) {
  energy::State s{};
  energy::init(s);
  energy::tick(s, true, 10, false, 100.0f, 3600.0f);  // 100 Wh on day 10
  TEST_ASSERT_DOUBLE_WITHIN(0.001, 100.0, s.today.actualWh);

  energy::tick(s, true, 11, false, 0.0f, 1.0f);       // local midnight, day 11
  TEST_ASSERT_DOUBLE_WITHIN(0.001, 100.0, s.yesterday.actualWh);
  TEST_ASSERT_DOUBLE_WITHIN(0.001, 0.0, s.today.actualWh);
  TEST_ASSERT_DOUBLE_WITHIN(0.001, 100.0, s.continuous.actualWh);
}

void test_n3_03_dst_day_lengths_follow_the_calendar_day(void) {
  // The caller supplies the calendar day index, so a 23 h day and a 25 h day are just
  // different amounts of time under the same index.
  energy::State s{};
  energy::init(s);
  energy::tick(s, true, 10, false, 10.0f, 82800.0f);   // 23 h spring-forward day
  TEST_ASSERT_DOUBLE_WITHIN(0.001, 230.0, s.today.actualWh);

  energy::tick(s, true, 11, false, 10.0f, 90000.0f);   // 25 h fall-back day
  TEST_ASSERT_DOUBLE_WITHIN(0.001, 230.0, s.yesterday.actualWh);
  TEST_ASSERT_DOUBLE_WITHIN(0.001, 250.0, s.today.actualWh);
}

void test_n3_04_reset_today_leaves_other_periods(void) {
  energy::State s{};
  energy::init(s);
  energy::tick(s, true, 10, false, 100.0f, 3600.0f);
  energy::tick(s, true, 11, false, 50.0f, 3600.0f);
  energy::resetToday(s);
  TEST_ASSERT_DOUBLE_WITHIN(0.001, 0.0, s.today.actualWh);
  TEST_ASSERT_DOUBLE_WITHIN(0.001, 0.0, s.today.noControlWh);
  TEST_ASSERT_DOUBLE_WITHIN(0.001, 100.0, s.yesterday.actualWh);
  TEST_ASSERT_DOUBLE_WITHIN(0.001, 150.0, s.continuous.actualWh);
}

void test_n3_04_reset_yesterday_and_continuous_leave_today(void) {
  energy::State s{};
  energy::init(s);
  energy::tick(s, true, 10, false, 100.0f, 3600.0f);
  energy::tick(s, true, 11, false, 50.0f, 3600.0f);

  energy::resetYesterday(s);
  TEST_ASSERT_DOUBLE_WITHIN(0.001, 0.0, s.yesterday.actualWh);
  TEST_ASSERT_DOUBLE_WITHIN(0.001, 50.0, s.today.actualWh);

  energy::resetContinuous(s);
  TEST_ASSERT_DOUBLE_WITHIN(0.001, 0.0, s.continuous.actualWh);
  TEST_ASSERT_DOUBLE_WITHIN(0.001, 50.0, s.today.actualWh);
}

void test_n3_05_theoretical_is_mean_on_power_times_time(void) {
  // Cooler ON for 1 h at 48 W, then OFF (feed 0 W) for 3 h. Actual 48 Wh; no-control is
  // the mean ON power (48 W) over the full 4 h = 192 Wh.
  energy::State s{};
  energy::init(s);
  for (int i = 0; i < 3600; i++) {
    energy::tick(s, true, 10, true, 48.0f, 1.0f);
  }
  for (int i = 0; i < 3 * 3600; i++) {
    energy::tick(s, true, 10, false, 0.0f, 1.0f);
  }
  TEST_ASSERT_DOUBLE_WITHIN(0.001, 48.0, s.today.actualWh);
  TEST_ASSERT_DOUBLE_WITHIN(0.001, 192.0, s.today.noControlWh);
}

void test_n3_06_flush_every_ten_minutes(void) {
  TEST_ASSERT_FALSE(energy::flushDue(599, 0, cfg::kEnergyFlushS));
  TEST_ASSERT_TRUE(energy::flushDue(600, 0, cfg::kEnergyFlushS));
  TEST_ASSERT_FALSE(energy::flushDue(1199, 600, cfg::kEnergyFlushS));
  TEST_ASSERT_TRUE(energy::flushDue(1200, 600, cfg::kEnergyFlushS));
  TEST_ASSERT_FALSE(energy::flushDue(600, 600, cfg::kEnergyFlushS));
}

void test_n3_07_power_cut_restores_last_flushed_snapshot(void) {
  energy::State s{};
  energy::init(s);
  energy::tick(s, true, 10, true, 48.0f, 3600.0f);
  const energy::State flushed = s;                     // last NVS flush

  energy::tick(s, true, 10, true, 48.0f, 300.0f);      // 5 min later, then power cut
  energy::State restored = flushed;                    // boot restores the flushed copy

  TEST_ASSERT_DOUBLE_WITHIN(0.001, flushed.today.actualWh, restored.today.actualWh);
  TEST_ASSERT_DOUBLE_WITHIN(0.001, flushed.continuous.noControlWh, restored.continuous.noControlWh);
  TEST_ASSERT_EQUAL_UINT32(flushed.onSamples, restored.onSamples);
  // Loss on power cut is the energy since the flush, at most 10 min (A18).
  TEST_ASSERT_DOUBLE_WITHIN(0.001, 4.0, s.today.actualWh - restored.today.actualWh);
}

void test_n3_08_theoretical_uses_nominal_until_first_on_sample(void) {
  energy::State s{};
  energy::init(s);
  for (int i = 0; i < 3600; i++) {
    energy::tick(s, true, 10, false, 0.0f, 1.0f);      // cooler OFF, no ON sample yet
  }
  TEST_ASSERT_FLOAT_WITHIN(0.001f, cfg::kEnergyNominalOnW, energy::meanOnPowerW(s));
  TEST_ASSERT_DOUBLE_WITHIN(0.01, cfg::kEnergyNominalOnW, s.today.noControlWh);
  TEST_ASSERT_DOUBLE_WITHIN(0.001, 0.0, s.today.actualWh);

  energy::tick(s, true, 10, true, 40.0f, 1.0f);        // first measured ON sample
  TEST_ASSERT_FLOAT_WITHIN(0.001f, 40.0f, energy::meanOnPowerW(s));
}

void test_n3_09_reset_sets_write_now_and_caller_clears_it(void) {
  energy::State s{};
  energy::init(s);
  TEST_ASSERT_FALSE(s.writeNow);
  energy::resetToday(s);
  TEST_ASSERT_TRUE(s.writeNow);
  s.writeNow = false;                                  // caller has saved to NVS
  energy::resetContinuous(s);
  TEST_ASSERT_TRUE(s.writeNow);
}

void test_n3_10_clock_invalid_pauses_totals(void) {
  energy::State s{};
  energy::init(s);
  for (int i = 0; i < 3600; i++) {
    energy::tick(s, false, 0, true, 48.0f, 1.0f);      // clock not set
  }
  TEST_ASSERT_FALSE(s.dayKnown);
  TEST_ASSERT_DOUBLE_WITHIN(0.001, 0.0, s.continuous.actualWh);
  TEST_ASSERT_EQUAL_UINT32(0, s.onSamples);

  energy::tick(s, true, 10, false, 48.0f, 3600.0f);    // clock valid again
  TEST_ASSERT_TRUE(s.dayKnown);
  TEST_ASSERT_DOUBLE_WITHIN(0.001, 48.0, s.today.actualWh);
}

void test_n3_10_gap_across_invalid_clock_clears_yesterday(void) {
  // Day 11 was never recorded (clock invalid), so day 12 must not show day 10 as yesterday.
  energy::State s{};
  energy::init(s);
  energy::tick(s, true, 10, false, 100.0f, 3600.0f);
  energy::tick(s, false, 11, false, 100.0f, 3600.0f);
  energy::tick(s, true, 12, false, 0.0f, 1.0f);
  TEST_ASSERT_DOUBLE_WITHIN(0.001, 0.0, s.yesterday.actualWh);
}

void test_negative_power_is_clamped_to_zero(void) {
  energy::State s{};
  energy::init(s);
  energy::tick(s, true, 10, true, -5.0f, 3600.0f);
  TEST_ASSERT_DOUBLE_WITHIN(0.001, 0.0, s.today.actualWh);
  TEST_ASSERT_EQUAL_UINT32(1, s.onSamples);
  TEST_ASSERT_FLOAT_WITHIN(0.001f, 0.0f, energy::meanOnPowerW(s));
}

void test_format_wh_below_one_kwh(void) {
  char buf[16];
  TEST_ASSERT_EQUAL_UINT32(4, energy::formatEnergy(0.0, buf, sizeof buf));
  TEST_ASSERT_EQUAL_STRING("0 Wh", buf);
  energy::formatEnergy(999.4, buf, sizeof buf);
  TEST_ASSERT_EQUAL_STRING("999 Wh", buf);
}

void test_format_kwh_at_and_above_one_kwh(void) {
  char buf[16];
  energy::formatEnergy(999.6, buf, sizeof buf);        // would round to 1000 Wh
  TEST_ASSERT_EQUAL_STRING("1.00 kWh", buf);
  energy::formatEnergy(1234.5, buf, sizeof buf);
  TEST_ASSERT_EQUAL_STRING("1.23 kWh", buf);
}

void test_format_rejects_small_buffer(void) {
  char buf[4];
  TEST_ASSERT_EQUAL_UINT32(0, energy::formatEnergy(1234.5, buf, sizeof buf));
}

void test_day_index_consecutive_dates_differ_by_one(void) {
  TEST_ASSERT_EQUAL_UINT32(0, energy::dayIndexFromDate(1970, 1, 1));
  TEST_ASSERT_EQUAL_UINT32(1, energy::dayIndexFromDate(1970, 1, 2));
  TEST_ASSERT_EQUAL_UINT32(energy::dayIndexFromDate(2024, 12, 31) + 1,
                           energy::dayIndexFromDate(2025, 1, 1));
  TEST_ASSERT_EQUAL_UINT32(energy::dayIndexFromDate(2024, 2, 28) + 2,
                           energy::dayIndexFromDate(2024, 3, 1));  // 2024 is a leap year
  TEST_ASSERT_EQUAL_UINT32(energy::dayIndexFromDate(2026, 11, 4) + 1,
                           energy::dayIndexFromDate(2026, 11, 5));
}

void test_persist_round_trip_restores_all_fields(void) {
  energy::State s{};
  energy::init(s);
  energy::tick(s, true, 100, true, 40.0f, 1.0f);
  energy::tick(s, true, 101, true, 30.0f, 3600.0f);  // rolls to a new day
  energy::tick(s, true, 101, false, 0.0f, 10.0f);
  char text[160];
  const size_t n = energy::encode(s, text, sizeof text);
  TEST_ASSERT_TRUE(n > 0);

  energy::State r{};
  energy::init(r);
  r.writeNow = true;
  TEST_ASSERT_TRUE(energy::decode(text, r));
  TEST_ASSERT_EQUAL_UINT32(s.dayIndex, r.dayIndex);
  TEST_ASSERT_TRUE(r.dayKnown);
  TEST_ASSERT_DOUBLE_WITHIN(1e-6, s.today.actualWh, r.today.actualWh);
  TEST_ASSERT_DOUBLE_WITHIN(1e-6, s.yesterday.actualWh, r.yesterday.actualWh);
  TEST_ASSERT_DOUBLE_WITHIN(1e-6, s.continuous.actualWh, r.continuous.actualWh);
  TEST_ASSERT_DOUBLE_WITHIN(1e-6, s.continuous.noControlWh, r.continuous.noControlWh);
  TEST_ASSERT_DOUBLE_WITHIN(1e-6, s.onPowerSumW, r.onPowerSumW);
  TEST_ASSERT_EQUAL_UINT32(s.onSamples, r.onSamples);
  TEST_ASSERT_FALSE(r.writeNow);
}

void test_decode_rejects_bad_records_and_keeps_state(void) {
  energy::State s{};
  energy::init(s);
  s.today.actualWh = 7.0;
  const char* bad[] = {
      "",
      "2 100 1 0 0 0 0 0 0 0 0",       // wrong version
      "1 100 1 0 0 0 0 0 0 0",         // missing field
      "1 100 1 -5 0 0 0 0 0 0 0",      // negative energy
      "1 100 1 nan 0 0 0 0 0 0 0",     // not finite
      "1 100 2 0 0 0 0 0 0 0 0",       // dayKnown must be 0 or 1
      "1 100 1 0 0 0 0 0 0 0 0 junk",  // trailing text
      "1 abc 1 0 0 0 0 0 0 0 0",       // not a number
  };
  for (const char* text : bad) {
    TEST_ASSERT_FALSE(energy::decode(text, s));
    TEST_ASSERT_DOUBLE_WITHIN(0.001, 7.0, s.today.actualWh);
  }
}

void test_encode_rejects_small_buffer(void) {
  energy::State s{};
  energy::init(s);
  char buf[8];
  TEST_ASSERT_EQUAL_UINT32(0, energy::encode(s, buf, sizeof buf));
}

int main(void) {
  UNITY_BEGIN();
  RUN_TEST(test_n3_01_integration_12v_4a_for_one_hour_is_48wh);
  RUN_TEST(test_n3_02_day_boundary_moves_today_to_yesterday);
  RUN_TEST(test_n3_03_dst_day_lengths_follow_the_calendar_day);
  RUN_TEST(test_n3_04_reset_today_leaves_other_periods);
  RUN_TEST(test_n3_04_reset_yesterday_and_continuous_leave_today);
  RUN_TEST(test_n3_05_theoretical_is_mean_on_power_times_time);
  RUN_TEST(test_n3_06_flush_every_ten_minutes);
  RUN_TEST(test_n3_07_power_cut_restores_last_flushed_snapshot);
  RUN_TEST(test_n3_08_theoretical_uses_nominal_until_first_on_sample);
  RUN_TEST(test_n3_09_reset_sets_write_now_and_caller_clears_it);
  RUN_TEST(test_n3_10_clock_invalid_pauses_totals);
  RUN_TEST(test_n3_10_gap_across_invalid_clock_clears_yesterday);
  RUN_TEST(test_negative_power_is_clamped_to_zero);
  RUN_TEST(test_format_wh_below_one_kwh);
  RUN_TEST(test_format_kwh_at_and_above_one_kwh);
  RUN_TEST(test_format_rejects_small_buffer);
  RUN_TEST(test_day_index_consecutive_dates_differ_by_one);
  RUN_TEST(test_persist_round_trip_restores_all_fields);
  RUN_TEST(test_decode_rejects_bad_records_and_keeps_state);
  RUN_TEST(test_encode_rejects_small_buffer);
  return UNITY_END();
}
