#include "web_portal.h"

#include <Arduino.h>
#include <WiFi.h>
#include <stdarg.h>
#include <stdio.h>

#include "board_io.h"
#include "config.h"
#include "faults.h"
#include "secrets.h"

namespace web_portal {

namespace {

// Design 11 alarm code for the boot warning. It is web-only and has no LED code (D-59).
constexpr uint8_t kBootWarningCode = 11;

// Pages are plain string constants in flash. Scripts poll /status every 2 s.
// Same markup and CSS as the matrix clock AP login page, so the two portals look alike.
constexpr char kLoginPage[] = R"HTML(<!doctype html><html><head><meta charset='utf-8'><meta name='viewport' content='width=device-width,initial-scale=1'><title>Cooler AP Setup</title><style>body{font-family:sans-serif;background:#1a1a1a;margin:0;padding:10px;}.c{max-width:500px;margin:0 auto;background:#fff;border-radius:6px;overflow:hidden;}h1{background:#1fa3ec;color:#fff;padding:8px 14px;margin:0;font-size:1.1em;font-weight:bold;}.bdy{padding:10px 14px;}label{display:block;font-size:.85em;color:#555;margin-bottom:2px;}input[type=password]{width:100%;box-sizing:border-box;padding:8px;border:1px solid #ccc;border-radius:4px;font-size:1em;margin-bottom:8px;}.btn{display:block;width:100%;padding:11px;border:0;border-radius:4px;font-size:1em;font-family:inherit;cursor:pointer;margin:5px 0;color:#fff;text-align:center;text-decoration:none;box-sizing:border-box;}.bn{background:#1fa3ec;}.bk{background:#888;}.msg{background:#fff3cd;border:1px solid #ffc107;padding:8px;border-radius:4px;margin:6px 0;color:#555;font-size:.9em;}</style></head><body><div class='c'><h1>Cooler AP Setup</h1><div class='bdy'>
<p style='color:#555;font-size:.9em;'>Enter the 4-digit PIN.</p>
<div class='msg' id='m' style='display:none;'>Invalid PIN</div>
<form method='POST' action='/login'>
<label for='pin'>PIN</label>
<input type='password' id='pin' name='pin' maxlength='4' inputmode='numeric' autocomplete='off' required>
<div style='display:flex;gap:8px;'>
<button type='submit' class='btn bn' style='flex:1;margin:0;'>Login</button>
<button type='button' class='btn bk' style='flex:1;margin:0;' onclick='location.href="/exit/login-cancel"'>Cancel</button>
</div>
</form>
</div></div>
<script>if(location.search.indexOf('bad=1')>=0)document.getElementById('m').style.display='block';</script>
</body></html>)HTML";

constexpr char kMenuPage[] = R"HTML(<!doctype html><html><head><meta charset='utf-8'><meta name='viewport' content='width=device-width,initial-scale=1'><title>Cooler Menu</title><style>body{font-family:sans-serif;background:#1a1a1a;margin:0;padding:10px;}.c{max-width:500px;margin:0 auto;background:#fff;border-radius:6px;overflow:hidden;}h1{background:#1fa3ec;color:#fff;padding:8px 14px;margin:0;font-size:1.1em;font-weight:bold;}.bdy{padding:10px 14px;}.btn{display:block;width:100%;padding:11px;border:0;border-radius:4px;font-size:1em;font-family:inherit;cursor:pointer;margin:5px 0;color:#fff;text-align:center;text-decoration:none;box-sizing:border-box;}.bn{background:#1fa3ec;}.bk{background:#888;}.bg{background:#2e7d32;}</style></head><body><div class='c'><h1>Cooler Menu</h1><div class='bdy'>
<button type='button' class='btn bn' onclick='location.href="/main"'>Main</button>
<button type='button' class='btn bn' onclick='location.href="/system"'>System</button>
<button type='button' class='btn bg' onclick='location.href="/exit/confirm?reason=save&back=menu"'>Save &amp; Exit</button>
<button type='button' class='btn bk' onclick='location.href="/exit/confirm?reason=cancel&back=menu"'>Cancel &amp; Exit</button>
</div></div></body></html>)HTML";

