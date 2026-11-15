#include "ota_portal.h"

#include <Update.h>
#include <stdio.h>
#include <string.h>

#include "config.h"
#include "ota_check.h"

namespace ota_portal {

namespace {

// %u is the update slot size in bytes, from config.h.
constexpr char kMaintenanceTemplate[] = R"HTML(<!doctype html><html><head><meta charset='utf-8'><meta name='viewport' content='width=device-width,initial-scale=1'><title>Cooler Maintenance</title><style>body{font-family:sans-serif;background:#1a1a1a;margin:0;padding:10px;}.c{max-width:500px;margin:0 auto;background:#fff;border-radius:6px;overflow:hidden;}h1{background:#1fa3ec;color:#fff;padding:8px 14px;margin:0;font-size:1.1em;font-weight:bold;}.bdy{padding:10px 14px;}p{color:#555;font-size:.9em;}input[type=file]{width:100%%;box-sizing:border-box;margin:8px 0;}.btn{display:block;width:100%%;padding:11px;border:0;border-radius:4px;font-size:1em;font-family:inherit;cursor:pointer;margin:5px 0;color:#fff;text-align:center;text-decoration:none;box-sizing:border-box;}.bn{background:#1fa3ec;}.bk{background:#888;}.msg{border:1px solid #ccc;padding:8px;border-radius:4px;margin:6px 0;color:#555;font-size:.9em;background:#f5f5f5;}.ok{background:#e8f5e9;border-color:#2e7d32;}.bad{background:#ffebee;border-color:#c62828;}</style></head><body><div class='c'><h1>Cooler Maintenance</h1><div class='bdy'>
<p>Firmware update. Choose the firmware file (.bin) first. Update is enabled only when the file passes the checks. Cancel clears the choice and stays on this page. Menu leaves without changes.</p>
<form id='fm' method='POST' action='/ota/upload' enctype='multipart/form-data'>
<input type='file' id='f' name='firmware' accept='.bin,application/octet-stream'>
<div class='msg' id='m'>No file chosen.</div>
<button type='submit' class='btn bn' id='u' disabled>Update</button>
<button type='button' class='btn bk' onclick='location.href="/maintenance"'>Cancel</button>
<button type='button' class='btn bk' onclick='location.href="/menu"'>Menu</button>
</form>
</div></div>
<script>
var SLOT=%u;
var f=document.getElementById('f'),m=document.getElementById('m'),u=document.getElementById('u'),fm=document.getElementById('fm');
var ok=false;
function show(t,good){m.textContent=t;m.className='msg '+(good?'ok':'bad');}
function setOk(v,t){ok=v;u.disabled=!v;show(t,v);}
f.addEventListener('change',async function(){
  var file=f.files[0];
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
char g_maintenanceHtml[4096];
char g_resultHtml[768];

Hooks g_hooks;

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
    error[0] = '\0';
  }
};
Session g_up;

const char* rejectText(ota_check::Reject r) {
  switch (r) {
    case ota_check::Reject::kBatteryLow:
      return "The 12 V supply is below 12.5 V. Charge the battery and try again. Nothing was written.";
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
  if (!g_up.failed) snprintf(g_up.error, sizeof(g_up.error), "%s", msg);
  g_up.failed = true;
}

bool writeBytes(const uint8_t* p, size_t n) {
  if (n == 0) return true;
  if (Update.write(const_cast<uint8_t*>(p), n) != n) {
    fail("Flash write failed. The old firmware is kept.");
    return false;
  }
  g_hooks.feedWatchdog();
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
  g_hooks.feedWatchdog();
  if (!Update.begin(g_up.declared)) {
    fail("Could not open the update partition. Nothing was written.");
    return false;
  }
  g_up.begun = true;
  return writeBytes(g_up.head, g_up.headLen);
}

void startUpload(WebServer& server) {
  g_up.reset();
  if (!g_hooks.loggedIn()) {
    fail("Session ended. Reconnect to the AP and log in again.");
    return;
  }
  g_up.authorised = true;
  // Cooler forced OFF for the whole upload (D-132). The control loop does not run while this request is handled.
  g_hooks.coolerOff();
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
  g_up.batteryV = g_hooks.batteryV();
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
  const bool ok = Update.end(false);
  g_up.begun = false;
  if (!ok) {
    fail("Image verification failed. The old firmware is kept.");
    return;
  }
  g_up.installed = true;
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
  server.send(200, "text/html",
              "<!doctype html><html><body style='font-family:sans-serif'><h2>Update installed</h2>"
              "<p>The cooler reboots into the new firmware in a few seconds. Reconnect to the AP after the reboot.</p>"
              "</body></html>");
  g_hooks.scheduleReboot();
}

void sendMaintenance(WebServer& server) {
  if (snprintf(g_maintenanceHtml, sizeof(g_maintenanceHtml), kMaintenanceTemplate,
               static_cast<unsigned>(cfg::kOtaSlotBytes)) >= static_cast<int>(sizeof(g_maintenanceHtml))) {
    server.send(500, "text/plain", "maintenance buffer too small");
    return;
  }
  server.sendHeader("Connection", "close");
  server.send(200, "text/html", g_maintenanceHtml);
}

}  // namespace

void attach(WebServer& server, const Hooks& hooks) {
  g_hooks = hooks;
  server.on("/maintenance", HTTP_GET, [&server] {
    if (g_hooks.gate()) sendMaintenance(server);
  });
  server.on(
      "/ota/upload", HTTP_POST, [&server] { onUploadDone(server); }, [&server] { onUploadChunk(server); });
}

}  // namespace ota_portal

