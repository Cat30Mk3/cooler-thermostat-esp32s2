#include "ota_portal.h"

#include <Arduino.h>
#include <Update.h>
#include <esp_attr.h>
#include <esp_ota_ops.h>
#include <math.h>
#include <stdio.h>
#include <string.h>

#include "config.h"
#include "build_info.h"
#include "ota_check.h"

namespace ota_portal {

namespace {

// Set on a successful Update; survives ESP.restart and watchdog resets, lost on power loss.
constexpr uint32_t kUpdateBootMagic = 0x0A7AB007u;
RTC_NOINIT_ATTR uint32_t g_rtcUpdateMagic;
bool g_bootAfterUpdate = false;

// %s info block, then the script values: %u slot bytes, battery text or null, minimum battery volts.
constexpr char kMaintenanceTemplate[] = R"HTML(<!doctype html><html><head><meta charset='utf-8'><meta name='viewport' content='width=device-width,initial-scale=1'><title>Cooler Maintenance</title><style>body{font-family:sans-serif;background:#1a1a1a;margin:0;padding:10px;}.c{max-width:500px;margin:0 auto;background:#fff;border-radius:6px;overflow:hidden;}h1{background:#1fa3ec;color:#fff;padding:8px 14px;margin:0;font-size:1.1em;font-weight:bold;}.bdy{padding:10px 14px;}p{color:#555;font-size:.9em;}input[type=file]{width:100%%;box-sizing:border-box;margin:8px 0;}.btn{display:block;width:100%%;padding:11px;border:0;border-radius:4px;font-size:1em;font-family:inherit;cursor:pointer;margin:5px 0;color:#fff;text-align:center;text-decoration:none;box-sizing:border-box;}.btn:disabled{opacity:.5;cursor:default;}.bn{background:#1fa3ec;}.bk{background:#888;}.msg{border:1px solid #ccc;padding:8px;border-radius:4px;margin:6px 0;color:#555;font-size:.9em;background:#f5f5f5;}.ok{background:#e8f5e9;border-color:#2e7d32;}.bad{background:#ffebee;border-color:#c62828;}table{width:100%%;border-collapse:collapse;font-size:.9em;}th,td{text-align:left;padding:3px 4px;border-bottom:1px solid #ddd;}</style></head><body><div class='c'><h1>Cooler Maintenance</h1><div class='bdy'>
<p>Firmware update. Choose the firmware file (.bin) first. Update is enabled only when the file passes the checks. Cancel clears the choice and stays on this page. Menu leaves without changes.</p>
<div class='msg' id='info'>%s<br>12 V: <span id='bv'></span>.<br>File size: <span id='sz'>none chosen</span>.</div>
<form id='fm' method='POST' action='/ota/upload' enctype='multipart/form-data'>
<input type='file' id='f' name='firmware' accept='.bin,application/octet-stream'>
<div class='msg' id='m'>No file chosen.</div>
<button type='submit' class='btn bn' id='u' disabled>Update</button>
<button type='button' class='btn bk' id='c'>Cancel</button>
<button type='button' class='btn bk' onclick='location.href="/menu"'>Menu</button>
</form>
<button type='button' class='btn bn' id='rb' onclick='location.href="/ota/rollback"'>Roll back to Standby</button>
</div></div>
<script>
var SLOT=%u;
var BATT=%s;
var MINV=%.1f;
var HASTARGET=%u;
var f=document.getElementById('f'),m=document.getElementById('m'),u=document.getElementById('u'),fm=document.getElementById('fm');
var ok=false;
function show(t,good){m.textContent=t;m.className='msg '+(good?'ok':'bad');}
function setOk(v,t){ok=v;u.disabled=!v;show(t,v);}
var batOk=BATT!==null&&BATT>=MINV;
document.getElementById('bv').textContent=(BATT===null?'not available':BATT.toFixed(2)+' V')+' (update minimum '+MINV.toFixed(1)+' V)';
if(!batOk){
  f.disabled=true;
  setOk(false,BATT===null?'12 V reading is not available. File pick and Update are disabled. Check the battery, then reload this page.':'12 V is '+BATT.toFixed(2)+' V, below the '+MINV.toFixed(1)+' V minimum. File pick and Update are disabled. Charge the battery, then reload this page.');
}
var rb=document.getElementById('rb');
rb.disabled=!(HASTARGET===1&&batOk);
document.getElementById('c').addEventListener('click',function(){
  f.value='';
  document.getElementById('sz').textContent='none chosen';
  if(batOk)setOk(false,'No file chosen.');
});
f.addEventListener('click',function(){
  fetch('/ota/keepalive',{cache:'no-store'}).then(function(r){if(!r.ok)setOk(false,'Session ended. Reconnect to the AP and log in again.');}).catch(function(){});
});
f.addEventListener('change',async function(){
  var file=f.files[0];
  document.getElementById('sz').textContent=file?file.size+' bytes':'none chosen';
  if(!file){setOk(false,'No file chosen.');return;}
  if(file.size<24){setOk(false,'File is too small to be a firmware image.');return;}
  if(file.size>SLOT){setOk(false,'File is larger than the update slot ('+SLOT+' bytes).');return;}
  var head=new Uint8Array(await file.slice(0,1024).arrayBuffer());
  if(head[0]!==0xE9){setOk(false,'Not an ESP32 firmware image (.bin).');return;}
  var chip=head[12]|(head[13]<<8);
  if(chip!==2){setOk(false,'This image is for a different chip (ID '+chip+'). The ESP32-S2 needs ID 2.');return;}
  fm.action='/ota/upload?size='+file.size;
  setOk(true,'File looks like an ESP32-S2 image: '+file.name+'. The device checks it again before any write.');
});
fm.addEventListener('submit',function(e){
  if(!ok){e.preventDefault();return;}
  u.disabled=true;
  show('Uploading. Do not power off. The cooler stays off during the update.',true);
});
</script>
</body></html>)HTML";

// %s info table, %s 12 V as JavaScript, %.1f minimum volts, %u rollback allowed (0 or 1).
constexpr char kRollbackTemplate[] = R"HTML(<!doctype html><html><head><meta charset='utf-8'><meta name='viewport' content='width=device-width,initial-scale=1'><title>Cooler Rollback</title><style>body{font-family:sans-serif;background:#1a1a1a;margin:0;padding:10px;}.c{max-width:500px;margin:0 auto;background:#fff;border-radius:6px;overflow:hidden;}h1{background:#1fa3ec;color:#fff;padding:8px 14px;margin:0;font-size:1.1em;font-weight:bold;}.bdy{padding:10px 14px;}p{color:#555;font-size:.9em;}.btn{display:block;width:100%%;padding:11px;border:0;border-radius:4px;font-size:1em;font-family:inherit;cursor:pointer;margin:5px 0;color:#fff;text-align:center;box-sizing:border-box;}.btn:disabled{opacity:.5;cursor:default;}.bn{background:#1fa3ec;}.bk{background:#888;}.msg{border:1px solid #ccc;padding:8px;border-radius:4px;margin:6px 0;color:#555;font-size:.9em;background:#f5f5f5;}table{width:100%%;border-collapse:collapse;font-size:.9em;}th,td{text-align:left;padding:3px 4px;border-bottom:1px solid #ddd;}</style></head><body><div class='c'><h1>Cooler Rollback</h1><div class='bdy'>
<p>Rollback makes the Standby image the running firmware. The running image becomes Standby, so you can return to it from this page. Settings, energy totals and the log are kept.</p>
<div class='msg'>%s</div>
<div class='msg'>12 V: <span id='bv'></span>.</div>
<form method='POST' action='/ota/rollback/do'>
<button type='submit' class='btn bn' id='rb'>Roll back</button>
</form>
<button type='button' class='btn bk' onclick='location.href="/maintenance"'>Back</button>
</div></div>
<script>
var BATT=%s;
var MINV=%.1f;
var HASTARGET=%u;
var batOk=BATT!==null&&BATT>=MINV;
document.getElementById('bv').textContent=(BATT===null?'not available':BATT.toFixed(2)+' V')+' (rollback minimum '+MINV.toFixed(1)+' V)';
document.getElementById('rb').disabled=!(HASTARGET===1&&batOk);
</script>
</body></html>)HTML";

