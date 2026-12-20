#pragma once
// Phase 2 web portal (design section 11). Owns the Wi-Fi access point, the captive DNS and
// the HTTP pages. The open/closed rules and the PIN login live in ap_session; this layer
// applies them to the radio and the server.

#include <DNSServer.h>
#include <WebServer.h>

#include <functional>

#include "ap_session.h"
#include "app_state.h"
#include "clock_rtc.h"
#include "minute_log.h"
#include "ota_check.h"
#include "settings.h"

namespace web_portal {

class Portal {
 public:
  Portal(app::Live& live, ap_session::Session& session, settings::IKeyValueStore& store,
         ClockRtc& clock, minute_log::Log& log);

  // Call once per loop pass. Advances the session timers, starts or stops the AP to match
  // the session, serves pending requests and runs the deferred exit and reboot.
  void service(uint32_t nowMs);

 // True from a successful Update until the reboot. The cooler is held OFF during this time.
 bool rebootPending() const { return rebootPending_; }

  // Runs just before every planned restart (OTA, rollback, reboot request) so the caller can
  // store its totals. The minute log is flushed by the portal itself.
  void setBeforeRestart(std::function<void()> fn) { beforeRestart_ = std::move(fn); }

 private:
  void start();
  void stop();

  void onRequest();
  bool requireLogin();
  bool requireLoginApi();
  void redirect(const char* location);
  void sendPage(const char* html);
  void sendText(int code, const char* text);
  void pageRoot();
  void postLogin();
  void jsonStatus();
  void settingsJson();
  void tempPage();
  void tempApply();
  void systemApply();
  bool stageForm(const char* const* keys, size_t count, settings::Values& cand);
  void clockPage();
  void clockSet();
  void clockSync();
  void factoryPage();
  void factoryConfirmPage();
  void factoryReset();
  void energyPage();
  void energyConfirmPage();
  void energyReset();
  void energyRows();
  void trendPage();
  void trendSummary();
  void trendData();
  void logCsv();
  void flushLog();
  void exitPortal();
  void exitConfirm();
  void menuPage();
  void aboutPage();
  bool applyExitChoice(const String& reason);
  bool saveSettings();
  void discardUnsaved();
  bool zoneFromForm(uint8_t& tz);
  bool saveZone(uint8_t tz);
  void rebootDevice();

  app::Live& live_;
  ap_session::Session& session_;
  settings::IKeyValueStore& store_;
  ClockRtc& clock_;
  minute_log::Log& log_;
  WebServer server_;
  DNSServer dns_;
  bool running_ = false;
  uint32_t nowMs_ = 0;
  bool exitPending_ = false;
  uint32_t exitAtMs_ = 0;
  bool rebootPending_ = false;
  uint32_t rebootAtMs_ = 0;
  std::function<void()> beforeRestart_;
  uint8_t apStationsShown_ = 0;
  ota_check::BatteryWindow batteryWindow_{cfg::kOtaBatterySamples};
  uint32_t batterySampleAtMs_ = 0;
};

}  // namespace web_portal
