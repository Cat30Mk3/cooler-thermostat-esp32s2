// D-75: watchdog latch set, hold, clear and write-count rules.
#include <unity.h>

#include "config.h"
#include "wdt_latch.h"

void setUp(void) {}
void tearDown(void) {}

void test_d75_power_on_without_flag_is_not_latched(void) {
  wdt_latch::Latch l;
  TEST_ASSERT_EQUAL_INT(static_cast<int>(wdt_latch::Write::kNone), static_cast<int>(l.begin(false, false)));
  TEST_ASSERT_FALSE(l.latched());
}

void test_d75_brownout_does_not_latch(void) {
  wdt_latch::Latch l;
  TEST_ASSERT_EQUAL_INT(static_cast<int>(wdt_latch::Write::kNone), static_cast<int>(l.begin(false, false)));
  TEST_ASSERT_FALSE(l.latched());
}

void test_d75_task_watchdog_sets_latch_and_one_write(void) {
  wdt_latch::Latch l;
  TEST_ASSERT_EQUAL_INT(static_cast<int>(wdt_latch::Write::kSet), static_cast<int>(l.begin(false, true)));
  TEST_ASSERT_TRUE(l.latched());
}

void test_d75_latch_holds_until_one_minute_uptime(void) {
  wdt_latch::Latch l;
  l.begin(false, true);
  TEST_ASSERT_EQUAL_INT(static_cast<int>(wdt_latch::Write::kNone), static_cast<int>(l.tick(0)));
  TEST_ASSERT_EQUAL_INT(static_cast<int>(wdt_latch::Write::kNone), static_cast<int>(l.tick(cfg::kWdtLatchClearMs - 1u)));
  TEST_ASSERT_TRUE(l.latched());
}

void test_d75_clear_at_one_minute_is_one_write(void) {
  wdt_latch::Latch l;
  l.begin(false, true);
  TEST_ASSERT_EQUAL_INT(static_cast<int>(wdt_latch::Write::kClear), static_cast<int>(l.tick(cfg::kWdtLatchClearMs)));
  TEST_ASSERT_FALSE(l.latched());
  TEST_ASSERT_EQUAL_INT(static_cast<int>(wdt_latch::Write::kNone), static_cast<int>(l.tick(cfg::kWdtLatchClearMs + 5000u)));
}

// A boot loop: each boot resets after about 10 to 13 s, so the latch never clears and
// only the first reset writes.
void test_d75_boot_loop_writes_once_and_never_clears(void) {
  int writes = 0;
  bool stored = false;
  for (int boot = 0; boot < 20; ++boot) {
    wdt_latch::Latch l;
    const wdt_latch::Write w = l.begin(stored, true);
    if (w == wdt_latch::Write::kSet) {
      ++writes;
      stored = true;
    }
    TEST_ASSERT_TRUE(l.latched());
    // Boot lasts 12 s, then the watchdog resets it again.
    TEST_ASSERT_EQUAL_INT(static_cast<int>(wdt_latch::Write::kNone), static_cast<int>(l.tick(12000u)));
  }
  TEST_ASSERT_EQUAL_INT(1, writes);
  TEST_ASSERT_TRUE(stored);
}

// Isolated event: one set write at the reset, one clear write after 1 min uptime.
void test_d75_isolated_event_is_two_writes(void) {
  int writes = 0;
  bool stored = false;

  wdt_latch::Latch first;
  if (first.begin(stored, true) == wdt_latch::Write::kSet) {
    ++writes;
    stored = true;
  }

  wdt_latch::Latch second;
  second.begin(stored, false);
  if (second.tick(cfg::kWdtLatchClearMs) == wdt_latch::Write::kClear) {
    ++writes;
    stored = false;
  }

  TEST_ASSERT_EQUAL_INT(2, writes);
  TEST_ASSERT_FALSE(stored);
  TEST_ASSERT_FALSE(second.latched());
}

// The flag survives a power cycle: a stored latch stays set until 1 min uptime.
void test_d75_stored_flag_survives_power_cycle(void) {
  wdt_latch::Latch l;
  TEST_ASSERT_EQUAL_INT(static_cast<int>(wdt_latch::Write::kNone), static_cast<int>(l.begin(true, false)));
  TEST_ASSERT_TRUE(l.latched());
  TEST_ASSERT_EQUAL_INT(static_cast<int>(wdt_latch::Write::kClear), static_cast<int>(l.tick(cfg::kWdtLatchClearMs)));
}

// B1-20 margin: the first feed has no gap; later gaps keep the largest value.
void test_gap_first_feed_reports_zero(void) {
  wdt_latch::GapMonitor g;
  g.feed(1000u);
  TEST_ASSERT_EQUAL_UINT32(0u, g.worstMs());
}

void test_gap_keeps_worst_interval(void) {
  wdt_latch::GapMonitor g;
  g.feed(1000u);
  g.feed(1010u);
  g.feed(1510u);  // 500 ms
  g.feed(1520u);  // 10 ms, does not lower the worst
  TEST_ASSERT_EQUAL_UINT32(500u, g.worstMs());
}

void test_gap_is_correct_across_millis_wrap(void) {
  wdt_latch::GapMonitor g;
  g.feed(0xFFFFFF00u);
  g.feed(0x00000100u);  // 512 ms across the wrap
  TEST_ASSERT_EQUAL_UINT32(512u, g.worstMs());
}

int main(void) {
  UNITY_BEGIN();
  RUN_TEST(test_gap_first_feed_reports_zero);
  RUN_TEST(test_gap_keeps_worst_interval);
  RUN_TEST(test_gap_is_correct_across_millis_wrap);
  RUN_TEST(test_d75_power_on_without_flag_is_not_latched);
  RUN_TEST(test_d75_brownout_does_not_latch);
  RUN_TEST(test_d75_task_watchdog_sets_latch_and_one_write);
  RUN_TEST(test_d75_latch_holds_until_one_minute_uptime);
  RUN_TEST(test_d75_clear_at_one_minute_is_one_write);
  RUN_TEST(test_d75_boot_loop_writes_once_and_never_clears);
  RUN_TEST(test_d75_isolated_event_is_two_writes);
  RUN_TEST(test_d75_stored_flag_survives_power_cycle);
  return UNITY_END();
}