// Built once per request into static storage, not on the stack (the loop task stack is small).
char g_maintenanceHtml[7168];
char g_rollbackHtml[2560];
char g_resultHtml[1536];

// Function-local so attach() works when called during static construction (Portal is a global).
Hooks& hooksStore() {
  static Hooks h;
  return h;
}

// One upload at a time. All state lives in static storage; the head buffer is 1 KB.
struct Session {
  bool authorised;
  bool failed;
  bool begun;
  bool installed;
  float batteryV;
  size_t declared;
  size_t received;
  size_t headLen;
  uint32_t startMs;
  uint32_t writeMs;
  const char* target;
  char error[160];
  uint8_t head[cfg::kOtaImageHeadBytes];

  void reset() {
    authorised = false;
    failed = false;
    begun = false;
    installed = false;
    batteryV = 0.0f;
    declared = 0;
    received = 0;
    headLen = 0;
    startMs = 0;
    writeMs = 0;
    target = "";
    error[0] = '\0';
  }
};
Session g_up;

const char* rejectText(ota_check::Reject r) {
  switch (r) {
    case ota_check::Reject::kBatteryLow:
      return "The 12 V supply is below the update minimum shown on the Maintenance page. Charge the battery and try again. Nothing was written.";
    case ota_check::Reject::kTooSmall:
      return "File is too small to be a firmware image. Nothing was written.";
    case ota_check::Reject::kTooLarge:
      return "File is larger than the update slot. Nothing was written.";
    case ota_check::Reject::kBadMagic:
      return "Not an ESP32 firmware image (.bin). Nothing was written.";
    case ota_check::Reject::kWrongChip:
      return "This image is for a different chip. The ESP32-S2 needs chip ID 2. Nothing was written.";
    case ota_check::Reject::kNoAppDesc:
      return "Image has no application descriptor. Nothing was written.";
    case ota_check::Reject::kTestBuild:
      return "Test builds are refused. Nothing was written.";
    default:
      return "Image rejected. Nothing was written.";
  }
}