// Main status page: same markup and CSS as the matrix clock pages.
constexpr char kMainPage[] = R"HTML(<!doctype html><html><head><meta charset='utf-8'><meta name='viewport' content='width=device-width,initial-scale=1'><title>Cooler Main</title><style>body{font-family:sans-serif;background:#1a1a1a;margin:0;padding:10px;}.c{max-width:500px;margin:0 auto;background:#fff;border-radius:6px;overflow:hidden;}h1{background:#1fa3ec;color:#fff;padding:8px 14px;margin:0;font-size:1.1em;font-weight:bold;}h2{color:#333;margin:14px 14px 4px;font-size:.95em;border-bottom:1px solid #ddd;padding-bottom:4px;}.bdy{padding:10px 14px;}table{width:100%;border-collapse:collapse;font-size:.9em;}td{padding:5px 4px;border-bottom:1px solid #eee;}td:first-child{font-weight:bold;color:#555;width:44%;}.btn{display:block;width:100%;padding:11px;border:0;border-radius:4px;font-size:1em;font-family:inherit;cursor:pointer;margin:5px 0;color:#fff;text-align:center;text-decoration:none;box-sizing:border-box;}.bn{background:#1fa3ec;}.bk{background:#888;}.bg{background:#2e7d32;}.msg{background:#fff3cd;border:1px solid #ffc107;padding:8px;border-radius:4px;margin:6px 0;color:#555;font-size:.9em;}</style></head><body><div class='c'><h1>Cooler Main</h1><div class='bdy'>
<table>
<tr><td>Temperature</td><td id="t">--</td></tr>
<tr><td>12 V</td><td id="v">--</td></tr>
<tr><td>Current</td><td id="a">--</td></tr>
<tr><td>Power</td><td id="p">--</td></tr>
<tr><td>Cooling</td><td id="c">--</td></tr>
<tr><td>Mode</td><td id="m">--</td></tr>
</table>
<h2 id="s">No Alarm</h2>
<ul id="al"></ul>
<button type='button' class='btn bn' onclick='location.href="/menu"'>Menu</button>
<button type='button' class='btn bg' onclick='location.href="/exit/confirm?reason=save&back=main"'>Save &amp; Exit</button>
<button type='button' class='btn bk' onclick='location.href="/exit/confirm?reason=cancel&back=main"'>Cancel &amp; Exit</button>
<button type='button' class='btn bk' onclick='location.href="/exit/confirm?reason=exit&back=main"'>Exit</button>
</div></div>
<script>
function f(v,d,u){return v===null?'--':v.toFixed(d)+u;}
async function poll(){
  try{
    const r=await fetch('/status',{cache:'no-store'});
    if(!r.ok){document.getElementById('s').textContent='Session ended. Reconnect to the AP.';return;}
    const s=await r.json();
    document.getElementById('t').textContent=f(s.temp,2,' C');
    document.getElementById('v').textContent=f(s.volts,2,' V');
    document.getElementById('a').textContent=f(s.amps,2,' A');
    document.getElementById('p').textContent=f(s.power,2,' W');
    document.getElementById('c').textContent=s.cool?'ON':'OFF';
    document.getElementById('m').textContent=s.mode==='MANUAL'?'MANUAL (manualOn '+(s.manualOn?'ON':'OFF')+')':'AUTO';
    const n=s.alarms.length;
    document.getElementById('s').textContent=n?n+(n===1?' active alarm':' active alarms'):'No Alarm';
    const list=document.getElementById('al');
    list.textContent='';
    for(const x of s.alarms){const li=document.createElement('li');li.textContent=x.code+' - '+x.title;list.appendChild(li);}
  }catch(e){}
}
poll();setInterval(poll,2000);
</script>
</body></html>)HTML";

