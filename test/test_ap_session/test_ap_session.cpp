// AP session rules (design section 11.1): open on button, 3 min for a first client,
// inactivity timeout from the last touch (persisted setting, default 60 min), PIN login that keeps the AP open on a wrong entry.
#include <stdint.h>
#include <unity.h>

#include "ap_session.h"
#include "config.h"

using ap_session::Session;
using ap_session::State;

void setUp(void) {}
void tearDown(void) {}

void test_ap_starts_closed(void) {
  Session s;
  TEST_ASSERT_FALSE(s.isOpen());
  TEST_ASSERT_EQUAL_INT(static_cast<int>(State::kClosed), static_cast<int>(s.state()));
}

void test_button_opens_ap_waiting_for_client(void) {
  Session s;
  s.pressButton(1000);
  TEST_ASSERT_TRUE(s.isOpen());
  TEST_ASSERT_EQUAL_INT(static_cast<int>(State::kWaitingClient), static_cast<int>(s.state()));
}

void test_no_client_closes_after_wait_time(void) {
  Session s;
  s.pressButton(0);
  TEST_ASSERT_FALSE(s.tick(cfg::kApWaitClientMs - 1u));
  TEST_ASSERT_TRUE(s.isOpen());
  TEST_ASSERT_TRUE(s.tick(cfg::kApWaitClientMs));
  TEST_ASSERT_FALSE(s.isOpen());
}

void test_button_while_open_does_not_restart_wait(void) {
  Session s;
  s.pressButton(0);
  s.pressButton(20000);
  TEST_ASSERT_TRUE(s.tick(cfg::kApWaitClientMs));
  TEST_ASSERT_FALSE(s.isOpen());
}

void test_client_extends_to_inactivity_limit(void) {
  Session s;
  s.pressButton(0);
  s.touch(10000);
  TEST_ASSERT_EQUAL_INT(static_cast<int>(State::kConnected), static_cast<int>(s.state()));
  // Well past the 3 min wait, but still inside the inactivity window from the touch.
  TEST_ASSERT_FALSE(s.tick(cfg::kApWaitClientMs + 10000u));
  TEST_ASSERT_TRUE(s.isOpen());
  TEST_ASSERT_TRUE(s.tick(10000u + s.inactivityMs()));
  TEST_ASSERT_FALSE(s.isOpen());
}

void test_default_inactivity_is_sixty_minutes(void) {
  Session s;
  TEST_ASSERT_EQUAL_UINT32(60u * 60000u, s.inactivityMs());
}

void test_configured_inactivity_is_used(void) {
  Session s;
  s.setInactivityMs(5u * 60000u);
  s.pressButton(0);
  s.touch(1000);
  TEST_ASSERT_FALSE(s.tick(1000u + 5u * 60000u - 1u));
  TEST_ASSERT_TRUE(s.tick(1000u + 5u * 60000u));
  TEST_ASSERT_FALSE(s.isOpen());
}

void test_request_resets_inactivity_timer(void) {
  Session s;
  s.pressButton(0);
  s.touch(5000);
  s.touch(5000 + s.inactivityMs() - 1000u);
  TEST_ASSERT_FALSE(s.tick(5000 + s.inactivityMs() + 1000u));
  TEST_ASSERT_TRUE(s.isOpen());
}

void test_touch_while_closed_does_nothing(void) {
  Session s;
  s.touch(100);
  TEST_ASSERT_FALSE(s.isOpen());
}

void test_last_client_leaving_closes_ap(void) {
  Session s;
  s.pressButton(0);
  s.setStationCount(1, 1000);
  TEST_ASSERT_EQUAL(State::kConnected, s.state());
  s.setStationCount(0, 2000);
  TEST_ASSERT_FALSE(s.isOpen());
  TEST_ASSERT_FALSE(s.loggedIn());
}

void test_one_of_two_clients_leaving_keeps_ap(void) {
  Session s;
  s.pressButton(0);
  s.setStationCount(2, 1000);
  s.setStationCount(1, 2000);
  TEST_ASSERT_TRUE(s.isOpen());
}

void test_client_arriving_resets_timer(void) {
  Session s;
  s.pressButton(0);
  s.setStationCount(1, 5000);
  s.setStationCount(2, 5000 + s.inactivityMs() - 1000u);
  TEST_ASSERT_FALSE(s.tick(5000 + s.inactivityMs() + 1000u));
  TEST_ASSERT_TRUE(s.isOpen());
}