// Records the first failure, then aborts the flash write if one is open.
void fail(const char* msg) {
  if (g_up.begun) {
    Update.abort();
    g_up.begun = false;
  }
  if (!g_up.failed) {
    snprintf(g_up.error, sizeof(g_up.error), "%s", msg);
    Serial.printf("OTA: upload failed: %s (received %u of %u bytes)\n", msg, static_cast<unsigned>(g_up.received),
                  static_cast<unsigned>(g_up.declared));
  }
  g_up.failed = true;
}

bool writeBytes(const uint8_t* p, size_t n) {
  if (n == 0) return true;
  const uint32_t t0 = millis();
  if (Update.write(const_cast<uint8_t*>(p), n) != n) {
    fail("Flash write failed. The old firmware is kept.");
    return false;
  }
  const uint32_t dt = millis() - t0;
  g_up.writeMs += dt;
  if (cfg::kDiagTiming && dt > 500) Serial.printf("OTA: slow write %u ms (%u bytes)\n", static_cast<unsigned>(dt), static_cast<unsigned>(n));
  hooksStore().feedWatchdog();
  return true;
}

// Runs the head checks, then opens the flash write and writes the buffered head. Nothing is written before the checks pass.
bool ensureBegun() {
  if (g_up.begun) return true;
  const ota_check::Reject r = ota_check::checkImage(g_up.batteryV, g_up.head, g_up.headLen, g_up.declared, cfg::kOtaSlotBytes);
  if (r != ota_check::Reject::kNone) {
    fail(rejectText(r));
    return false;
  }
  hooksStore().feedWatchdog();
  const esp_partition_t* next = esp_ota_get_next_update_partition(nullptr);
  g_up.target = next ? next->label : "unknown";
  const uint32_t tBegin = millis();
  const bool began = Update.begin(g_up.declared);
  if (cfg::kDiagTiming) Serial.printf("OTA: Update.begin took %u ms\n", static_cast<unsigned>(millis() - tBegin));
  if (!began) {
    fail("Could not open the update partition. Nothing was written.");
    return false;
  }
  g_up.begun = true;
  return writeBytes(g_up.head, g_up.headLen);
}