constexpr char kSystemPage[] = R"HTML(<!doctype html><html><head><meta charset='utf-8'><meta name='viewport' content='width=device-width,initial-scale=1'><title>Cooler System</title><style>body{font-family:sans-serif;background:#1a1a1a;margin:0;padding:10px;}.c{max-width:500px;margin:0 auto;background:#fff;border-radius:6px;overflow:hidden;}h1{background:#1fa3ec;color:#fff;padding:8px 14px;margin:0;font-size:1.1em;font-weight:bold;}.bdy{padding:10px 14px;}table{width:100%;border-collapse:collapse;font-size:.9em;}td{padding:5px 4px;border-bottom:1px solid #eee;}td:first-child{font-weight:bold;color:#555;width:44%;}.btn{display:block;width:100%;padding:11px;border:0;border-radius:4px;font-size:1em;font-family:inherit;cursor:pointer;margin:5px 0;color:#fff;text-align:center;text-decoration:none;box-sizing:border-box;}.bn{background:#1fa3ec;}.bk{background:#888;}.br{background:#b00020;}</style></head><body><div class='c'><h1>Cooler System</h1><div class='bdy'>
<table>
<tr><td>Health</td><td id="g">--</td></tr>
</table>
<button type='button' class='btn bn' onclick='location.href="/menu"'>Menu</button>
<button type='button' class='btn br' onclick='location.href="/reboot/confirm"'>Reboot</button>
<button type='button' class='btn bk' onclick='location.href="/exit/confirm?reason=exit&back=system"'>Exit</button>
</div></div>
<script>
async function poll(){
  try{
    const r=await fetch('/status',{cache:'no-store'});
    if(!r.ok)return;
    const s=await r.json();
    document.getElementById('g').textContent='GAP='+s.gapMs+' ms (worst gap between watchdog feeds since boot)';
  }catch(e){}
}
    poll();setInterval(poll,2000);
</script>
</body></html>)HTML";

constexpr char kExitPage[] = R"HTML(<!doctype html><html><head><meta charset='utf-8'><meta name='viewport' content='width=device-width,initial-scale=1'><title>Cooler Exit</title><style>body{font-family:sans-serif;background:#1a1a1a;margin:0;padding:10px;}.c{max-width:500px;margin:0 auto;background:#fff;border-radius:6px;overflow:hidden;}h1{background:#1fa3ec;color:#fff;padding:8px 14px;margin:0;font-size:1.1em;font-weight:bold;}.bdy{padding:10px 14px;color:#555;}</style></head><body><div class='c'><h1>Cooler Exited</h1><div class='bdy'><p>The web access point is closing. Press the AP button on the controller to log in again.</p></div></div></body></html>)HTML";

constexpr char kExitConfirmPage[] = R"HTML(<!doctype html><html><head><meta charset='utf-8'><meta name='viewport' content='width=device-width,initial-scale=1'><title>Cooler Exit</title><style>body{font-family:sans-serif;background:#1a1a1a;margin:0;padding:10px;}.c{max-width:500px;margin:0 auto;background:#fff;border-radius:6px;overflow:hidden;}h1{background:#1fa3ec;color:#fff;padding:8px 14px;margin:0;font-size:1.1em;font-weight:bold;}.bdy{padding:10px 14px;color:#555;}.btn{display:block;width:100%;padding:11px;border:0;border-radius:4px;font-size:1em;font-family:inherit;cursor:pointer;margin:5px 0;color:#fff;text-align:center;text-decoration:none;box-sizing:border-box;}.bn{background:#1fa3ec;}.bk{background:#888;}.bg{background:#2e7d32;}</style></head><body><div class='c'><h1>%s</h1><div class='bdy'>
<p>%s</p>
<form method='POST' action='/exit?reason=%s' style='margin:0'><button type='submit' class='btn %s'>%s</button></form>
<button type='button' class='btn bk' onclick='location.href="%s"'>Back</button>
</div></div></body></html>)HTML";

