// N1-19, N1-20: alarm LED pattern, and agreement between the LED code list and the alarm list.
#include <stddef.h>
#include <stdint.h>
#include <unity.h>

#include "alarm_led.h"
#include "faults.h"

namespace {

constexpr uint32_t kBlinkSlotMs = 500;  // 250 ms on, 250 ms off
constexpr uint32_t kPauseMs = 2000;

// Expected LED state, written from the spec: codes in ascending order. Code k is k
// blink slots (on for the first 250 ms of each slot), then a 2000 ms pause.
bool expectedLed(const uint8_t* codes, size_t n, uint32_t tMs) {
  uint32_t cycle = 0;
  for (size_t i = 0; i < n; ++i) cycle += codes[i] * kBlinkSlotMs + kPauseMs;
  uint32_t t = tMs % cycle;
  for (size_t i = 0; i < n; ++i) {
    const uint32_t blinks = codes[i] * kBlinkSlotMs;
    const uint32_t seg = blinks + kPauseMs;
    if (t < seg) {
      if (t >= blinks) return false;
      return (t % kBlinkSlotMs) < 250u;
    }
    t -= seg;
  }
  return false;
}

// Decodes the LED pattern over one cycle into the blink count of each code shown.
// Blink starts 500 ms apart belong to the same code. A longer gap starts the next code.
size_t decodeCodes(faults::AlarmMask mask, uint32_t cycleMs, uint8_t* out, size_t cap) {
  size_t n = 0;
  uint32_t blinks = 0;
  uint32_t prevEdge = 0;
  bool any = false;
  bool prev = false;
  for (uint32_t t = 0; t < cycleMs; t += 10) {
    const bool on = alarm_led::ledOn(mask, t);
    if (on && !prev) {
      if (any && (t - prevEdge) > kBlinkSlotMs) {
        if (n < cap) out[n] = static_cast<uint8_t>(blinks);
        ++n;
        blinks = 0;
      }
      ++blinks;
      prevEdge = t;
      any = true;
    }
    prev = on;
  }
  if (any) {
    if (n < cap) out[n] = static_cast<uint8_t>(blinks);
    ++n;
  }
  return n;
}

}  // namespace

void setUp(void) {}
void tearDown(void) {}

void test_n1_19_single_code_three_blinks_then_pause(void) {
  const faults::AlarmMask mask = faults::alarmBit(3);
  // Blinks start at 0, 500, 1000. Pause 1500-3500. The cycle then repeats.
  TEST_ASSERT_TRUE(alarm_led::ledOn(mask, 0));
  TEST_ASSERT_FALSE(alarm_led::ledOn(mask, 250));
  TEST_ASSERT_TRUE(alarm_led::ledOn(mask, 500));
  TEST_ASSERT_TRUE(alarm_led::ledOn(mask, 1000));
  TEST_ASSERT_FALSE(alarm_led::ledOn(mask, 1250));
  TEST_ASSERT_FALSE(alarm_led::ledOn(mask, 1500));
  TEST_ASSERT_FALSE(alarm_led::ledOn(mask, 3499));
  TEST_ASSERT_TRUE(alarm_led::ledOn(mask, 3500));
}

void test_n1_19_two_alarms_show_in_ascending_order(void) {
  const faults::AlarmMask mask = faults::alarmBit(2) | faults::alarmBit(5);
  // Code 2: blink slots at 0 and 500, pause 1000-3000.
  // Code 5: blink slots at 3000, 3500, 4000, 4500, 5000, pause 5500-7500. Cycle 7500.
  TEST_ASSERT_TRUE(alarm_led::ledOn(mask, 0));
  TEST_ASSERT_FALSE(alarm_led::ledOn(mask, 250));
  TEST_ASSERT_TRUE(alarm_led::ledOn(mask, 500));
  TEST_ASSERT_FALSE(alarm_led::ledOn(mask, 750));
  TEST_ASSERT_FALSE(alarm_led::ledOn(mask, 1000));
  TEST_ASSERT_FALSE(alarm_led::ledOn(mask, 2999));
  TEST_ASSERT_TRUE(alarm_led::ledOn(mask, 3000));
  TEST_ASSERT_FALSE(alarm_led::ledOn(mask, 3250));
  TEST_ASSERT_TRUE(alarm_led::ledOn(mask, 5000));
  TEST_ASSERT_FALSE(alarm_led::ledOn(mask, 5500));
  TEST_ASSERT_FALSE(alarm_led::ledOn(mask, 7499));
  TEST_ASSERT_TRUE(alarm_led::ledOn(mask, 7500));
}

void test_n1_19_sampled_timeline_matches_spec_every_50_ms(void) {
  const uint8_t codes[2] = {2, 5};
  const faults::AlarmMask mask = faults::alarmBit(2) | faults::alarmBit(5);
  for (uint32_t t = 0; t <= 5000u; t += 50u) {
    TEST_ASSERT_EQUAL_INT(expectedLed(codes, 2, t), alarm_led::ledOn(mask, t));
  }
}