void startUpload(WebServer& server) {
  g_up.reset();
  g_up.startMs = millis();
  // Touch before the login check, so an upload that starts from a live page is not refused by inactivity.
  hooksStore().touch();
  if (!hooksStore().loggedIn()) {
    fail("Session ended. Reconnect to the AP and log in again.");
    return;
  }
  g_up.authorised = true;
  // Cooler forced OFF for the whole upload (D-132). The control loop does not run while this request is handled.
  hooksStore().coolerOff();
  if (!server.hasArg("size")) {
    fail("Upload size is missing. Choose the file again.");
    return;
  }
  const long declared = server.arg("size").toInt();
  if (declared <= 0 || static_cast<unsigned long>(declared) > cfg::kOtaSlotBytes) {
    fail("File is empty or larger than the update slot. Nothing was written.");
    return;
  }
  g_up.declared = static_cast<size_t>(declared);
  g_up.batteryV = hooksStore().batteryV();
  Serial.printf("OTA: upload start, declared %u bytes, 12 V %.2f\n", static_cast<unsigned>(g_up.declared),
                static_cast<double>(g_up.batteryV));
  if (!(g_up.batteryV >= cfg::kOtaMinBatteryV)) {
    fail(rejectText(ota_check::Reject::kBatteryLow));
  }
}

void writeChunk(const uint8_t* p, size_t n) {
  if (g_up.failed) return;
  g_up.received += n;
  if (g_up.received > g_up.declared) {
    fail("File is larger than the size the browser declared. Nothing was booted.");
    return;
  }
  if (!g_up.begun) {
    const size_t room = cfg::kOtaImageHeadBytes - g_up.headLen;
    const size_t take = n < room ? n : room;
    memcpy(g_up.head + g_up.headLen, p, take);
    g_up.headLen += take;
    p += take;
    n -= take;
    if (g_up.headLen < cfg::kOtaImageHeadBytes) return;
    if (!ensureBegun()) return;
  }
  writeBytes(p, n);
}

void finishUpload() {
  if (g_up.failed) return;
  if (!ensureBegun()) return;
  if (g_up.received != g_up.declared) {
    fail("Upload was incomplete. Nothing was booted.");
    return;
  }
  // Update.end checks the image and sets the next boot partition. A failed end leaves the old firmware active.
  const uint32_t tEnd = millis();
  const bool ok = Update.end(false);
  if (cfg::kDiagTiming) {
    Serial.printf("OTA: Update.end took %u ms\n", static_cast<unsigned>(millis() - tEnd));
    Serial.printf("OTA: upload total %u ms, of which Update.write %u ms\n", static_cast<unsigned>(millis() - g_up.startMs),
                  static_cast<unsigned>(g_up.writeMs));
  }
  g_up.begun = false;
  if (!ok) {
    fail("Image verification failed. The old firmware is kept.");
    return;
  }
  g_up.installed = true;
  g_rtcUpdateMagic = kUpdateBootMagic;
  Serial.printf("OTA: installed %u bytes to %s, rebooting in %u ms\n", static_cast<unsigned>(g_up.received), g_up.target,
                static_cast<unsigned>(cfg::kOtaRebootDelayMs + cfg::kOtaRebootMarginMs));
}