constexpr char kRebootConfirmPage[] = R"HTML(<!doctype html><html><head><meta charset='utf-8'><meta name='viewport' content='width=device-width,initial-scale=1'><title>Cooler Reboot</title><style>body{font-family:sans-serif;background:#1a1a1a;margin:0;padding:10px;}.c{max-width:500px;margin:0 auto;background:#fff;border-radius:6px;overflow:hidden;}h1{background:#1fa3ec;color:#fff;padding:8px 14px;margin:0;font-size:1.1em;font-weight:bold;}.bdy{padding:10px 14px;color:#555;}.btn{display:block;width:100%;padding:11px;border:0;border-radius:4px;font-size:1em;font-family:inherit;cursor:pointer;margin:5px 0;color:#fff;text-align:center;text-decoration:none;box-sizing:border-box;}.bk{background:#888;}.br{background:#b00020;}</style></head><body><div class='c'><h1>Reboot?</h1><div class='bdy'>
<p>Reboot the controller now?</p>
<form method='POST' action='/reboot' style='margin:0'><button type='submit' class='btn br'>Reboot</button></form>
<button type='button' class='btn bk' onclick='location.href="/system"'>Back</button>
</div></div></body></html>)HTML";

constexpr char kRebootPage[] = R"HTML(<!doctype html><html><head><meta charset='utf-8'><meta name='viewport' content='width=device-width,initial-scale=1'><title>Cooler Reboot</title><style>body{font-family:sans-serif;background:#1a1a1a;margin:0;padding:10px;}.c{max-width:500px;margin:0 auto;background:#fff;border-radius:6px;overflow:hidden;}h1{background:#1fa3ec;color:#fff;padding:8px 14px;margin:0;font-size:1.1em;font-weight:bold;}.bdy{padding:10px 14px;color:#555;}</style></head><body><div class='c'><h1>Rebooting</h1><div class='bdy'><p>The controller is restarting. Wait about 15 seconds, then press the AP button to log in again.</p></div></div></body></html>)HTML";


// Status reply is built into this fixed buffer. Nothing on the heap.
char g_statusJson[cfg::kStatusJsonBytes];

// Stage 1 has no user settings, so no changes can be pending. Stage 2 supplies the real count.
constexpr unsigned kPendingChanges = 0;

// Exit confirm page is filled from kExitConfirmPage into this fixed buffer.
char g_exitConfirmHtml[sizeof(kExitConfirmPage) + 256];

// Appends to a fixed buffer. Any overflow sets ok = false and stops writing.
struct Json {
  char* buf;
  size_t cap;
  size_t len;
  bool ok;

  Json(char* b, size_t c) : buf(b), cap(c), len(0), ok(true) {}

  void add(const char* fmt, ...) {
    if (!ok) return;
    va_list args;
    va_start(args, fmt);
    const int n = vsnprintf(buf + len, cap - len, fmt, args);
    va_end(args);
    if (n < 0 || static_cast<size_t>(n) >= cap - len) {
      ok = false;
      return;
    }
    len += static_cast<size_t>(n);
  }
};

const char* boolText(bool v) { return v ? "true" : "false"; }

// Invalid readings are sent as null so the page shows "--" instead of a stale value.
void addReading(Json& j, const char* key, bool valid, float value) {
  if (valid) {
    j.add("\"%s\":%.2f,", key, static_cast<double>(value));
  } else {
    j.add("\"%s\":null,", key);
  }
}

bool buildStatusJson(const app::Live& live, char* out, size_t cap) {
  Json j{out, cap};
  const bool powerValid = live.voltsValid && live.ampsValid;
  j.add("{");
  addReading(j, "temp", live.haveGoodTemp && !live.sensorFault, live.tempC);
  addReading(j, "volts", live.voltsValid, live.volts);
  addReading(j, "amps", live.ampsValid, live.amps);
  addReading(j, "power", powerValid, live.volts * live.amps);
  j.add("\"cool\":%s,", boolText(live.coolerOn));
  j.add("\"mode\":\"%s\",", live.settings.manualMode ? "MANUAL" : "AUTO");
  j.add("\"manualOn\":%s,", boolText(live.settings.manualOn));
  j.add("\"sensorFault\":%s,", boolText(live.sensorFault));
  j.add("\"gapMs\":%lu,", static_cast<unsigned long>(live.worstFeedGapMs));
  if (live.clockValid) {
    const DateTime& t = live.clockNow;
    j.add("\"clock\":\"%04d-%02d-%02d %02d:%02d:%02d\",", static_cast<int>(t.year()),
          static_cast<int>(t.month()), static_cast<int>(t.day()), static_cast<int>(t.hour()),
          static_cast<int>(t.minute()), static_cast<int>(t.second()));
  } else {
    j.add("\"clock\":null,");
  }
  // Live alarms in LED priority order, then the boot warning (design 11.3). The boot warning
  // is web-only: it has no LED code (D-59).
  j.add("\"alarms\":[");
  bool first = true;
  for (uint8_t code : faults::kAlarmPriority) {
    if (!faults::alarmActive(live.out.alarms, code)) continue;
    j.add("%s{\"code\":%u,\"title\":\"%s\"}", first ? "" : ",", static_cast<unsigned>(code),
          faults::alarmTitle(code));
    first = false;
  }
  if (live.bootWarning) {
    j.add("%s{\"code\":%u,\"title\":\"Boot warning: a saved setting was reset to its default\"}",
          first ? "" : ",", static_cast<unsigned>(kBootWarningCode));
  }
  j.add("]}");
  return j.ok;
}

}  // namespace

