// N1-01 to N1-12, N1-16, N1-17, N1-18 (clock alarm): control logic.
#include <unity.h>

#include "control.h"
#include "faults.h"

namespace {

control::Settings autoSettings() { return control::Settings{3.0f, 5.0f, 1.0f, 6.0f, 11.5f, 12.5f, false, false}; }

control::Settings manualSettings(bool on) { return control::Settings{3.0f, 5.0f, 1.0f, 6.0f, 11.5f, 12.5f, true, on}; }

control::Inputs makeInputs(uint32_t nowS, float tempC, const control::Settings& s) {
  control::Inputs in{};
  in.tempC = tempC;
  in.tempRawC = tempC;
  in.rawValid = true;
  in.sensorFault = false;
  in.volts = 12.5f;
  in.voltsValid = true;
  in.clockValid = true;
  in.nowS = nowS;
  in.bootDone = true;
  in.settings = s;
  return in;
}

bool alarmSet(const control::Output& o, uint8_t code) { return faults::alarmActive(o.alarms, code); }

}  // namespace

void setUp(void) {}
void tearDown(void) {}

void test_n1_01_turns_on_at_maxset_not_below(void) {
  control::Controller c;
  TEST_ASSERT_FALSE(c.step(makeInputs(0, 4.99f, autoSettings())).coolerOn);
  TEST_ASSERT_TRUE(c.step(makeInputs(1, 5.0f, autoSettings())).coolerOn);
}

void test_n1_02_turns_off_at_minset_not_above(void) {
  control::Controller c;
  TEST_ASSERT_TRUE(c.step(makeInputs(0, 5.0f, autoSettings())).coolerOn);
  TEST_ASSERT_TRUE(c.step(makeInputs(1, 3.01f, autoSettings())).coolerOn);
  TEST_ASSERT_FALSE(c.step(makeInputs(2, 3.0f, autoSettings())).coolerOn);
}

void test_n1_03_between_limits_holds_previous_state(void) {
  control::Controller off;
  TEST_ASSERT_FALSE(off.step(makeInputs(0, 4.0f, autoSettings())).coolerOn);
  TEST_ASSERT_FALSE(off.step(makeInputs(1, 4.0f, autoSettings())).coolerOn);

  control::Controller on;
  TEST_ASSERT_TRUE(on.step(makeInputs(0, 5.0f, autoSettings())).coolerOn);
  TEST_ASSERT_TRUE(on.step(makeInputs(1, 4.0f, autoSettings())).coolerOn);
  TEST_ASSERT_TRUE(on.step(makeInputs(2, 4.0f, autoSettings())).coolerOn);
}

void test_n1_04_boot_at_4c_starts_off(void) {
  control::Controller c;
  TEST_ASSERT_FALSE(c.step(makeInputs(0, 4.0f, autoSettings())).coolerOn);
}

void test_n1_04_boot_at_5c_turns_on(void) {
  control::Controller c;
  TEST_ASSERT_TRUE(c.step(makeInputs(0, 5.0f, autoSettings())).coolerOn);
}

// Drives the LVC latch with 11.4 V for 10 s from t=0. Returns the next free second.
uint32_t tripLvc(control::Controller& c, const control::Settings& s) {
  for (uint32_t t = 0; t <= 10; ++t) {
    control::Inputs in = makeInputs(t, 4.0f, s);
    in.volts = 11.4f;
    c.step(in);
  }
  return 11u;
}

