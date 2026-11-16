#pragma once
// OTA web pages (design section 16.10): the Maintenance page and the firmware upload.
// Login, activity bookkeeping, and hardware access stay in web_portal and main; the caller passes them in.

#include <WebServer.h>

#include <functional>

namespace ota_portal {

struct Hooks {
  std::function<bool()> gate;         // Maintenance page: per-request steps and login redirect; true to serve
  std::function<bool()> loggedIn;     // upload: login check with no response (the upload handler sends the reply)
  std::function<void()> touch;        // session activity: keepalive and upload start
  std::function<float()> batteryV;    // 12 V reading; NaN when not valid
  std::function<void()> coolerOff;    // cooler forced OFF for the whole upload (D-132)
  std::function<void()> feedWatchdog;
  std::function<void(uint32_t delayMs)> scheduleReboot;  // reboot after the success page is sent
};

void attach(WebServer& server, const Hooks& hooks);

// Call once at boot. Reads and clears the flag left by a successful Update reboot.
void noteBootAfterUpdate();
bool bootAfterUpdate();

// Install records for slot app0 and app1 ("hash|stamp" each), read from NVS by the caller.
// An empty record means that slot was not installed by OTA, so its row reads USB.
void setInstallRecords(const char* app0, const char* app1);

}  // namespace ota_portal
