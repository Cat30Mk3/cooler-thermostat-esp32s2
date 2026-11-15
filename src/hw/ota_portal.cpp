#include "ota_portal.h"

#include <stdio.h>

#include "config.h"

namespace ota_portal {

namespace {

// %u is the update slot size in bytes, from config.h.
constexpr char kMaintenanceTemplate[] = R"HTML(<!doctype html><html><head><meta charset='utf-8'><meta name='viewport' content='width=device-width,initial-scale=1'><title>Cooler Maintenance</title><style>body{font-family:sans-serif;background:#1a1a1a;margin:0;padding:10px;}.c{max-width:500px;margin:0 auto;background:#fff;border-radius:6px;overflow:hidden;}h1{background:#1fa3ec;color:#fff;padding:8px 14px;margin:0;font-size:1.1em;font-weight:bold;}.bdy{padding:10px 14px;}p{color:#555;font-size:.9em;}input[type=file]{width:100%%;box-sizing:border-box;margin:8px 0;}.btn{display:block;width:100%%;padding:11px;border:0;border-radius:4px;font-size:1em;font-family:inherit;cursor:pointer;margin:5px 0;color:#fff;text-align:center;text-decoration:none;box-sizing:border-box;}.bn{background:#1fa3ec;}.bk{background:#888;}.msg{border:1px solid #ccc;padding:8px;border-radius:4px;margin:6px 0;color:#555;font-size:.9em;background:#f5f5f5;}.ok{background:#e8f5e9;border-color:#2e7d32;}.bad{background:#ffebee;border-color:#c62828;}</style></head><body><div class='c'><h1>Cooler Maintenance</h1><div class='bdy'>
<p>Firmware update. Choose the firmware file (.bin) first. Cancel returns to Menu without changes.</p>
<input type='file' id='f' accept='.bin,application/octet-stream'>
<div class='msg' id='m'>No file chosen.</div>
<button type='button' class='btn bk' onclick='location.href="/menu"'>Menu</button>
</div></div>
<script>
var SLOT=%u;
var f=document.getElementById('f'),m=document.getElementById('m');
function show(t,ok){m.textContent=t;m.className='msg '+(ok?'ok':'bad');}
f.addEventListener('change',async function(){
  var file=f.files[0];
  if(!file){show('No file chosen.',false);return;}
  if(file.size<24){show('File is too small to be a firmware image.',false);return;}
  if(file.size>SLOT){show('File is larger than the update slot ('+SLOT+' bytes).',false);return;}
  var head=new Uint8Array(await file.slice(0,1024).arrayBuffer());
  if(head[0]!==0xE9){show('Not an ESP32 firmware image (.bin).',false);return;}
  var chip=head[12]|(head[13]<<8);
  if(chip!==2){show('This image is for a different chip (ID '+chip+'). The ESP32-S2 needs ID 2.',false);return;}
  show('File looks like an ESP32-S2 image: '+file.name+'. The device checks it again before any write.',true);
});
</script>
</body></html>)HTML";

// Built once per request into static storage, not on the stack (the loop task stack is small).
char g_maintenanceHtml[3072];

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

void attach(WebServer& server, std::function<bool()> gate) {
  server.on("/maintenance", HTTP_GET, [&server, gate] {
    if (gate()) sendMaintenance(server);
  });
}

}  // namespace ota_portal