// Section 4.2 rows: bit 0 sensor, bit 1 volts, bit 2 LVC, bit 3 low temperature.
// Each of the 16 combinations is tested. The first true row sets the output and
// its alarm. With no row true, MANUAL ON applies.
void test_n1_05_precedence_table(void) {
  const faults::AlarmCode firstCode[4] = {faults::kAlarmSensor, faults::kAlarmVoltage, faults::kAlarmLvc,
                                          faults::kAlarmTempLow};
  const control::Settings s = manualSettings(true);

  for (uint32_t mask = 0; mask < 16u; ++mask) {
    control::Controller c;
    uint32_t t = 0;
    if ((mask & 4u) != 0u) t = tripLvc(c, s);

    control::Inputs in = makeInputs(t, (mask & 8u) != 0u ? 0.5f : 4.0f, s);
    in.sensorFault = (mask & 1u) != 0u;
    in.voltsValid = (mask & 2u) == 0u;
    in.volts = in.voltsValid ? 12.5f : 5.0f;
    const control::Output out = c.step(in);

    if (mask == 0u) {
      TEST_ASSERT_TRUE(out.coolerOn);
      TEST_ASSERT_EQUAL_HEX32(0u, out.alarms);
      continue;
    }
    int first = 0;
    while (((mask >> first) & 1u) == 0u) ++first;
    TEST_ASSERT_FALSE(out.coolerOn);
    TEST_ASSERT_TRUE(alarmSet(out, firstCode[first]));
  }
}

void test_n1_06_sensor_fault_in_manual_on_is_off(void) {
  control::Controller c;
  control::Inputs in = makeInputs(0, 4.0f, manualSettings(true));
  in.sensorFault = true;
  const control::Output out = c.step(in);
  TEST_ASSERT_FALSE(out.coolerOn);
  TEST_ASSERT_TRUE(alarmSet(out, faults::kAlarmSensor));
}

void test_n1_07_lvc_active_in_manual_on_is_off(void) {
  control::Controller c;
  for (uint32_t t = 0; t <= 10; ++t) {
    control::Inputs in = makeInputs(t, 4.0f, manualSettings(true));
    in.volts = 11.4f;
    c.step(in);
  }
  TEST_ASSERT_TRUE(c.lvcTripped());
  control::Inputs in = makeInputs(11, 4.0f, manualSettings(true));
  in.volts = 11.4f;
  const control::Output out = c.step(in);
  TEST_ASSERT_FALSE(out.coolerOn);
  TEST_ASSERT_TRUE(alarmSet(out, faults::kAlarmLvc));
}

void test_n1_08_low_temperature_in_manual_on_is_off(void) {
  control::Controller c;
  const control::Output out = c.step(makeInputs(0, 0.9f, manualSettings(true)));
  TEST_ASSERT_FALSE(out.coolerOn);
  TEST_ASSERT_TRUE(alarmSet(out, faults::kAlarmTempLow));
}

void test_n1_09_manual_with_clear_rows_follows_manual_on(void) {
  control::Controller on;
  const control::Output a = on.step(makeInputs(0, 4.0f, manualSettings(true)));
  TEST_ASSERT_TRUE(a.coolerOn);
  TEST_ASSERT_EQUAL_HEX32(0u, a.alarms);

  control::Controller off;
  const control::Output b = off.step(makeInputs(0, 4.0f, manualSettings(false)));
  TEST_ASSERT_FALSE(b.coolerOn);
  TEST_ASSERT_EQUAL_HEX32(0u, b.alarms);
}

void test_n1_10_lvc_trips_at_ten_seconds_not_nine(void) {
  control::Controller c;
  for (uint32_t t = 0; t <= 9; ++t) {
    control::Inputs in = makeInputs(t, 4.0f, autoSettings());
    in.volts = 11.4f;
    c.step(in);
  }
  TEST_ASSERT_FALSE(c.lvcTripped());

  control::Inputs in = makeInputs(10, 4.0f, autoSettings());
  in.volts = 11.4f;
  c.step(in);
  TEST_ASSERT_TRUE(c.lvcTripped());
}

void test_n1_11_lvc_restores_after_ten_seconds_at_restore_voltage(void) {
  control::Controller c;
  for (uint32_t t = 0; t <= 10; ++t) {
    control::Inputs in = makeInputs(t, 4.0f, autoSettings());
    in.volts = 11.4f;
    c.step(in);
  }
  TEST_ASSERT_TRUE(c.lvcTripped());

  for (uint32_t t = 11; t <= 19; ++t) {
    control::Inputs in = makeInputs(t, 4.0f, autoSettings());
    in.volts = 12.5f;
    c.step(in);
  }
  TEST_ASSERT_TRUE(c.lvcTripped());

  control::Inputs in = makeInputs(20, 4.0f, autoSettings());
  in.volts = 12.5f;
  c.step(in);
  TEST_ASSERT_FALSE(c.lvcTripped());
}

