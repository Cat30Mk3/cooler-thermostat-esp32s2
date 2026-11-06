#include "ap_session.h"

#include <string.h>

#include "config.h"

namespace ap_session {

namespace {

// Wrap-safe elapsed time, so a millis() rollover does not close the AP early.
uint32_t elapsedMs(uint32_t nowMs, uint32_t sinceMs) {
  return nowMs - sinceMs;
}

}  // namespace

void Session::pressButton(uint32_t nowMs) {
  if (state_ != State::kClosed) return;
  state_ = State::kWaitingClient;
  sinceMs_ = nowMs;
  loggedIn_ = false;
  stations_ = 0;
}

void Session::touch(uint32_t nowMs) {
  if (state_ == State::kClosed) return;
  state_ = State::kConnected;
  sinceMs_ = nowMs;
}

void Session::setStationCount(uint8_t stations, uint32_t nowMs) {
  if (state_ != State::kClosed) {
    if (stations > stations_) touch(nowMs);
    if (stations == 0 && stations_ > 0) close();
  }
  stations_ = stations;
}

void Session::close() {
  state_ = State::kClosed;
  loggedIn_ = false;
  stations_ = 0;
}

bool Session::tick(uint32_t nowMs) {
  if (state_ == State::kWaitingClient && elapsedMs(nowMs, sinceMs_) >= cfg::kApWaitClientMs) {
    close();
    return true;
  }
  if (state_ == State::kConnected && elapsedMs(nowMs, sinceMs_) >= inactivityMs_) {
    close();
    return true;
  }
  return false;
}

bool Session::login(const char* enteredPin, const char* expectedPin) {
  if (state_ == State::kClosed) return false;
  loggedIn_ = pinMatches(enteredPin, expectedPin);
  return loggedIn_;
}

bool pinMatches(const char* entered, const char* expected) {
  if (entered == nullptr || expected == nullptr) return false;
  const size_t n = strlen(expected);
  if (n == 0u || strlen(entered) != n) return false;
  uint8_t diff = 0;
  for (size_t i = 0; i < n; ++i) {
    diff |= static_cast<uint8_t>(entered[i] ^ expected[i]);
  }
  return diff == 0u;
}

}  // namespace ap_session
