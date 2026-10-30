#pragma once
// Phase 2 web portal (design section 11). Owns the Wi-Fi access point, the captive DNS and
// the HTTP pages. The open/closed rules and the PIN login live in ap_session; this layer
// applies them to the radio and the server.

#include <DNSServer.h>
#include <WebServer.h>

#include "ap_session.h"
#include "app_state.h"

namespace web_portal {

class Portal {
 public:
  Portal(app::Live& live, ap_session::Session& session);

  // Call once per loop pass. Advances the session timers, starts or stops the AP to match
  // the session, serves pending requests and runs the deferred exit and reboot.
  void service(uint32_t nowMs);

 private:
  void start();
  void stop();

  void onRequest();
  bool requireLogin();
  void redirect(const char* location);
  void sendPage(const char* html);
  void pageRoot();
  void postLogin();
  void jsonStatus();
  void exitPortal();
  void exitConfirm();
  void applyExitChoice(const String& reason);
  void rebootDevice();

  app::Live& live_;
  ap_session::Session& session_;
  WebServer server_;
  DNSServer dns_;
  bool running_ = false;
  uint8_t lastStations_ = 0;
  uint32_t nowMs_ = 0;
  bool exitPending_ = false;
  uint32_t exitAtMs_ = 0;
  bool rebootPending_ = false;
  uint32_t rebootAtMs_ = 0;
};

}  // namespace web_portal