void onUploadChunk(WebServer& server) {
  HTTPUpload& u = server.upload();
  switch (u.status) {
    case UPLOAD_FILE_START:
      startUpload(server);
      break;
    case UPLOAD_FILE_WRITE:
      writeChunk(u.buf, u.currentSize);
      break;
    case UPLOAD_FILE_END:
      finishUpload();
      break;
    case UPLOAD_FILE_ABORTED:
      fail("Upload was cancelled or interrupted. Nothing was booted.");
      break;
    default:
      break;
  }
}

// Success page with a countdown to the reboot. what names the firmware the cooler boots into.
void sendCountdownPage(WebServer& server, const char* title, const char* heading, const char* what) {
  const unsigned secs = static_cast<unsigned>(cfg::kOtaRebootDelayMs / 1000);
  snprintf(g_resultHtml, sizeof(g_resultHtml),
           "<!doctype html><html><head><meta charset='utf-8'><meta name='viewport' content='width=device-width,initial-scale=1'>"
           "<title>%s</title><style>body{font-family:sans-serif;background:#1a1a1a;margin:0;padding:10px;}"
           ".c{max-width:500px;margin:0 auto;background:#fff;border-radius:6px;overflow:hidden;}"
           "h1{background:#1fa3ec;color:#fff;padding:8px 14px;margin:0;font-size:1.1em;font-weight:bold;}"
           ".bdy{padding:10px 14px;color:#555;}</style></head><body><div class='c'><h1>%s</h1>"
           "<div class='bdy'><p>The cooler reboots into the %s in <b id='s'>%u</b> seconds.</p>"
           "<p>After the reboot, wait about 30 seconds, then press the AP button and log in again.</p></div></div>"
           "<script>var s=%u;setInterval(function(){if(s>0){s--;document.getElementById('s').textContent=s;}},1000);</script>"
           "</body></html>",
           title, heading, what, secs, secs);
  server.send(200, "text/html", g_resultHtml);
}

void sendRollbackError(WebServer& server, int code, const char* msg) {
  snprintf(g_resultHtml, sizeof(g_resultHtml),
           "<!doctype html><html><body style='font-family:sans-serif'><h2>Rollback not done</h2><p>%s</p>"
           "<p><a href='/maintenance'>Back to Maintenance</a></p></body></html>",
           msg);
  server.send(code, "text/html", g_resultHtml);
}

void onUploadDone(WebServer& server) {
  if (!g_up.authorised) {
    server.send(403, "text/plain", "Session ended. Reconnect to the AP and log in again.");
    return;
  }
  if (g_up.failed || !g_up.installed) {
    snprintf(g_resultHtml, sizeof(g_resultHtml),
             "<!doctype html><html><body style='font-family:sans-serif'><h2>Update not installed</h2><p>%s</p>"
             "<p><a href='/maintenance'>Back to Maintenance</a></p></body></html>",
             g_up.error[0] ? g_up.error : "Upload failed. Nothing was written.");
    server.send(400, "text/html", g_resultHtml);
    return;
  }
  server.sendHeader("Connection", "close");
  sendCountdownPage(server, "Cooler Update", "Update installed", "new firmware");
  hooksStore().scheduleReboot(cfg::kOtaRebootDelayMs + cfg::kOtaRebootMarginMs);
}

const char* labelOf(const esp_partition_t* p) { return p ? p->label : "unknown"; }

// Install records per slot ("hash|stamp", empty when the slot has none), set by main at boot.
char g_record[2][cfg::kBuildIdCap + 1] = {};

// "OTA" when the slot's record equals the build ID of the image in it; otherwise "USB".
const char* installedMethod(int slot, const char* buildId) {
  if (slot < 0 || slot > 1) return "USB";
  return ota_check::recordMatches(g_record[slot], buildId) ? "OTA" : "USB";
}

// The standby slot is a rollback target when it holds any valid image, including one without build info.
bool hasRollbackTarget() {
  const build_info::SlotState s = build_info::otherSlot().state;
  return s == build_info::SlotState::kKnown || s == build_info::SlotState::kNoMarker;
}

