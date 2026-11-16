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
</div></div>
<script>
var SLOT=%u;
var BATT=%s;
var MINV=%.1f;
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

// Built once per request into static storage, not on the stack (the loop task stack is small).
char g_maintenanceHtml[6144];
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
  const unsigned secs = static_cast<unsigned>(cfg::kOtaRebootDelayMs / 1000);
  snprintf(g_resultHtml, sizeof(g_resultHtml),
           "<!doctype html><html><head><meta charset='utf-8'><meta name='viewport' content='width=device-width,initial-scale=1'>"
           "<title>Cooler Update</title><style>body{font-family:sans-serif;background:#1a1a1a;margin:0;padding:10px;}"
           ".c{max-width:500px;margin:0 auto;background:#fff;border-radius:6px;overflow:hidden;}"
           "h1{background:#1fa3ec;color:#fff;padding:8px 14px;margin:0;font-size:1.1em;font-weight:bold;}"
           ".bdy{padding:10px 14px;color:#555;}</style></head><body><div class='c'><h1>Update installed</h1>"
           "<div class='bdy'><p>The cooler reboots into the new firmware in <b id='s'>%u</b> seconds.</p>"
           "<p>After the reboot, wait about 30 seconds, then press the AP button and log in again.</p></div></div>"
           "<script>var s=%u;setInterval(function(){if(s>0){s--;document.getElementById('s').textContent=s;}},1000);</script>"
           "</body></html>",
           secs, secs);
  server.send(200, "text/html", g_resultHtml);
  hooksStore().scheduleReboot(cfg::kOtaRebootDelayMs + cfg::kOtaRebootMarginMs);
}

const char* labelOf(const esp_partition_t* p) { return p ? p->label : "unknown"; }

// Last OTA install, as "hash|stamp" from NVS (set by main at boot). Empty when there is no record.
char g_lastOtaBuild[cfg::kBuildIdCap + 1] = "";

// "OTA" only when the record matches the running build; otherwise "USB" (also when there is no record).
const char* lastMethod() {
  char running[cfg::kBuildIdCap + 1];
  if (g_lastOtaBuild[0] != '\0' && build_info::formatBuildId(running, sizeof(running)) &&
      strcmp(running, g_lastOtaBuild) == 0) {
    return "OTA";
  }
  return "USB";
}

void formatOtherRow(const build_info::SlotInfo& s, char* out, size_t cap) {
  switch (s.state) {
    case build_info::SlotState::kKnown:
      snprintf(out, cap, "<tr><td>%s (Standby)</td><td>%s</td><td>%s</td><td>%s</td></tr>", s.label,
               s.marker.version, s.marker.hash, s.marker.stamp);
      break;
    case build_info::SlotState::kNoMarker:
      snprintf(out, cap, "<tr><td>%s (Standby)</td><td colspan='3'>image without build info</td></tr>", s.label);
      break;
    case build_info::SlotState::kNoImage:
      snprintf(out, cap, "<tr><td>%s (Standby)</td><td colspan='3'>no valid image</td></tr>", s.label);
      break;
  }
}

// Info block: a table of the running and other slot, then the method used for the last install.
void formatInfo(char* out, size_t cap) {
  char runRow[160];
  char otherRow[160];
  snprintf(runRow, sizeof(runRow), "<tr><td>%s (running)</td><td>%s</td><td>%s</td><td>%s</td></tr>",
           labelOf(esp_ota_get_running_partition()), cfg::kFwVersion, build_info::gitHash(),
           build_info::buildStamp());
  formatOtherRow(build_info::otherSlot(), otherRow, sizeof(otherRow));
  snprintf(out, cap,
           "<table><tr><th>Slot</th><th>Version</th><th>Git</th><th>Built</th></tr>%s%s</table>"
           "Last update: %s.",
           runRow, otherRow, lastMethod());
}

void sendMaintenance(WebServer& server) {
  const float volts = hooksStore().batteryV();
  char battJs[12];
  if (isnan(volts)) {
    snprintf(battJs, sizeof(battJs), "null");
  } else {
    snprintf(battJs, sizeof(battJs), "%.2f", static_cast<double>(volts));
  }
  char infoHtml[640];
  formatInfo(infoHtml, sizeof(infoHtml));
  const unsigned slot = static_cast<unsigned>(cfg::kOtaSlotBytes);
  if (snprintf(g_maintenanceHtml, sizeof(g_maintenanceHtml), kMaintenanceTemplate, infoHtml, slot, battJs,
               static_cast<double>(cfg::kOtaMinBatteryV)) >= static_cast<int>(sizeof(g_maintenanceHtml))) {
    server.send(500, "text/plain", "maintenance buffer too small");
    return;
  }
  server.sendHeader("Connection", "close");
  server.send(200, "text/html", g_maintenanceHtml);
}

}  // namespace

void attach(WebServer& server, const Hooks& hooks) {
  hooksStore() = hooks;
  server.on("/maintenance", HTTP_GET, [&server] {
    if (hooksStore().gate()) sendMaintenance(server);
  });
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

void setLastOtaBuild(const char* buildId) {
  snprintf(g_lastOtaBuild, sizeof(g_lastOtaBuild), "%s", buildId ? buildId : "");
}

}  // namespace ota_portal

