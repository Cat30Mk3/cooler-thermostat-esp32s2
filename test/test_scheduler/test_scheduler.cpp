// N1-25: periodic task timing, including the millis() wrap at 2^32.
#include <stdint.h>
#include <unity.h>

#include "scheduler.h"

namespace {

// Steps a 1 ms clock for 60 s from startMs and counts the runs.
uint32_t countRuns(uint32_t periodMs, uint32_t startMs) {
  scheduler::PeriodicTask task(periodMs, startMs);
  uint32_t runs = 0;
  for (uint32_t elapsed = 1; elapsed <= 60000u; ++elapsed) {
    if (task.due(startMs + elapsed)) ++runs;
  }
  return runs;
}

}  // namespace

void setUp(void) {}
void tearDown(void) {}

void test_n1_25_runs_once_per_period_across_wrap(void) {
  const uint32_t start = 0xFFFFFFF0u;  // wraps after 16 ms
  TEST_ASSERT_EQUAL_UINT32(60u, countRuns(1000u, start));
  TEST_ASSERT_EQUAL_UINT32(120u, countRuns(500u, start));
  TEST_ASSERT_EQUAL_UINT32(30u, countRuns(2000u, start));
}

void test_n1_25_first_run_due_one_period_after_start(void) {
  scheduler::PeriodicTask task(1000u, 0u);
  TEST_ASSERT_FALSE(task.due(999u));
  TEST_ASSERT_TRUE(task.due(1000u));
}

void test_n1_25_late_caller_gets_one_run_not_a_burst(void) {
  scheduler::PeriodicTask task(1000u, 0u);
  TEST_ASSERT_TRUE(task.due(3500u));
  TEST_ASSERT_FALSE(task.due(3501u));
  TEST_ASSERT_FALSE(task.due(4499u));
  TEST_ASSERT_TRUE(task.due(4500u));
}

int main(void) {
  UNITY_BEGIN();
  RUN_TEST(test_n1_25_runs_once_per_period_across_wrap);
  RUN_TEST(test_n1_25_first_run_due_one_period_after_start);
  RUN_TEST(test_n1_25_late_caller_gets_one_run_not_a_burst);
  return UNITY_END();
}
