#pragma once
// OTA web pages (design section 16.10). Serves the Maintenance page. The upload handler is
// added separately. Login and request bookkeeping stay in web_portal; the caller passes them in.

#include <WebServer.h>

#include <functional>

namespace ota_portal {

// gate() runs the portal's per-request steps (activity and login). It returns true when the page may be served.
void attach(WebServer& server, std::function<bool()> gate);

}  // namespace ota_portal