Portal::Portal(app::Live& live, ap_session::Session& session)
    : live_(live), session_(session), server_(cfg::kWebPort) {
  server_.on("/", HTTP_GET, [this] {
    onRequest();
    pageRoot();
  });
  server_.on("/login", HTTP_POST, [this] {
    onRequest();
    postLogin();
  });
  server_.on("/menu", HTTP_GET, [this] {
    onRequest();
    if (requireLogin()) sendPage(kMenuPage);
  });
  server_.on("/main", HTTP_GET, [this] {
    onRequest();
    if (requireLogin()) sendPage(kMainPage);
  });
  server_.on("/system", HTTP_GET, [this] {
    onRequest();
    if (requireLogin()) sendPage(kSystemPage);
  });
  server_.on("/status", HTTP_GET, [this] {
    onRequest();
    jsonStatus();
  });
  server_.on("/exit", HTTP_POST, [this] {
    onRequest();
    if (requireLogin()) {
      applyExitChoice(server_.arg("reason"));
      exitPortal();
    }
  });
  // Cancel on the login page closes the AP before login, as on the matrix clock.
  server_.on("/exit/login-cancel", HTTP_GET, [this] {
    onRequest();
    exitPortal();
  });
  server_.on("/exit/confirm", HTTP_GET, [this] {
    onRequest();
    if (requireLogin()) exitConfirm();
  });
  server_.on("/reboot", HTTP_POST, [this] {
    onRequest();
    if (requireLogin()) rebootDevice();
  });
  server_.on("/reboot/confirm", HTTP_GET, [this] {
    onRequest();
    if (requireLogin()) sendPage(kRebootConfirmPage);
  });
  // Captive portal: any other address (including the phone's connectivity checks) goes to /.
  server_.onNotFound([this] {
    onRequest();
    redirect("/");
  });
}

void Portal::service(uint32_t nowMs) {
  nowMs_ = nowMs;
  session_.tick(nowMs);

  if (exitPending_ && static_cast<int32_t>(nowMs - exitAtMs_) >= 0) {
    exitPending_ = false;
    session_.close();
  }
  if (rebootPending_ && static_cast<int32_t>(nowMs - rebootAtMs_) >= 0) {
    ESP.restart();
  }

  if (session_.isOpen() && !running_) {
    start();
  } else if (!session_.isOpen() && running_) {
    stop();
  }
  if (!running_) return;

  // A client joining counts as activity even before its first request.
  const uint8_t stations = WiFi.softAPgetStationNum();
  if (stations > lastStations_) session_.touch(nowMs);
  lastStations_ = stations;

  dns_.processNextRequest();
  server_.handleClient();
}

void Portal::start() {
  WiFi.mode(WIFI_AP);
  const IPAddress ip(cfg::kApIp[0], cfg::kApIp[1], cfg::kApIp[2], cfg::kApIp[3]);
  WiFi.softAPConfig(ip, ip, IPAddress(255, 255, 255, 0));
  if (!WiFi.softAP(cfg::kApSsid, secrets::kApPassphrase, cfg::kApChannel, false,
                   cfg::kApMaxClients)) {
    Serial.println("WARNING: web access point failed to start");
    session_.close();
    return;
  }
  dns_.start(cfg::kDnsPort, "*", ip);
  server_.begin();
  running_ = true;
  lastStations_ = 0;
  // A pending exit or reboot belongs to the previous session and must not close this one.
  exitPending_ = false;
  rebootPending_ = false;
  board_io::setApLed(true);
  Serial.printf("Web AP open: SSID %s\n", cfg::kApSsid);
}