void test_n1_11_lockout_holds_between_cut_and_restore(void) {
  control::Controller c;
  for (uint32_t t = 0; t <= 10; ++t) {
    control::Inputs in = makeInputs(t, 4.0f, autoSettings());
    in.volts = 11.4f;
    c.step(in);
  }
  for (uint32_t t = 11; t <= 60; ++t) {
    control::Inputs in = makeInputs(t, 4.0f, autoSettings());
    in.volts = 12.0f;
    c.step(in);
  }
  TEST_ASSERT_TRUE(c.lvcTripped());
}

void test_n1_12_lvc_exactly_at_cut_does_not_trip(void) {
  control::Controller c;
  for (uint32_t t = 0; t <= 60; ++t) {
    control::Inputs in = makeInputs(t, 4.0f, autoSettings());
    in.volts = 11.5f;
    c.step(in);
  }
  TEST_ASSERT_FALSE(c.lvcTripped());
}

void test_n1_16_high_temperature_alarm_at_thirty_minutes(void) {
  control::Controller c;
  control::Output out{};
  for (uint32_t t = 0; t <= 1799; ++t) out = c.step(makeInputs(t, 6.1f, autoSettings()));
  TEST_ASSERT_FALSE(alarmSet(out, faults::kAlarmTempHigh));

  out = c.step(makeInputs(1800, 6.1f, autoSettings()));
  TEST_ASSERT_TRUE(alarmSet(out, faults::kAlarmTempHigh));

  out = c.step(makeInputs(1801, 6.0f, autoSettings()));
  TEST_ASSERT_FALSE(alarmSet(out, faults::kAlarmTempHigh));

  for (uint32_t t = 1802; t <= 3600; ++t) out = c.step(makeInputs(t, 6.1f, autoSettings()));
  TEST_ASSERT_FALSE(alarmSet(out, faults::kAlarmTempHigh));

  out = c.step(makeInputs(3601, 6.1f, autoSettings()));
  TEST_ASSERT_TRUE(alarmSet(out, faults::kAlarmTempHigh));
}

void test_n1_17_fail_to_cool_alarm_at_sixty_minutes(void) {
  control::Controller c;
  control::Output out = c.step(makeInputs(0, 5.5f, autoSettings()));
  TEST_ASSERT_TRUE(out.coolerOn);
  for (uint32_t t = 1; t <= 3599; ++t) out = c.step(makeInputs(t, 5.5f, autoSettings()));
  TEST_ASSERT_FALSE(alarmSet(out, faults::kAlarmFailToCool));

  out = c.step(makeInputs(3600, 5.5f, autoSettings()));
  TEST_ASSERT_TRUE(alarmSet(out, faults::kAlarmFailToCool));

  out = c.step(makeInputs(3601, 2.9f, autoSettings()));
  TEST_ASSERT_FALSE(out.coolerOn);
  TEST_ASSERT_FALSE(alarmSet(out, faults::kAlarmFailToCool));
}

void test_n1_17_fall_of_half_degree_at_59_min_restarts_timer(void) {
  control::Controller c;
  c.step(makeInputs(0, 6.0f, autoSettings()));
  for (uint32_t t = 1; t <= 3539; ++t) c.step(makeInputs(t, 6.0f, autoSettings()));

  control::Output out = c.step(makeInputs(3540, 5.5f, autoSettings()));
  TEST_ASSERT_TRUE(out.coolerOn);
  TEST_ASSERT_FALSE(alarmSet(out, faults::kAlarmFailToCool));

  for (uint32_t t = 3541; t <= 7139; ++t) out = c.step(makeInputs(t, 5.5f, autoSettings()));
  TEST_ASSERT_FALSE(alarmSet(out, faults::kAlarmFailToCool));

  out = c.step(makeInputs(7140, 5.5f, autoSettings()));
  TEST_ASSERT_TRUE(alarmSet(out, faults::kAlarmFailToCool));
}

