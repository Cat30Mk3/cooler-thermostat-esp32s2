#pragma once
// Web access point session rules (design section 11.1). Pure logic: no Arduino or ESP calls.

#include <stdint.h>

#include "config.h"

namespace ap_session {

enum class State : uint8_t {
  kClosed,         // AP off
  kWaitingClient,  // AP on, no client yet; closes after kApWaitClientMs
  kConnected,      // a client has been seen; closes after the inactivity period of silence
};

class Session {
 public:
  // Inactivity period used while connected. Takes effect from the next touch, so set it before opening.
  void setInactivityMs(uint32_t ms) { inactivityMs_ = ms; }
  uint32_t inactivityMs() const { return inactivityMs_; }

  // Button press opens the AP when closed. Ignored while it is open.
  void pressButton(uint32_t nowMs);

  // A client joined or sent a request. Moves waiting -> connected and resets the inactivity timer.
  void touch(uint32_t nowMs);

  // Reports the number of connected clients. A rise counts as a touch. A fall to zero after a
  // client was seen closes the AP, so a phone that leaves cannot leave a logged-in AP open.
  void setStationCount(uint8_t stations, uint32_t nowMs);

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
  uint32_t inactivityMs_ = cfg::kApTimeoutDefaultMin * 60000u;
  uint8_t stations_ = 0;
  bool loggedIn_ = false;
};

// Fixed-length compare of the entered PIN. Empty expected PIN never matches.
bool pinMatches(const char* entered, const char* expected);

}  // namespace ap_session