void Portal::stop() {
  server_.stop();
  dns_.stop();
  WiFi.softAPdisconnect(true);
  WiFi.mode(WIFI_OFF);
  running_ = false;
  board_io::setApLed(false);
  Serial.println("Web AP closed");
}

void Portal::onRequest() {
  session_.touch(nowMs_);
}

bool Portal::requireLogin() {
  if (session_.loggedIn()) return true;
  redirect("/");
  return false;
}

void Portal::redirect(const char* location) {
  server_.sendHeader("Location", location);
  server_.sendHeader("Connection", "close");
  server_.send(303, "text/plain", "");
}

void Portal::sendPage(const char* html) {
  server_.sendHeader("Connection", "close");
  server_.send(200, "text/html", html);
}

void Portal::pageRoot() {
  if (session_.loggedIn()) {
    redirect("/main");
    return;
  }
  sendPage(kLoginPage);
}

void Portal::postLogin() {
  const String pin = server_.arg("pin");
  if (session_.login(pin.c_str(), secrets::kLoginPin)) {
    redirect("/main");
    return;
  }
  redirect("/?bad=1");
}

void Portal::jsonStatus() {
  server_.sendHeader("Connection", "close");
  if (!session_.loggedIn()) {
    server_.send(403, "application/json", "{\"error\":\"login\"}");
    return;
  }
  if (!buildStatusJson(live_, g_statusJson, sizeof(g_statusJson))) {
    server_.send(500, "text/plain", "status buffer too small");
    return;
  }
  server_.send(200, "application/json", g_statusJson);
}

void Portal::exitPortal() {
  sendPage(kExitPage);
  exitPending_ = true;
  exitAtMs_ = nowMs_ + cfg::kApExitDelayMs;
}

// reason is save, cancel or exit. The Save & Exit and Cancel & Exit actions take effect here.
void Portal::applyExitChoice(const String& reason) {
  if (reason == "save") {
    // Stage 2: write the changed settings to NVS here.
  } else if (reason == "cancel") {
    // Stage 2: reload the settings from NVS here, discarding the changes.
  }
}

// reason sets the title, text and button. back is the page the Cancel button returns to.
void Portal::exitConfirm() {
  const String reason = server_.arg("reason");
  const String back = server_.arg("back");
  const char* backUrl = "/main";
  if (back == "menu") backUrl = "/menu";
  else if (back == "system") backUrl = "/system";

  const char* title = "Exit?";
  const char* reasonId = "exit";
  const char* btnClass = "bn";
  const char* btnLabel = "Exit";
  char text[96];
  if (reason == "save") {
    title = "Save &amp; Exit?";
    reasonId = "save";
    btnClass = "bg";
    btnLabel = "Save &amp; Exit";
    snprintf(text, sizeof(text), "Save %u changes and close the web access point?", kPendingChanges);
  } else if (reason == "cancel") {
    title = "Cancel &amp; Exit?";
    reasonId = "cancel";
    btnClass = "bk";
    btnLabel = "Cancel &amp; Exit";
    snprintf(text, sizeof(text), "Discard %u unsaved changes and close the web access point?", kPendingChanges);
  } else {
    snprintf(text, sizeof(text), "Close the web access point now?");
  }
  snprintf(g_exitConfirmHtml, sizeof(g_exitConfirmHtml), kExitConfirmPage, title, text, reasonId, btnClass,
           btnLabel, backUrl);
  sendPage(g_exitConfirmHtml);
}

void Portal::rebootDevice() {
  sendPage(kRebootPage);
  rebootPending_ = true;
  rebootAtMs_ = nowMs_ + cfg::kRebootDelayMs;
}

}  // namespace web_portal
