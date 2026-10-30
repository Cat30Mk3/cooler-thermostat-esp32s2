#pragma once
// Web access point session rules (design section 11.1). Pure logic: no Arduino or ESP calls.

#include <stdint.h>

namespace ap_session {

enum class State : uint8_t {
  kClosed,         // AP off
  kWaitingClient,  // AP on, no client yet; closes after kApWaitClientMs
  kConnected,      // a client has been seen; closes after kApInactivityMs of silence
};

class Session {
 public:
  // Button press opens the AP when closed. Ignored while it is open.
  void pressButton(uint32_t nowMs);

  // A client joined or sent a request. Moves waiting -> connected and resets the inactivity timer.
  void touch(uint32_t nowMs);

  // Closes the AP and clears the login.
  void close();

  // Advances the timers. Returns true if this call closed the AP.
  bool tick(uint32_t nowMs);

  // Marks the session logged in when the PIN matches. Only meaningful while the AP is open.
  bool login(const char* enteredPin, const char* expectedPin);

  bool loggedIn() const { return loggedIn_; }
  bool isOpen() const { return state_ != State::kClosed; }
  State state() const { return state_; }

 private:
  State state_ = State::kClosed;
  uint32_t sinceMs_ = 0;
  bool loggedIn_ = false;
};

// Fixed-length compare of the entered PIN. Empty expected PIN never matches.
bool pinMatches(const char* entered, const char* expected);

}  // namespace ap_session