// 12 V reading as JavaScript: a number, or null when not valid.
void formatBatteryJs(char* out, size_t cap) {
  const float volts = hooksStore().batteryV();
  if (isnan(volts)) {
    snprintf(out, cap, "null");
  } else {
    snprintf(out, cap, "%.2f", static_cast<double>(volts));
  }
}

void formatOtherRow(const build_info::SlotInfo& s, char* out, size_t cap) {
  switch (s.state) {
    case build_info::SlotState::kKnown: {
      char id[cfg::kBuildIdCap + 1];
      snprintf(id, sizeof(id), "%s|%s", s.marker.hash, s.marker.stamp);
      snprintf(out, cap, "<tr><td>%s (Standby)</td><td>%s</td><td>%s</td><td>%s</td><td>%s</td></tr>", s.label,
               s.marker.version, s.marker.hash, s.marker.stamp,
               installedMethod(build_info::otaSlotIndex(s.label), id));
      break;
    }
    case build_info::SlotState::kNoMarker:
      snprintf(out, cap, "<tr><td>%s (Standby)</td><td colspan='4'>image without build info</td></tr>", s.label);
      break;
    case build_info::SlotState::kNoImage:
      snprintf(out, cap, "<tr><td>%s (Standby)</td><td colspan='4'>no valid image</td></tr>", s.label);
      break;
  }
}

// Info block: one row per slot. Installed is OTA only when that slot's record matches the image in it.
void formatInfo(char* out, size_t cap) {
  char runId[cfg::kBuildIdCap + 1];
  build_info::formatBuildId(runId, sizeof(runId));
  const esp_partition_t* running = esp_ota_get_running_partition();
  char runRow[200];
  snprintf(runRow, sizeof(runRow), "<tr><td>%s (running)</td><td>%s</td><td>%s</td><td>%s</td><td>%s</td></tr>",
           labelOf(running), cfg::kFwVersion, build_info::gitHash(), build_info::buildStamp(),
           installedMethod(build_info::otaSlotIndex(labelOf(running)), runId));
  char otherRow[200];
  formatOtherRow(build_info::otherSlot(), otherRow, sizeof(otherRow));
  snprintf(out, cap,
           "<table><tr><th>Slot</th><th>Version</th><th>Git</th><th>Built</th><th>Installed</th></tr>%s%s</table>",
           runRow, otherRow);
}

void sendMaintenance(WebServer& server) {
  char battJs[12];
  formatBatteryJs(battJs, sizeof(battJs));
  char infoHtml[768];
  formatInfo(infoHtml, sizeof(infoHtml));
  const unsigned slot = static_cast<unsigned>(cfg::kOtaSlotBytes);
  const unsigned hasTarget = hasRollbackTarget() ? 1u : 0u;
  if (snprintf(g_maintenanceHtml, sizeof(g_maintenanceHtml), kMaintenanceTemplate, infoHtml, slot, battJs,
               static_cast<double>(cfg::kOtaMinBatteryV), hasTarget) >= static_cast<int>(sizeof(g_maintenanceHtml))) {
    server.send(500, "text/plain", "maintenance buffer too small");
    return;
  }
  server.sendHeader("Connection", "close");
  server.send(200, "text/html", g_maintenanceHtml);
}