void test_n1_17_slow_pull_down_inside_band_does_not_alarm(void) {
  control::Controller c;
  c.step(makeInputs(0, 5.5f, autoSettings()));
  control::Output out = c.step(makeInputs(1, 5.0f, autoSettings()));
  TEST_ASSERT_TRUE(out.coolerOn);
  for (uint32_t t = 2; t <= 7200; ++t) out = c.step(makeInputs(t, 5.0f, autoSettings()));
  TEST_ASSERT_TRUE(out.coolerOn);
  TEST_ASSERT_FALSE(alarmSet(out, faults::kAlarmFailToCool));
}

void test_n1_17_alarm_clears_when_temp_enters_band(void) {
  control::Controller c;
  c.step(makeInputs(0, 6.0f, autoSettings()));
  control::Output out = c.step(makeInputs(3600, 6.0f, autoSettings()));
  TEST_ASSERT_TRUE(alarmSet(out, faults::kAlarmFailToCool));

  out = c.step(makeInputs(3601, 5.0f, autoSettings()));
  TEST_ASSERT_TRUE(out.coolerOn);
  TEST_ASSERT_FALSE(alarmSet(out, faults::kAlarmFailToCool));
}

void test_n1_18_clock_invalid_sets_alarm_until_valid(void) {
  control::Controller c;
  control::Inputs in = makeInputs(0, 4.0f, autoSettings());
  in.clockValid = false;
  TEST_ASSERT_TRUE(alarmSet(c.step(in), faults::kAlarmClock));

  in = makeInputs(1, 4.0f, autoSettings());
  TEST_ASSERT_FALSE(alarmSet(c.step(in), faults::kAlarmClock));
}

// D-75: the watchdog latch forces the cooler OFF in every mode and shows code 8.
void test_d75_latch_forces_off_in_manual_on(void) {
  control::Controller c;
  control::Inputs in = makeInputs(0, 25.0f, manualSettings(true));
  TEST_ASSERT_TRUE(c.step(in).coolerOn);

  in = makeInputs(1, 25.0f, manualSettings(true));
  in.wdtLatched = true;
  control::Output out = c.step(in);
  TEST_ASSERT_FALSE(out.coolerOn);
  TEST_ASSERT_TRUE(alarmSet(out, faults::kAlarmWatchdogLatch));
}

void test_d75_latch_forces_off_in_auto(void) {
  control::Controller c;
  control::Inputs in = makeInputs(0, 10.0f, autoSettings());
  in.wdtLatched = true;
  control::Output out = c.step(in);
  TEST_ASSERT_FALSE(out.coolerOn);
  TEST_ASSERT_TRUE(alarmSet(out, faults::kAlarmWatchdogLatch));
}

// The latch does not hide other alarms: a sensor fault still shows with code 8.
void test_d75_latch_keeps_other_alarms_visible(void) {
  control::Controller c;
  control::Inputs in = makeInputs(0, 4.0f, autoSettings());
  in.sensorFault = true;
  in.wdtLatched = true;
  control::Output out = c.step(in);
  TEST_ASSERT_FALSE(out.coolerOn);
  TEST_ASSERT_TRUE(alarmSet(out, faults::kAlarmSensor));
  TEST_ASSERT_TRUE(alarmSet(out, faults::kAlarmWatchdogLatch));
}

// Clearing the latch (after 1 min uptime) returns control to the mode's own rules.
void test_d75_clearing_latch_restores_manual_on(void) {
  control::Controller c;
  control::Inputs in = makeInputs(0, 25.0f, manualSettings(true));
  in.wdtLatched = true;
  TEST_ASSERT_FALSE(c.step(in).coolerOn);

  in = makeInputs(1, 25.0f, manualSettings(true));
  control::Output out = c.step(in);
  TEST_ASSERT_TRUE(out.coolerOn);
  TEST_ASSERT_FALSE(alarmSet(out, faults::kAlarmWatchdogLatch));
}