void test_n1_19_empty_mask_keeps_led_off(void) {
  for (uint32_t t = 0; t <= 10000u; t += 50u) {
    TEST_ASSERT_FALSE(alarm_led::ledOn(0u, t));
  }
}

void test_n1_19_latch_code_8_shows_first_in_cycle(void) {
  // Code 8 (latch) and code 1 (sensor). Code 8: 8 blinks at 0-4000, pause 4000-6000.
  // Code 1 starts at 6000: one blink at 6000, pause to the cycle end at 8500.
  const faults::AlarmMask mask = faults::alarmBit(8) | faults::alarmBit(1);
  TEST_ASSERT_TRUE(alarm_led::ledOn(mask, 0));
  TEST_ASSERT_FALSE(alarm_led::ledOn(mask, 250));
  TEST_ASSERT_TRUE(alarm_led::ledOn(mask, 3500));
  TEST_ASSERT_FALSE(alarm_led::ledOn(mask, 4000));
  TEST_ASSERT_FALSE(alarm_led::ledOn(mask, 5999));
  TEST_ASSERT_TRUE(alarm_led::ledOn(mask, 6000));
  TEST_ASSERT_FALSE(alarm_led::ledOn(mask, 6250));
  TEST_ASSERT_FALSE(alarm_led::ledOn(mask, 8499));
  TEST_ASSERT_TRUE(alarm_led::ledOn(mask, 8500));
}

void test_n1_20_led_codes_match_alarm_list(void) {
  const faults::AlarmMask masks[5] = {
      faults::alarmBit(1),
      faults::alarmBit(2) | faults::alarmBit(5),
      faults::alarmBit(1) | faults::alarmBit(3) | faults::alarmBit(6) | faults::alarmBit(7),
      faults::alarmBit(1) | faults::alarmBit(2) | faults::alarmBit(3) | faults::alarmBit(4) |
          faults::alarmBit(5) | faults::alarmBit(6) | faults::alarmBit(7),
      faults::alarmBit(8) | faults::alarmBit(2) | faults::alarmBit(6),
  };
  // Priority order (design section 7): code 8 first, then 1 to 7.
  const uint8_t priority[8] = {8, 1, 2, 3, 4, 5, 6, 7};

  for (faults::AlarmMask mask : masks) {
    // Alarm list: the active codes in priority order.
    uint8_t list[8] = {0};
    size_t nList = 0;
    for (uint8_t code : priority) {
      if (faults::alarmActive(mask, code)) list[nList++] = code;
    }

    uint32_t cycle = 0;
    for (size_t i = 0; i < nList; ++i) cycle += list[i] * kBlinkSlotMs + kPauseMs;

    uint8_t shown[8] = {0};
    const size_t nShown = decodeCodes(mask, cycle, shown, 8);

    TEST_ASSERT_EQUAL_UINT(nList, nShown);
    for (size_t i = 0; i < nList; ++i) {
      TEST_ASSERT_EQUAL_UINT8(list[i], shown[i]);
    }
  }
}

void test_shared_alarm_table_matches_spec_order_and_names(void) {
  // Table is shared by the LED, serial STATUS and web list. Spec order: 8 first, then 1 to 7.
  const uint8_t spec[8] = {8, 1, 2, 3, 4, 5, 6, 7};
  TEST_ASSERT_EQUAL_UINT8(8, faults::kAlarmCount);
  for (uint8_t i = 0; i < faults::kAlarmCount; ++i) {
    TEST_ASSERT_EQUAL_UINT8(spec[i], faults::kAlarmPriority[i]);
    TEST_ASSERT_TRUE(faults::alarmName(spec[i])[0] != '\0');
    TEST_ASSERT_TRUE(faults::alarmTitle(spec[i])[0] != '\0');
  }
  TEST_ASSERT_EQUAL_STRING("WDT-LATCH", faults::alarmName(8));
  TEST_ASSERT_EQUAL_STRING("", faults::alarmName(0));
}

int main(void) {
  UNITY_BEGIN();
  RUN_TEST(test_n1_19_single_code_three_blinks_then_pause);
  RUN_TEST(test_n1_19_two_alarms_show_in_ascending_order);
  RUN_TEST(test_n1_19_sampled_timeline_matches_spec_every_50_ms);
  RUN_TEST(test_n1_19_empty_mask_keeps_led_off);
  RUN_TEST(test_n1_19_latch_code_8_shows_first_in_cycle);
  RUN_TEST(test_n1_20_led_codes_match_alarm_list);
  RUN_TEST(test_shared_alarm_table_matches_spec_order_and_names);
  return UNITY_END();
}