// Confirm page: the Standby image details, then the Roll back button (enabled only with a target and enough 12 V).
void sendRollbackConfirm(WebServer& server) {
  char table[512];
  if (hasRollbackTarget()) {
    char row[320];
    formatOtherRow(build_info::otherSlot(), row, sizeof(row));
    snprintf(table, sizeof(table),
             "<table><tr><th>Slot</th><th>Version</th><th>Git</th><th>Built</th><th>Installed</th></tr>%s</table>",
             row);
  } else {
    snprintf(table, sizeof(table), "<p>No rollback target: the Standby slot has no valid image.</p>");
  }
  char battJs[12];
  formatBatteryJs(battJs, sizeof(battJs));
  if (snprintf(g_rollbackHtml, sizeof(g_rollbackHtml), kRollbackTemplate, table, battJs,
               static_cast<double>(cfg::kOtaMinBatteryV), hasRollbackTarget() ? 1u : 0u) >=
      static_cast<int>(sizeof(g_rollbackHtml))) {
    server.send(500, "text/plain", "rollback buffer too small");
    return;
  }
  server.sendHeader("Connection", "close");
  server.send(200, "text/html", g_rollbackHtml);
}

// Selects the Standby slot as the boot image, then reboots. No image is rewritten and no settings change.
void doRollback(WebServer& server) {
  hooksStore().touch();
  if (!hooksStore().loggedIn()) {
    server.send(403, "text/plain", "Session ended. Reconnect to the AP and log in again.");
    return;
  }
  if (!hasRollbackTarget()) {
    sendRollbackError(server, 400, "There is no rollback target. Nothing was changed.");
    return;
  }
  if (!(hooksStore().batteryV() >= cfg::kOtaMinBatteryV)) {
    sendRollbackError(server, 400, "The 12 V supply is below the minimum. Charge the battery and try again. Nothing was changed.");
    return;
  }
  const esp_partition_t* target =
      esp_partition_find_first(ESP_PARTITION_TYPE_APP, ESP_PARTITION_SUBTYPE_ANY, build_info::otherSlot().label);
  if (target == nullptr || esp_ota_set_boot_partition(target) != ESP_OK) {
    Serial.println("Rollback: could not set the boot partition; nothing changed");
    sendRollbackError(server, 500, "The Standby image could not be selected. Nothing was changed.");
    return;
  }
  // Same as an upload: the cooler stays off while the device reboots (D-132).
  hooksStore().coolerOff();
  const unsigned rebootMs = cfg::kOtaRebootDelayMs + cfg::kOtaRebootMarginMs;
  Serial.printf("Rollback: boot set to %s, rebooting in %u ms\n", target->label, rebootMs);
  server.sendHeader("Connection", "close");
  sendCountdownPage(server, "Cooler Rollback", "Rollback started", "Standby firmware");
  hooksStore().scheduleReboot(rebootMs);
}

}  // namespace

void attach(WebServer& server, const Hooks& hooks) {
  hooksStore() = hooks;
  server.on("/maintenance", HTTP_GET, [&server] {
    if (hooksStore().gate()) sendMaintenance(server);
  });
  server.on("/ota/rollback", HTTP_GET, [&server] {
    if (hooksStore().gate()) sendRollbackConfirm(server);
  });
  server.on("/ota/rollback/do", HTTP_POST, [&server] { doRollback(server); });
  // Sent when the file picker is clicked, so an idle Maintenance page does not expire before Update.
  server.on("/ota/keepalive", HTTP_GET, [&server] {
    hooksStore().touch();
    if (hooksStore().loggedIn()) {
      server.send(200, "text/plain", "ok");
    } else {
      server.send(403, "text/plain", "Session ended. Reconnect to the AP and log in again.");
    }
  });
  server.on(
      "/ota/upload", HTTP_POST, [&server] { onUploadDone(server); }, [&server] { onUploadChunk(server); });
}

void noteBootAfterUpdate() {
  g_bootAfterUpdate = g_rtcUpdateMagic == kUpdateBootMagic;
  g_rtcUpdateMagic = 0;
  if (g_bootAfterUpdate) Serial.println("OTA: boot after firmware update");
}

bool bootAfterUpdate() { return g_bootAfterUpdate; }

void setInstallRecords(const char* app0, const char* app1) {
  snprintf(g_record[0], sizeof(g_record[0]), "%s", app0 ? app0 : "");
  snprintf(g_record[1], sizeof(g_record[1]), "%s", app1 ? app1 : "");
}

}  // namespace ota_portal

