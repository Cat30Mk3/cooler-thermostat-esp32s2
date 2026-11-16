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

// Build ID ("hash|stamp") of the last image installed by OTA, read from NVS by the caller.
// Empty or unset means no OTA record, so the page reports USB.
void setLastOtaBuild(const char* buildId);

}  // namespace ota_portal