// B2-16 (risk 18): either reading below lowHard forces OFF; both above does not.
void test_b2_16_raw_below_low_limit_forces_off(void) {
  control::Controller c;
  control::Inputs in = makeInputs(0, 2.0f, manualSettings(true));
  in.tempRawC = 0.5f;
  control::Output out = c.step(in);
  TEST_ASSERT_FALSE(out.coolerOn);
  TEST_ASSERT_TRUE(alarmSet(out, faults::kAlarmTempLow));
}

void test_b2_16_corrected_below_low_limit_forces_off(void) {
  control::Controller c;
  control::Inputs in = makeInputs(0, 0.5f, manualSettings(true));
  in.tempRawC = 2.0f;
  control::Output out = c.step(in);
  TEST_ASSERT_FALSE(out.coolerOn);
  TEST_ASSERT_TRUE(alarmSet(out, faults::kAlarmTempLow));
}

void test_b2_16_both_above_low_limit_does_not_force_off(void) {
  control::Controller c;
  control::Inputs in = makeInputs(0, 2.0f, manualSettings(true));
  in.tempRawC = 2.0f;
  control::Output out = c.step(in);
  TEST_ASSERT_TRUE(out.coolerOn);
  TEST_ASSERT_FALSE(alarmSet(out, faults::kAlarmTempLow));
}

// With no good raw reading the raw value is ignored, so a raw glitch cannot trip temp-low.
void test_b2_16_invalid_raw_reading_is_ignored(void) {
  control::Controller c;
  control::Inputs in = makeInputs(0, 2.0f, manualSettings(true));
  in.tempRawC = 0.5f;
  in.rawValid = false;
  control::Output out = c.step(in);
  TEST_ASSERT_TRUE(out.coolerOn);
  TEST_ASSERT_FALSE(alarmSet(out, faults::kAlarmTempLow));
}

int main(void) {
  UNITY_BEGIN();
  RUN_TEST(test_n1_01_turns_on_at_maxset_not_below);
  RUN_TEST(test_n1_02_turns_off_at_minset_not_above);
  RUN_TEST(test_n1_03_between_limits_holds_previous_state);
  RUN_TEST(test_n1_04_boot_at_4c_starts_off);
  RUN_TEST(test_n1_04_boot_at_5c_turns_on);
  RUN_TEST(test_n1_05_precedence_table);
  RUN_TEST(test_n1_06_sensor_fault_in_manual_on_is_off);
  RUN_TEST(test_n1_07_lvc_active_in_manual_on_is_off);
  RUN_TEST(test_n1_08_low_temperature_in_manual_on_is_off);
  RUN_TEST(test_n1_09_manual_with_clear_rows_follows_manual_on);
  RUN_TEST(test_n1_10_lvc_trips_at_ten_seconds_not_nine);
  RUN_TEST(test_n1_11_lvc_restores_after_ten_seconds_at_restore_voltage);
  RUN_TEST(test_n1_11_lockout_holds_between_cut_and_restore);
  RUN_TEST(test_n1_12_lvc_exactly_at_cut_does_not_trip);
  RUN_TEST(test_n1_16_high_temperature_alarm_at_thirty_minutes);
  RUN_TEST(test_n1_17_fail_to_cool_alarm_at_sixty_minutes);
  RUN_TEST(test_n1_17_fall_of_half_degree_at_59_min_restarts_timer);
  RUN_TEST(test_n1_17_slow_pull_down_inside_band_does_not_alarm);
  RUN_TEST(test_n1_17_alarm_clears_when_temp_enters_band);
  RUN_TEST(test_n1_18_clock_invalid_sets_alarm_until_valid);
  RUN_TEST(test_d75_latch_forces_off_in_manual_on);
  RUN_TEST(test_d75_latch_forces_off_in_auto);
  RUN_TEST(test_d75_latch_keeps_other_alarms_visible);
  RUN_TEST(test_d75_clearing_latch_restores_manual_on);
  RUN_TEST(test_b2_16_raw_below_low_limit_forces_off);
  RUN_TEST(test_b2_16_corrected_below_low_limit_forces_off);
  RUN_TEST(test_b2_16_both_above_low_limit_does_not_force_off);
  RUN_TEST(test_b2_16_invalid_raw_reading_is_ignored);
  return UNITY_END();
}