void test_no_client_ever_still_uses_wait_time(void) {
  Session s;
  s.pressButton(0);
  s.setStationCount(0, 1000);
  TEST_ASSERT_EQUAL(State::kWaitingClient, s.state());
  TEST_ASSERT_TRUE(s.tick(cfg::kApWaitClientMs));
}

void test_close_clears_login(void) {
  Session s;
  s.pressButton(0);
  TEST_ASSERT_TRUE(s.login("6451", "6451"));
  s.close();
  TEST_ASSERT_FALSE(s.loggedIn());
  TEST_ASSERT_FALSE(s.isOpen());
}

void test_correct_pin_logs_in(void) {
  Session s;
  s.pressButton(0);
  TEST_ASSERT_TRUE(s.login("6451", "6451"));
  TEST_ASSERT_TRUE(s.loggedIn());
}

void test_wrong_pin_keeps_ap_open_and_logged_out(void) {
  Session s;
  s.pressButton(0);
  TEST_ASSERT_FALSE(s.login("0000", "6451"));
  TEST_ASSERT_FALSE(s.loggedIn());
  TEST_ASSERT_TRUE(s.isOpen());
}

void test_login_refused_while_closed(void) {
  Session s;
  TEST_ASSERT_FALSE(s.login("6451", "6451"));
  TEST_ASSERT_FALSE(s.loggedIn());
}

void test_new_button_press_starts_logged_out(void) {
  Session s;
  s.pressButton(0);
  s.login("6451", "6451");
  s.close();
  s.pressButton(50000);
  TEST_ASSERT_FALSE(s.loggedIn());
  TEST_ASSERT_TRUE(s.isOpen());
}

void test_timer_survives_millis_rollover(void) {
  Session s;
  const uint32_t start = 0xFFFFFFF0u;
  s.pressButton(start);
  // 21 ms after start, across the wrap: still open.
  TEST_ASSERT_FALSE(s.tick(start + 21u));
  TEST_ASSERT_TRUE(s.isOpen());
  TEST_ASSERT_TRUE(s.tick(start + cfg::kApWaitClientMs));
  TEST_ASSERT_FALSE(s.isOpen());
}

void test_pin_match_requires_exact_text(void) {
  TEST_ASSERT_TRUE(ap_session::pinMatches("6451", "6451"));
  TEST_ASSERT_FALSE(ap_session::pinMatches("6452", "6451"));
  TEST_ASSERT_FALSE(ap_session::pinMatches("645", "6451"));
  TEST_ASSERT_FALSE(ap_session::pinMatches("64510", "6451"));
  TEST_ASSERT_FALSE(ap_session::pinMatches("", "6451"));
}

void test_pin_match_rejects_empty_or_null(void) {
  TEST_ASSERT_FALSE(ap_session::pinMatches("", ""));
  TEST_ASSERT_FALSE(ap_session::pinMatches(nullptr, "6451"));
  TEST_ASSERT_FALSE(ap_session::pinMatches("6451", nullptr));
}

int main(void) {
  UNITY_BEGIN();
  RUN_TEST(test_ap_starts_closed);
  RUN_TEST(test_button_opens_ap_waiting_for_client);
  RUN_TEST(test_no_client_closes_after_wait_time);
  RUN_TEST(test_button_while_open_does_not_restart_wait);
  RUN_TEST(test_client_extends_to_inactivity_limit);
  RUN_TEST(test_default_inactivity_is_sixty_minutes);
  RUN_TEST(test_configured_inactivity_is_used);
  RUN_TEST(test_request_resets_inactivity_timer);
  RUN_TEST(test_touch_while_closed_does_nothing);
  RUN_TEST(test_last_client_leaving_closes_ap);
  RUN_TEST(test_one_of_two_clients_leaving_keeps_ap);
  RUN_TEST(test_client_arriving_resets_timer);
  RUN_TEST(test_no_client_ever_still_uses_wait_time);
  RUN_TEST(test_close_clears_login);
  RUN_TEST(test_correct_pin_logs_in);
  RUN_TEST(test_wrong_pin_keeps_ap_open_and_logged_out);
  RUN_TEST(test_login_refused_while_closed);
  RUN_TEST(test_new_button_press_starts_logged_out);
  RUN_TEST(test_timer_survives_millis_rollover);
  RUN_TEST(test_pin_match_requires_exact_text);
  RUN_TEST(test_pin_match_rejects_empty_or_null);
  return UNITY_END();
}
