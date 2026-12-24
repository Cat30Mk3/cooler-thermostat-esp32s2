#include "web_portal.h"

#include <Arduino.h>
#include <WiFi.h>
#include <math.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <limits>

#include "board_io.h"
#include "clock_set.h"
#include "config.h"
#include "energy.h"
#include "faults.h"
#include "gauge_scale.h"
#include "log_export.h"
#include "local_time.h"
#include "ota_portal.h"
#include "secrets.h"
#include "settings.h"
#include "timezone.h"

namespace web_portal {

namespace {

// Design 11 alarm code for the boot warning. It is web-only and has no LED code (D-59).
constexpr uint8_t kBootWarningCode = 11;

// Absolute URL so the redirect works whatever host name the probe used.
constexpr char kCaptiveLandingUrl[] = "http://192.168.4.1/main";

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

// Menu page. %s is the exit button block, built by Portal::menuPage() from the pending change count.
constexpr char kMenuTemplate[] = R"HTML(<!doctype html><html><head><meta charset='utf-8'><meta name='viewport' content='width=device-width,initial-scale=1'><title>Cooler Menu</title><style>body{font-family:sans-serif;background:#1a1a1a;margin:0;padding:10px;}.c{max-width:500px;margin:0 auto;background:#fff;border-radius:6px;overflow:hidden;}h1{background:#1fa3ec;color:#fff;padding:8px 14px;margin:0;font-size:1.1em;font-weight:bold;}.bdy{padding:10px 14px;}.btn{display:block;width:100%%;padding:11px;border:0;border-radius:4px;font-size:1em;font-family:inherit;cursor:pointer;margin:5px 0;color:#fff;text-align:center;text-decoration:none;box-sizing:border-box;}.bn{background:#1fa3ec;}.bk{background:#888;}.bg{background:#2e7d32;}.bo{background:#e65100;}.btn:disabled{background:#cfcfcf;color:#777;cursor:not-allowed;}</style></head><body><div class='c'><h1>Cooler Menu</h1><div class='bdy'>
<button type='button' class='btn bn' onclick='location.href="/main"'>Main</button>
<button type='button' class='btn bn' onclick='location.href="/temp"'>Temperature</button>
<button type='button' class='btn bn' onclick='location.href="/clock"'>Clock</button>
<button type='button' class='btn bn' onclick='location.href="/energy"'>Energy</button>
<button type='button' class='btn bn' onclick='location.href="/trend"'>Trend</button>
<button type='button' class='btn bn' onclick='location.href="/system"'>System</button>
<button type='button' class='btn bn' onclick='location.href="/maintenance"'>Maintenance</button>
<button type='button' class='btn bn' onclick='location.href="/about"'>About</button>
%s
</div></div></body></html>)HTML";

// About page. %s fields: project name, firmware version, project link (raw HTML).
constexpr char kAboutTemplate[] = R"HTML(<!doctype html><html><head><meta charset='utf-8'><meta name='viewport' content='width=device-width,initial-scale=1'><title>Cooler About</title><style>body{font-family:sans-serif;background:#1a1a1a;margin:0;padding:10px;}.c{max-width:500px;margin:0 auto;background:#fff;border-radius:6px;overflow:hidden;}h1{background:#1fa3ec;color:#fff;padding:8px 14px;margin:0;font-size:1.1em;font-weight:bold;}.bdy{padding:10px 14px;}table{width:100%%;border-collapse:collapse;font-size:.9em;}td{padding:5px 4px;border-bottom:1px solid #eee;vertical-align:top;}td:first-child{font-weight:bold;color:#555;width:40%%;}a{word-break:break-all;}.btn{display:block;width:100%%;padding:11px;border:0;border-radius:4px;font-size:1em;font-family:inherit;cursor:pointer;margin:5px 0;color:#fff;text-align:center;text-decoration:none;box-sizing:border-box;}.bn{background:#1fa3ec;}.bk{background:#888;}</style></head><body><div class='c'><h1>Cooler About</h1><div class='bdy'>
<table>
<tr><td>Project</td><td>%s</td></tr>
<tr><td>Firmware version</td><td>%s</td></tr>
<tr><td>Project link</td><td>%s</td></tr>
</table>
<button type='button' class='btn bk' onclick='location.href="/menu"'>Menu</button>
</div></div></body></html>)HTML";

// Previous main page (text table only), kept unused. Route it back in place of kMainPage to
// revert the enhancement 002 gauge page.
constexpr char kMainPageLegacy[] = R"HTML(<!doctype html><html><head><meta charset='utf-8'><meta name='viewport' content='width=device-width,initial-scale=1'><title>Cooler Main</title><style>body{font-family:sans-serif;background:#1a1a1a;margin:0;padding:10px;}.c{max-width:500px;margin:0 auto;background:#fff;border-radius:6px;overflow:hidden;}h1{background:#1fa3ec;color:#fff;padding:8px 14px;margin:0;font-size:1.1em;font-weight:bold;}h2{color:#333;margin:14px 14px 4px;font-size:.95em;border-bottom:1px solid #ddd;padding-bottom:4px;}.bdy{padding:10px 14px;}table{width:100%;border-collapse:collapse;font-size:.9em;}td{padding:5px 4px;border-bottom:1px solid #eee;}td:first-child{font-weight:bold;color:#555;width:44%;}.btn{display:block;width:100%;padding:11px;border:0;border-radius:4px;font-size:1em;font-family:inherit;cursor:pointer;margin:5px 0;color:#fff;text-align:center;text-decoration:none;box-sizing:border-box;}.bn{background:#1fa3ec;}.bk{background:#888;}.bg{background:#2e7d32;}.msg{background:#fff3cd;border:1px solid #ffc107;padding:8px;border-radius:4px;margin:6px 0;color:#555;font-size:.9em;}</style></head><body><div class='c'><h1>Cooler Main</h1><div class='bdy'>
<table>
<tr><td>Clock</td><td id="ck">--</td></tr>
<tr><td>Temperature</td><td id="t">--</td></tr>
<tr><td>12 V</td><td id="v">--</td></tr>
<tr><td>Current</td><td id="a">--</td></tr>
<tr><td>Power</td><td id="p">--</td></tr>
<tr><td>Cooling</td><td id="c">--</td></tr>
<tr><td>Mode</td><td id="m">--</td></tr>
</table>
<h2 id="s">No Alarm</h2>
<ul id="al"></ul>
<button type='button' class='btn bk' onclick='location.href="/menu"'>Menu</button>
</div></div>
<script>
function f(v,d,u){return v===null?'--':v.toFixed(d)+u;}
async function poll(){
  try{
    const r=await fetch('/status',{cache:'no-store'});
    if(!r.ok){document.getElementById('s').textContent='Session ended. Reconnect to the AP.';return;}
    const s=await r.json();
    document.getElementById('t').textContent=f(s.temp,2,' C');
    document.getElementById('ck').textContent=s.clock||'--';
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

constexpr char kSystemPage[] = R"HTML(<!doctype html><html><head><meta charset='utf-8'><meta name='viewport' content='width=device-width,initial-scale=1'><title>Cooler System</title><style>body{font-family:sans-serif;background:#1a1a1a;margin:0;padding:10px;}.c{max-width:500px;margin:0 auto;background:#fff;border-radius:6px;overflow:hidden;}h1{background:#1fa3ec;color:#fff;padding:8px 14px;margin:0;font-size:1.1em;font-weight:bold;}.bdy{padding:10px 14px;}table{width:100%;border-collapse:collapse;font-size:.9em;}td{padding:5px 4px;border-bottom:1px solid #eee;}td:first-child{font-weight:bold;color:#555;width:44%;}.btn{display:block;width:100%;padding:11px;border:0;border-radius:4px;font-size:1em;font-family:inherit;cursor:pointer;margin:5px 0;color:#fff;text-align:center;text-decoration:none;box-sizing:border-box;}.bn{background:#1fa3ec;}.bk{background:#888;}.br{background:#b00020;}input{width:100%;box-sizing:border-box;padding:6px;border:1px solid #ccc;border-radius:4px;font-size:.95em;}.msg{background:#fff3cd;border:1px solid #ffc107;padding:8px;border-radius:4px;margin:6px 0;color:#555;font-size:.9em;}.ok{background:#e8f5e9;border-color:#66bb6a;}</style></head><body><div class='c'><h1>Cooler System</h1><div class='bdy'>
<table>
<tr><td>Health</td><td id="g">--</td></tr>
</table>
<table>
<tr><td>lvcCut (V)</td><td><input id="lvcCut" inputmode="decimal" style='width:7em;' onchange="fix1(this)"></td></tr>
<tr><td>lvcRestore (V)</td><td><input id="lvcRestore" inputmode="decimal" style='width:7em;' onchange="fix1(this)"></td></tr>
<tr><td>AP timeout (min)</td><td><input id="apTimeoutMin" inputmode="numeric" style='width:7em;'></td></tr>
</table>
<div class='msg' id='m' style='display:none;'></div>
<button type='button' class='btn bn' onclick='apply()'>Apply</button>
<button type='button' class='btn br' onclick='location.href="/reboot/confirm"'>Reboot</button>
<button type='button' class='btn br' onclick='location.href="/factory"'>Factory reset</button>
<button type='button' class='btn bk' onclick='location.href="/menu"'>Menu</button>
</div></div>
<script>
const K=['lvcCut','lvcRestore','apTimeoutMin'];
function show(t,ok){const m=document.getElementById('m');m.textContent=t;m.className='msg'+(ok?' ok':'');m.style.display='block';}
// Rounds a typed battery voltage to 1 decimal. Text that is not a plain number is left for the server to reject.
function fix1(e){const t=e.value.trim();if(t==='')return;const x=Number(t);if(isFinite(x))e.value=(Math.round(x*10)/10).toFixed(1);}
async function load(){
  try{const r=await fetch('/settings',{cache:'no-store'});
    if(!r.ok){show('Session ended. Reconnect to the AP.',false);return;}
    const s=await r.json();
    for(const k of K){const v=s[k];document.getElementById(k).value=(typeof v==='number')?(k==='apTimeoutMin'?String(v):v.toFixed(1)):v;}
  }catch(e){show('Cannot reach the controller.',false);}
}
async function apply(){
  const b=new URLSearchParams();
  for(const k of K){const el=document.getElementById(k);if(k!=='apTimeoutMin')fix1(el);b.append(k,el.value);}
  try{const r=await fetch('/system/apply',{method:'POST',body:b});show(await r.text(),r.ok);
  }catch(e){show('Cannot reach the controller.',false);}
}
async function poll(){
  try{
    const r=await fetch('/status',{cache:'no-store'});
    if(!r.ok)return;
    const s=await r.json();
    document.getElementById('g').textContent='GAP='+s.gapMs+' ms (worst gap between watchdog feeds since boot)';
  }catch(e){}
}
    load();poll();setInterval(poll,2000);
</script>
</body></html>)HTML";

constexpr char kExitPage[] = R"HTML(<!doctype html><html><head><meta charset='utf-8'><meta name='viewport' content='width=device-width,initial-scale=1'><title>Cooler Exit</title><style>body{font-family:sans-serif;background:#1a1a1a;margin:0;padding:10px;}.c{max-width:500px;margin:0 auto;background:#fff;border-radius:6px;overflow:hidden;}h1{background:#1fa3ec;color:#fff;padding:8px 14px;margin:0;font-size:1.1em;font-weight:bold;}.bdy{padding:10px 14px;color:#555;}</style></head><body><div class='c'><h1>Cooler Exited</h1><div class='bdy'><p>The web access point is closing. Press the AP button on the controller to log in again.</p></div></div></body></html>)HTML";

constexpr char kExitConfirmPage[] = R"HTML(<!doctype html><html><head><meta charset='utf-8'><meta name='viewport' content='width=device-width,initial-scale=1'><title>Cooler Exit</title><style>body{font-family:sans-serif;background:#1a1a1a;margin:0;padding:10px;}.c{max-width:500px;margin:0 auto;background:#fff;border-radius:6px;overflow:hidden;}h1{background:#1fa3ec;color:#fff;padding:8px 14px;margin:0;font-size:1.1em;font-weight:bold;}.bdy{padding:10px 14px;color:#555;}.btn{display:block;width:100%%;padding:11px;border:0;border-radius:4px;font-size:1em;font-family:inherit;cursor:pointer;margin:5px 0;color:#fff;text-align:center;text-decoration:none;box-sizing:border-box;}.bn{background:#1fa3ec;}.bk{background:#888;}.bg{background:#2e7d32;}.bo{background:#e65100;}</style></head><body><div class='c'><h1>%s</h1><div class='bdy'>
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


constexpr char kTempPage[] = R"HTML(<!doctype html><html><head><meta charset='utf-8'><meta name='viewport' content='width=device-width,initial-scale=1'><title>Cooler Temperature</title><style>body{font-family:sans-serif;background:#1a1a1a;margin:0;padding:10px;}.c{max-width:500px;margin:0 auto;background:#fff;border-radius:6px;overflow:hidden;}h1{background:#1fa3ec;color:#fff;padding:8px 14px;margin:0;font-size:1.1em;font-weight:bold;}.bdy{padding:10px 14px;}table{width:100%;border-collapse:collapse;font-size:.9em;}td{padding:4px;border-bottom:1px solid #eee;}td:first-child{font-weight:bold;color:#555;width:44%;}input,select{width:100%;box-sizing:border-box;padding:6px;border:1px solid #ccc;border-radius:4px;font-size:.95em;}.btn{display:block;width:100%;padding:11px;border:0;border-radius:4px;font-size:1em;font-family:inherit;cursor:pointer;margin:5px 0;color:#fff;text-align:center;text-decoration:none;box-sizing:border-box;}.bn{background:#1fa3ec;}.bk{background:#888;}.msg{background:#fff3cd;border:1px solid #ffc107;padding:8px;border-radius:4px;margin:6px 0;color:#555;font-size:.9em;}.ok{background:#e8f5e9;border-color:#66bb6a;}</style></head><body><div class='c'><h1>Cooler Temperature</h1><div class='bdy'>
<table>
<tr><td>Raw sensor</td><td id="raw">--</td></tr>
<tr><td>Corrected</td><td id="tc">--</td></tr>
</table>
<table>
<tr><td>minSet (C)</td><td><input id="minSet" inputmode="decimal" onchange="fix(this)"></td></tr>
<tr><td>maxSet (C)</td><td><input id="maxSet" inputmode="decimal" onchange="fix(this)"></td></tr>
<tr><td>lowHard (C)</td><td><input id="lowHard" inputmode="decimal" onchange="fix(this)"></td></tr>
<tr><td>highHard (C)</td><td><input id="highHard" inputmode="decimal" onchange="fix(this)"></td></tr>
<tr><td>mode</td><td><select id="mode"><option>AUTO</option><option>MANUAL</option></select></td></tr>
<tr><td>manualOn</td><td><select id="manualOn"><option>OFF</option><option>ON</option></select></td></tr>
<tr><td>tempOffset (C)</td><td><input id="tempOffset" inputmode="decimal" style='width:7em;' onchange="fix(this)"></td></tr>
</table>
<div class='msg' id='m' style='display:none;'></div>
<button type='button' class='btn bn' onclick='apply()'>Apply</button>
<button type='button' class='btn bk' onclick='location.href="/menu"'>Menu</button>
</div></div>
<script>
const K=['minSet','maxSet','lowHard','highHard','mode','manualOn','tempOffset'];
const T=['minSet','maxSet','lowHard','highHard','tempOffset'];
function show(t,ok){const m=document.getElementById('m');m.textContent=t;m.className='msg'+(ok?' ok':'');m.style.display='block';}
// Rounds a typed temperature to 2 decimals. Text that is not a plain number is left for the server to reject.
function fix(e){const t=e.value.trim();if(t==='')return;const x=Number(t);if(isFinite(x))e.value=(Math.round(x*100)/100).toFixed(2);}
async function load(){
  try{const r=await fetch('/settings',{cache:'no-store'});
    if(!r.ok){show('Session ended. Reconnect to the AP.',false);return;}
    const s=await r.json();
    for(const k of K){const v=s[k];document.getElementById(k).value=(T.includes(k)&&typeof v==='number')?v.toFixed(2):v;}
  }catch(e){show('Cannot reach the controller.',false);}
}
async function apply(){
  const b=new URLSearchParams();
  for(const k of T)fix(document.getElementById(k));
  for(const k of K)b.append(k,document.getElementById(k).value);
  try{const r=await fetch('/temp/apply',{method:'POST',body:b});show(await r.text(),r.ok);
  }catch(e){show('Cannot reach the controller.',false);}
}
async function poll(){
  try{const r=await fetch('/status',{cache:'no-store'});if(!r.ok)return;const s=await r.json();
    document.getElementById('raw').textContent=s.raw===null?'--':s.raw.toFixed(2)+' C';
    document.getElementById('tc').textContent=s.temp===null?'--':s.temp.toFixed(2)+' C';
  }catch(e){}
}
load();poll();setInterval(poll,2000);
</script>
</body></html>)HTML";

// Clock page template (design 10.1). %s is the JS list of zone labels, built from the zone table.
constexpr char kClockTemplate[] = R"HTML(<!doctype html><html><head><meta charset='utf-8'><meta name='viewport' content='width=device-width,initial-scale=1'><title>Cooler Clock</title><style>body{font-family:sans-serif;background:#1a1a1a;margin:0;padding:10px;}.c{max-width:500px;margin:0 auto;background:#fff;border-radius:6px;overflow:hidden;}h1{background:#1fa3ec;color:#fff;padding:8px 14px;margin:0;font-size:1.1em;font-weight:bold;}.bdy{padding:10px 14px;}table{width:100%%;border-collapse:collapse;font-size:.9em;}td{padding:4px;border-bottom:1px solid #eee;}td:first-child{font-weight:bold;color:#555;width:44%%;}input,select{width:100%%;box-sizing:border-box;padding:6px;border:1px solid #ccc;border-radius:4px;font-size:.95em;}.btn{display:block;width:100%%;padding:11px;border:0;border-radius:4px;font-size:1em;font-family:inherit;cursor:pointer;margin:5px 0;color:#fff;text-align:center;text-decoration:none;box-sizing:border-box;}.bn{background:#1fa3ec;}.bk{background:#888;}.msg{background:#fff3cd;border:1px solid #ffc107;padding:8px;border-radius:4px;margin:6px 0;color:#555;font-size:.9em;}.ok{background:#e8f5e9;border-color:#66bb6a;}.btn:disabled{background:#cfcfcf;color:#777;cursor:not-allowed;}</style></head><body><div class='c'><h1>Cooler Clock</h1><div class='bdy'>
<table>
<tr><td>Controller time</td><td id="now">--</td></tr>
</table>
<table>
<tr><td>Time zone</td><td><select id="tzIndex"></select></td></tr>
<tr><td>Date/time (local)</td><td><input type="datetime-local" id="dt"></td></tr>
</table>
<div class='msg' id='nc' style='display:none;'>DS3231 not found. The date and time cannot be set.</div>
<div class='msg' id='m' style='display:none;'></div>
<div class='msg'>Times are local, in the selected time zone. The DS3231 keeps UTC. Sync from this device sets the clock and saves the time zone. Set Clock is enabled once you edit the date/time, and it sets the clock and saves the time zone. Changing the zone alone saves nothing.</div>
<button type='button' class='btn bn' onclick='syncDevice()'>Sync from this device</button>
<button type='button' class='btn bn' id='setBtn' onclick='setClockNow()' disabled>Set Clock</button>
<button type='button' class='btn bk' onclick='reloadFields()'>Reset to controller time</button>
<button type='button' class='btn bk' onclick='location.href="/menu"'>Menu</button>
</div></div>
<script>
const TZ=[%s];
const sel=document.getElementById('tzIndex');
const dt=document.getElementById('dt');
TZ.forEach(function(n,i){const o=document.createElement('option');o.value=i;o.textContent=n;sel.appendChild(o);});
const setBtn=document.getElementById('setBtn');
dt.addEventListener('input',function(){dt.dataset.changed='1';setBtn.disabled=false;});
dt.addEventListener('change',function(){dt.dataset.changed='1';setBtn.disabled=false;});
function show(t,ok){const m=document.getElementById('m');m.textContent=t;m.className='msg'+(ok?' ok':'');m.style.display='block';}
async function reloadFields(){
  try{const r=await fetch('/settings',{cache:'no-store'});
    if(!r.ok){show('Session ended. Reconnect to the AP.',false);return;}
    const s=await r.json();
    sel.value=s.tzIndex;
    dt.value=s.clock?s.clock.replace(' ','T').slice(0,16):'';
    dt.dataset.changed='';
    setBtn.disabled=true;
    dt.disabled=!s.clockPresent;
    document.getElementById('nc').style.display=s.clockPresent?'none':'block';
  }catch(e){show('Cannot reach the controller.',false);}
}
async function setClockNow(){
  if(dt.disabled){show('DS3231 not found. The date and time cannot be set.',false);return;}
  if(dt.dataset.changed!=='1'){show('Change the date and time first.',false);return;}
  const b=new URLSearchParams();
  b.append('dt',dt.value);
  b.append('tzIndex',sel.value);
  try{const r=await fetch('/clock/set',{method:'POST',body:b});
    const t=await r.text();show(t,r.ok);
    if(r.ok)reloadFields();
  }catch(e){show('Cannot reach the controller.',false);}
}
async function syncDevice(){
  if(dt.disabled){show('DS3231 not found. The date and time cannot be set.',false);return;}
  const b=new URLSearchParams();
  b.append('epoch',Math.floor(Date.now()/1000));
  b.append('tzIndex',sel.value);
  try{const r=await fetch('/clock/sync',{method:'POST',body:b});
    const t=await r.text();show(t,r.ok);
    if(r.ok)reloadFields();
  }catch(e){show('Cannot reach the controller.',false);}
}
async function poll(){
  try{const r=await fetch('/status',{cache:'no-store'});if(!r.ok)return;const s=await r.json();
    document.getElementById('now').textContent=s.clock?s.clock:'not available';
  }catch(e){}
}
reloadFields();poll();setInterval(poll,2000);
</script>
</body></html>)HTML";

// Factory reset page. %s fields: header colour, title, lead text, list rows, action buttons.
constexpr char kFactoryTemplate[] = R"HTML(<!doctype html><html><head><meta charset='utf-8'><meta name='viewport' content='width=device-width,initial-scale=1'><title>Cooler Factory reset</title><style>body{font-family:sans-serif;background:#1a1a1a;margin:0;padding:10px;}.c{max-width:500px;margin:0 auto;background:#fff;border-radius:6px;overflow:hidden;}h1{color:#fff;padding:8px 14px;margin:0;font-size:1.1em;font-weight:bold;}.bdy{padding:10px 14px;color:#555;font-size:.9em;}h2{color:#333;margin:12px 0 4px;font-size:.95em;border-bottom:1px solid #ddd;padding-bottom:4px;}table{width:100%%;border-collapse:collapse;font-size:.9em;}td{padding:4px;border-bottom:1px solid #eee;}td:first-child{font-weight:bold;color:#555;}input{width:100%%;box-sizing:border-box;padding:8px;border:1px solid #ccc;border-radius:4px;font-size:1em;margin:4px 0;}.btn{display:block;width:100%%;padding:11px;border:0;border-radius:4px;font-size:1em;font-family:inherit;cursor:pointer;margin:5px 0;color:#fff;text-align:center;text-decoration:none;box-sizing:border-box;}.bk{background:#888;}.br{background:#b00020;}</style></head><body><div class='c'><h1 style='background:%s'>%s</h1><div class='bdy'>
<p>%s</p>
<h2>Settings (current to default)</h2>
<table>%s</table>
<h2>Kept</h2>
<p>Energy totals, the 48 h log, the DS3231 time, the calibration and the watchdog latch are not reset.</p>
%s
</div></div></body></html>)HTML";

// Main page (enhancement 002): 270 degree analog gauge with the limits, then the status table.
// The browser only places the pointers from the angles in /status and fills in the values.
constexpr char kMainPage[] = R"HTML(<!doctype html><html><head><meta charset='utf-8'><meta name='viewport' content='width=device-width,initial-scale=1'><title>Cooler Main</title><style>body{font-family:Arial,Helvetica,sans-serif;background:#1a1a1a;margin:0;padding:10px;}.c{max-width:500px;margin:0 auto;background:#fff;border-radius:6px;overflow:hidden;}h1{background:#1fa3ec;color:#fff;padding:8px 14px;margin:0;font-size:1.1em;font-weight:bold;}h2{color:#333;margin:14px 14px 4px;font-size:.95em;border-bottom:1px solid #ddd;padding-bottom:4px;}.bdy{padding:10px 14px;}table{width:100%;border-collapse:collapse;font-size:.9em;}td{padding:5px 4px;border-bottom:1px solid #eee;}td:first-child{font-weight:bold;color:#555;width:44%;}.btn{display:block;width:100%;padding:11px;border:0;border-radius:4px;font-size:1em;font-family:inherit;cursor:pointer;margin:5px 0;color:#fff;text-align:center;text-decoration:none;box-sizing:border-box;}.bk{background:#888;}.lm td,.lm td:first-child{color:#fff;font-weight:bold;border-bottom:0;}.msg{background:#fff3cd;border:1px solid #ffc107;padding:8px;border-radius:4px;margin:6px 0;color:#555;font-size:.9em;}.gv{font-family:Arial,Helvetica,sans-serif;font-weight:bold;}.gl{font-family:Arial,Helvetica,sans-serif;font-weight:normal;}svg{display:block;margin:0 auto;width:100%;max-width:480px;}</style></head><body><div class='c'><h1>Cooler Main</h1><div class='bdy'>
<svg viewBox='-120 0 540 270'>
<path d='M65.15 234.85 A120 120 0 1 1 234.85 234.85' fill='none' stroke='#bbb' stroke-width='10'/>
<g id='pLow' transform='rotate(-135 150 150)'><polygon points='150,22 143,10 157,10' fill='#1565c0'/></g>
<g id='pHigh' transform='rotate(-135 150 150)'><polygon points='150,22 143,10 157,10' fill='#c62828'/></g>
<g id='pMin' transform='rotate(-135 150 150)'><polygon points='150,22 143,10 157,10' fill='#2e7d32'/></g>
<g id='pMax' transform='rotate(-135 150 150)'><polygon points='150,22 143,10 157,10' fill='#ef6c00'/></g>
<g id='pAct' transform='rotate(-135 150 150)'><polygon points='150,40 143,66 157,66' fill='#000'/></g>
<g id='lb-min' style='display:none'><rect class='lr' rx='4' fill='#fff' stroke='#333' stroke-width='1.5'/><text class='gl lw' font-size='16' fill='#333'>minSet</text><text class='gv ln' font-size='20' fill='#222'>--</text></g>
<g id='lb-max' style='display:none'><rect class='lr' rx='4' fill='#fff' stroke='#333' stroke-width='1.5'/><text class='gl lw' font-size='16' fill='#333'>maxSet</text><text class='gv ln' font-size='20' fill='#222'>--</text></g>
<g id='lb-low' style='display:none'><rect class='lr' rx='4' fill='#fff' stroke='#333' stroke-width='1.5'/><text class='gl lw' font-size='16' fill='#333'>lowHard</text><text class='gv ln' font-size='20' fill='#222'>--</text></g>
<g id='lb-high' style='display:none'><rect class='lr' rx='4' fill='#fff' stroke='#333' stroke-width='1.5'/><text class='gl lw' font-size='16' fill='#333'>highHard</text><text class='gv ln' font-size='20' fill='#222'>--</text></g>
<text class='gl' x='150' y='100' text-anchor='middle' font-size='20' fill='#1fa3ec'>Cooler</text>
<text class='gl' x='150' y='122' text-anchor='middle' font-size='20' fill='#1fa3ec'>Temperature</text>
<text class='gv' x='150' y='166' text-anchor='middle' font-size='48' fill='#222' id='tv'>--</text>
<text class='gv' x='150' y='192' text-anchor='middle' font-size='20' fill='#555'>&deg;C</text>
</svg>
<table style='margin-top:8px'>
<tr class='lm' style='background:rgba(46,125,50,0.65)'><td>Min set</td><td id='lMin'>--</td></tr>
<tr class='lm' style='background:rgba(239,108,0,0.65)'><td>Max set</td><td id='lMax'>--</td></tr>
<tr class='lm' style='background:rgba(21,101,192,0.65)'><td>Low limit</td><td id='lLow'>--</td></tr>
<tr class='lm' style='background:rgba(198,40,40,0.65)'><td>High limit</td><td id='lHigh'>--</td></tr>
</table>
<table style='margin-top:8px'>
<tr><td>Clock</td><td id="ck">--</td></tr>
<tr><td>12 V</td><td id="v">--</td></tr>
<tr><td>Current</td><td id="a">--</td></tr>
<tr><td>Power</td><td id="p">--</td></tr>
<tr><td>Cooling</td><td id="c">--</td></tr>
<tr><td>Mode</td><td id="m">--</td></tr>
</table>
<h2 id="s">No Alarm</h2>
<ul id="al"></ul>
<button type='button' class='btn bk' onclick='location.href="/menu"'>Menu</button>
</div></div>
<script>
function f(v,d,u){return v===null?'--':v.toFixed(d)+u;}
function rot(id,a){document.getElementById(id).setAttribute('transform','rotate('+a+' 150 150)');}
// Limit labels beside the pointers. Left-side labels (angle below 0) read word then value, right-side read value then word.
const LB=[{id:'min',word:'minSet',ang:'aMin',val:'minSet'},{id:'max',word:'maxSet',ang:'aMax',val:'maxSet'},
{id:'low',word:'lowHard',ang:'aLow',val:'lowHard'},{id:'high',word:'highHard',ang:'aHigh',val:'highHard'}];
const LH=30,LV=3,LG=6,LP=6,LS=5,LR=140,LMIN=LH/2+2,LMAX=270-LH/2-2;
// Keeps labels on one side in order and at least one box apart, moving them back inside the viewBox if needed.
function spread(list){
  const step=LH+LV,n=list.length;
  if(!n)return;
  for(let i=1;i<n;i++)if(list[i].yc<list[i-1].yc+step)list[i].yc=list[i-1].yc+step;
  if(list[n-1].yc>LMAX){list[n-1].yc=LMAX;for(let i=n-2;i>=0;i--)if(list[i].yc>list[i+1].yc-step)list[i].yc=list[i+1].yc-step;}
  if(list[0].yc<LMIN){list[0].yc=LMIN;for(let i=1;i<n;i++)if(list[i].yc<list[i-1].yc+step)list[i].yc=list[i-1].yc+step;}
}
function drawLabels(s){
  const items=[];
  for(const b of LB){
    const g=document.getElementById('lb-'+b.id),a=s[b.ang],v=s[b.val];
    if(a==null||v==null){g.style.display='none';continue;}
    g.style.display='';
    const wt=g.querySelector('.lw'),nt=g.querySelector('.ln');
    nt.textContent=v.toFixed(1);
    const ww=wt.getComputedTextLength(),nw=nt.getComputedTextLength(),r=a*Math.PI/180;
    const ty=150-LR*Math.cos(r);
    items.push({g,wt,nt,ww,nw,W:ww+nw+LS+2*LP,a,tx:150+LR*Math.sin(r),ty,yc:ty});
  }
  const left=items.filter(o=>o.a<0).sort((p,q)=>p.yc-q.yc),right=items.filter(o=>o.a>=0).sort((p,q)=>p.yc-q.yc);
  spread(left);spread(right);
  for(const o of items){
    const isLeft=o.a<0,x0=isLeft?o.tx-LG-o.W:o.tx+LG;
    const rect=o.g.querySelector('.lr');
    rect.setAttribute('x',x0);rect.setAttribute('y',o.yc-LH/2);rect.setAttribute('width',o.W);rect.setAttribute('height',LH);
    o.wt.setAttribute('x',isLeft?x0+LP:x0+LP+o.nw+LS);o.wt.setAttribute('y',o.yc+5.8);
    o.nt.setAttribute('x',isLeft?x0+LP+o.ww+LS:x0+LP);o.nt.setAttribute('y',o.yc+7.2);
  }
}
async function poll(){
  try{
    const r=await fetch('/status',{cache:'no-store'});
    if(!r.ok){document.getElementById('s').textContent='Session ended. Reconnect to the AP.';return;}
    const s=await r.json();
    const hasT=s.aTemp!==null;
    document.getElementById('tv').textContent=hasT?s.temp.toFixed(1):'--';
    document.getElementById('pAct').style.display=hasT?'':'none';
    if(hasT)rot('pAct',s.aTemp);
    rot('pMin',s.aMin);rot('pMax',s.aMax);rot('pLow',s.aLow);rot('pHigh',s.aHigh);
    drawLabels(s);
    document.getElementById('lMin').textContent=f(s.minSet,2,'\u00B0C');
    document.getElementById('lMax').textContent=f(s.maxSet,2,'\u00B0C');
    document.getElementById('lLow').textContent=f(s.lowHard,2,'\u00B0C');
    document.getElementById('lHigh').textContent=f(s.highHard,2,'\u00B0C');
    document.getElementById('ck').textContent=s.clock||'--';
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

// Status and settings replies are built into fixed buffers. Nothing on the heap.
char g_statusJson[cfg::kStatusJsonBytes];
char g_settingsJson[cfg::kSettingsJsonBytes];
char g_factoryRows[1280];
char g_factoryHtml[sizeof(kFactoryTemplate) + 1536];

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

// Settings in the order the Temperature and Clock pages and the settings reply use.
constexpr const char* kSettingKeys[] = {"minSet",     "maxSet", "lowHard", "highHard", "lvcCut",
                                        "lvcRestore", "mode",   "manualOn", "tzIndex", "tempOffset", "apTimeoutMin"};

// Fields each form sends. The Temperature page and the System page are staged by their own apply.
constexpr const char* kTempKeys[] = {"minSet", "maxSet", "lowHard", "highHard", "mode", "manualOn", "tempOffset"};
constexpr const char* kSystemKeys[] = {"lvcCut", "lvcRestore", "apTimeoutMin"};

// mode and manualOn are sent as text. The other settings are numbers.
bool isTextKey(const char* key) { return strcmp(key, "mode") == 0 || strcmp(key, "manualOn") == 0; }

// Gauge pointer angle in degrees (clockwise from 12 o'clock). Null when the value is not valid.
void addAngle(Json& j, const char* key, bool valid, float valueC, const settings::Values& s) {
  if (valid) {
    j.add("\"%s\":%.1f,", key,
          static_cast<double>(gauge_scale::angleDeg(valueC, s.lowHardC, s.highHardC)));
  } else {
    j.add("\"%s\":null,", key);
  }
}

// Writes null when the clock is not valid, so the page shows "not available".
// The reading is UTC in the DS3231; the page and the status line show it in the running zone,
// followed by the zone name in effect (EST or EDT for Eastern, etc.).
void addClock(Json& j, const app::Live& live) {
  if (!live.clockValid) {
    j.add("\"clock\":null,");
    return;
  }
  bool dst = false;
  const tzone::Civil t = local_time::toLocal(live.clockNow, tzone::load(live.settings.tzIndex), dst);
  char abbr[8] = {};
  if (!tzone::abbreviation(live.settings.tzIndex, dst, abbr, sizeof abbr)) abbr[0] = '\0';
  j.add("\"clock\":\"%04d-%02d-%02d %02d:%02d:%02d%s%s\",", t.year, t.month, t.day, t.hour, t.minute,
        t.second, abbr[0] != '\0' ? " " : "", abbr);
}

bool buildStatusJson(const app::Live& live, char* out, size_t cap) {
  Json j{out, cap};
  const bool powerValid = live.voltsValid && live.ampsValid;
  j.add("{");
  addReading(j, "temp", live.haveGoodTemp && !live.sensorFault, live.tempC);
  addReading(j, "raw", live.rawValid, live.rawTempC);
  addReading(j, "volts", live.voltsValid, live.volts);
  addReading(j, "amps", live.ampsValid, live.amps);
  addReading(j, "power", powerValid, live.volts * live.amps);
  j.add("\"cool\":%s,", boolText(live.coolerOn));
  j.add("\"mode\":\"%s\",", live.settings.manualMode ? "MANUAL" : "AUTO");
  j.add("\"manualOn\":%s,", boolText(live.settings.manualOn));
  j.add("\"sensorFault\":%s,", boolText(live.sensorFault));
  j.add("\"gapMs\":%lu,", static_cast<unsigned long>(live.worstFeedGapMs));
  addClock(j, live);
  // Gauge (enhancement 002): the limits in use and the pointer angles for the gauge page.
  const settings::Values& s = live.settings;
  j.add("\"minSet\":%.2f,\"maxSet\":%.2f,\"lowHard\":%.2f,\"highHard\":%.2f,", static_cast<double>(s.minSetC),
        static_cast<double>(s.maxSetC), static_cast<double>(s.lowHardC), static_cast<double>(s.highHardC));
  addAngle(j, "aTemp", live.haveGoodTemp && !live.sensorFault, live.tempC, s);
  addAngle(j, "aMin", true, s.minSetC, s);
  addAngle(j, "aMax", true, s.maxSetC, s);
  addAngle(j, "aLow", true, s.lowHardC, s);
  addAngle(j, "aHigh", true, s.highHardC, s);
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

// Factory reset rows: each setting's current value against its default. Unchanged rows are marked.
bool buildFactoryRows(const settings::Values& current, char* out, size_t cap) {
  const settings::Values d = settings::defaults();
  Json j{out, cap};
  j.add("<tr><td><b>Setting</b></td><td><b>Now</b></td><td><b>Default</b></td></tr>");
  for (const char* key : kSettingKeys) {
    char now[24];
    char def[24];
    if (!settings::formatField(current, key, now, sizeof now) ||
        !settings::formatField(d, key, def, sizeof def)) {
      return false;
    }
    j.add("<tr><td>%s%s</td><td>%s</td><td>%s</td></tr>", key,
          strcmp(now, def) == 0 ? " (unchanged)" : "", now, def);
  }
  return j.ok;
}

// Fills the factory template. colour is the header background, buttons is raw HTML.
bool buildFactoryHtml(const settings::Values& current, const char* colour, const char* title,
                      const char* lead, const char* buttons) {
  if (!buildFactoryRows(current, g_factoryRows, sizeof(g_factoryRows))) return false;
  const int n = snprintf(g_factoryHtml, sizeof(g_factoryHtml), kFactoryTemplate, colour, title, lead,
                         g_factoryRows, buttons);
  return n >= 0 && static_cast<size_t>(n) < sizeof(g_factoryHtml);
}

// Energy page template (design 11.6). %s fields: header colour, title, notice (raw HTML, may be
// empty), table rows, buttons or form (raw HTML).
constexpr char kEnergyTemplate[] = R"HTML(<!doctype html><html><head><meta charset='utf-8'><meta name='viewport' content='width=device-width,initial-scale=1'><title>Cooler Energy</title><style>body{font-family:sans-serif;background:#1a1a1a;margin:0;padding:10px;}.c{max-width:500px;margin:0 auto;background:#fff;border-radius:6px;overflow:hidden;}h1{color:#fff;padding:8px 14px;margin:0;font-size:1.1em;font-weight:bold;}.bdy{padding:10px 14px;color:#555;font-size:.9em;}table{width:100%%;border-collapse:collapse;font-size:.9em;}td{padding:4px;border-bottom:1px solid #eee;}td:first-child{font-weight:bold;color:#555;}input{width:100%%;box-sizing:border-box;padding:8px;border:1px solid #ccc;border-radius:4px;font-size:1em;margin:4px 0;}.btn{display:block;width:100%%;padding:11px;border:0;border-radius:4px;font-size:1em;font-family:inherit;cursor:pointer;margin:5px 0;color:#fff;text-align:center;text-decoration:none;box-sizing:border-box;}.bn{background:#1fa3ec;}.bk{background:#888;}.br{background:#b00020;}.msg{background:#fff3cd;border:1px solid #ffc107;padding:8px;border-radius:4px;margin:6px 0;color:#555;font-size:.9em;}th{text-align:left;color:#555;font-size:.85em;}small{color:#888;font-weight:normal;}td.n{text-align:right;font-variant-numeric:tabular-nums;padding-right:0;}td.f{text-align:left;font-variant-numeric:tabular-nums;white-space:nowrap;padding-left:0;}</style></head><body><div class='c'><h1 style='background:%s'>%s</h1><div class='bdy'><div id='eb'>%s<table>%s</table></div>%s</div></div></body></html>)HTML";

char g_energyRows[1536];
char g_clockHtml[sizeof(kClockTemplate) + 512];
char g_energyHtml[sizeof(kEnergyTemplate) + 2560];
char g_menuHtml[sizeof(kMenuTemplate) + 768];
char g_aboutHtml[sizeof(kAboutTemplate) + 512];

const char* energyPeriodLabel(const String& key) {
  if (key == "today") return "Today";
  if (key == "yesterday") return "Yesterday";
  if (key == "continuous") return "Continuous";
  return nullptr;
}

// Notice shown above the table when the totals are paused.
const char* energyNotice(const app::Live& live) {
  if (!live.clockValid) return "<div class='msg'>Clock not set. Totals paused.</div>";
  if (!live.voltsValid || !live.ampsValid) {
    return "<div class='msg'>12 V or current reading not valid. Totals paused.</div>";
  }
  return "";
}

// "since 2026-11-06 14:04 EST" in the running zone, or "not set" if the period was never stamped.
bool formatStamp(uint32_t utcS, const app::Live& live, char* out, size_t cap) {
  if (utcS == 0u) {
    snprintf(out, cap, "not set");
    return true;
  }
  bool dst = false;
  const tzone::Civil t = local_time::toLocal(DateTime(utcS), tzone::load(live.settings.tzIndex), dst);
  char abbr[8] = {};
  if (!tzone::abbreviation(live.settings.tzIndex, dst, abbr, sizeof abbr)) abbr[0] = '\0';
  const int n = snprintf(out, cap, "since %04d-%02d-%02d %02d:%02d%s%s", t.year, t.month, t.day, t.hour,
                         t.minute, abbr[0] != '\0' ? " " : "", abbr);
  return n >= 0 && static_cast<size_t>(n) < cap;
}

// Two cells per value: the whole part right-aligned, then the fraction and unit left-aligned.
// Every value has one decimal place, so the decimal points line up in each column.
bool addEnergyCells(Json& j, double wh) {
  char value[16];
  const char* unit = "";
  if (!energy::formatEnergy(wh, value, sizeof value, &unit)) return false;
  const char* dot = strchr(value, '.');
  if (dot == nullptr) return false;
  j.add("<td class='n'>%.*s</td><td class='f'>%s %s</td>", static_cast<int>(dot - value), value, dot, unit);
  return true;
}

// Energy rows: actual, no-control and the saving for each period, each with its own reset.
// The stamp under each name is the time its totals were last reset or rolled over.
bool buildEnergyRows(const app::Live& live, char* out, size_t cap) {
  struct Row {
    const char* name;
    const char* key;
    const energy::Period* period;
  };
  const energy::State& e = live.energyTotals;
  const Row rows[] = {
      {"Today", "today", &e.today},
      {"Yesterday", "yesterday", &e.yesterday},
      {"Continuous", "continuous", &e.continuous},
  };
  Json j{out, cap};
  j.add("<tr><td><b>Period</b></td><td colspan='2'><b>Actual</b></td><td colspan='2'><b>No control</b></td>"
        "<td colspan='2'><b>Saved</b></td><td></td></tr>");
  for (const Row& r : rows) {
    char since[40];
    if (!formatStamp(r.period->sinceUtcS, live, since, sizeof since)) return false;
    j.add("<tr><td>%s<br><small>%s</small></td>", r.name, since);
    const double noControl = energy::displayNoControlWh(*r.period);
    if (!addEnergyCells(j, r.period->actualWh) || !addEnergyCells(j, noControl) ||
        !addEnergyCells(j, noControl - r.period->actualWh)) {
      return false;
    }
    j.add("<td><button type='button' class='btn bk' style='margin:0;padding:6px' "
          "onclick='location.href=\"/energy/confirm?p=%s\"'>Reset</button></td></tr>",
          r.key);
  }
  return j.ok;
}

bool fillEnergyPage(const char* colour, const char* title, const char* notice, const char* rows,
                    const char* body) {
  const int n = snprintf(g_energyHtml, sizeof(g_energyHtml), kEnergyTemplate, colour, title, notice, rows, body);
  return n >= 0 && static_cast<size_t>(n) < sizeof(g_energyHtml);
}

// Changes applied to the live settings but not yet saved. The menu buttons and the exit guard depend on it.
unsigned pendingCount(const app::Live& live) {
  return static_cast<unsigned>(settings::countDifferences(live.settings, live.savedSettings));
}

// Save and Cancel need pending changes; plain Exit needs none (design 11.7).
bool exitChoiceAllowed(const String& reason, unsigned pending) {
  if (reason == "save" || reason == "cancel") return pending > 0;
  if (reason == "exit") return pending == 0;
  return false;
}

}  // namespace

Portal::Portal(app::Live& live, ap_session::Session& session, settings::IKeyValueStore& store,
               ClockRtc& clock, minute_log::Log& log)
    : live_(live), session_(session), store_(store), clock_(clock), log_(log), server_(cfg::kWebPort) {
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
    if (requireLogin()) menuPage();
  });
  server_.on("/about", HTTP_GET, [this] {
    onRequest();
    if (requireLogin()) aboutPage();
  });
  server_.on("/main", HTTP_GET, [this] {
    onRequest();
    if (requireLogin()) sendPage(kMainPage);
  });
  server_.on("/system", HTTP_GET, [this] {
    onRequest();
    if (requireLogin()) sendPage(kSystemPage);
  });
  ota_portal::Hooks ota;
  ota.gate = [this] {
    onRequest();
    return requireLogin();
  };
  ota.loggedIn = [this] { return session_.loggedIn(); };
  ota.touch = [this] { onRequest(); };
  ota.batteryV = [this] { return batteryWindow_.mean(); };
  ota.coolerOff = [] { board_io::setCooler(false); };
  ota.feedWatchdog = [] { board_io::feedWatchdog(); };
  ota.scheduleReboot = [this](uint32_t delayMs) {
    // Current time, not nowMs_: the Update write blocks the loop, so nowMs_ can be several seconds old.
    rebootPending_ = true;
    rebootAtMs_ = millis() + delayMs;
    Serial.printf("Reboot: scheduled in %u ms, AP held open until then\n", static_cast<unsigned>(delayMs));
  };
  ota_portal::attach(server_, ota);
  server_.on("/temp", HTTP_GET, [this] {
    onRequest();
    if (requireLogin()) tempPage();
  });
  server_.on("/settings", HTTP_GET, [this] {
    onRequest();
    if (requireLoginApi()) settingsJson();
  });
  server_.on("/temp/apply", HTTP_POST, [this] {
    onRequest();
    if (requireLoginApi()) tempApply();
  });
  server_.on("/system/apply", HTTP_POST, [this] {
    onRequest();
    if (requireLoginApi()) systemApply();
  });
  server_.on("/clock", HTTP_GET, [this] {
    onRequest();
    if (requireLogin()) clockPage();
  });
  server_.on("/clock/set", HTTP_POST, [this] {
    onRequest();
    if (requireLoginApi()) clockSet();
  });
  server_.on("/clock/sync", HTTP_POST, [this] {
    onRequest();
    if (requireLoginApi()) clockSync();
  });
  server_.on("/factory", HTTP_GET, [this] {
    onRequest();
    if (requireLogin()) factoryPage();
  });
  server_.on("/factory/confirm", HTTP_GET, [this] {
    onRequest();
    if (requireLogin()) factoryConfirmPage();
  });
  server_.on("/factory/reset", HTTP_POST, [this] {
    onRequest();
    if (requireLoginApi()) factoryReset();
  });
  server_.on("/energy", HTTP_GET, [this] {
    onRequest();
    if (requireLogin()) energyPage();
  });
  server_.on("/energy/confirm", HTTP_GET, [this] {
    onRequest();
    if (requireLogin()) energyConfirmPage();
  });
  server_.on("/energy/reset", HTTP_POST, [this] {
    onRequest();
    if (requireLoginApi()) energyReset();
  });
  // Live refresh for the energy page. Like /status, a poll is not user activity (design 11.4).
  server_.on("/energy/rows", HTTP_GET, [this] {
    if (requireLoginApi()) energyRows();
  });
  server_.on("/trend", HTTP_GET, [this] {
    onRequest();
    if (requireLogin()) trendPage();
  });
  // A user pan, zoom or select (u=1) counts as activity. The 30 s refresh does not, so an idle page still times out (design 11.4).
  server_.on("/trend/data", HTTP_GET, [this] {
    if (!requireLoginApi()) return;
    if (server_.hasArg("u")) onRequest();
    trendData();
  });
  server_.on("/trend/summary", HTTP_GET, [this] {
    if (requireLoginApi()) trendSummary();
  });
  server_.on("/log.csv", HTTP_GET, [this] {
    onRequest();
    if (requireLogin()) logCsv();
  });
  // Polls do not count as activity, so an idle open page still times out (design 11.4).
  server_.on("/status", HTTP_GET, [this] {
    jsonStatus();
  });
  server_.on("/exit", HTTP_POST, [this] {
    onRequest();
    if (!requireLogin()) return;
    const String reason = server_.arg("reason");
    // The exit choice must match the pending changes. The menu only offers matching choices (design 11.7).
    if (!exitChoiceAllowed(reason, pendingCount(live_))) {
      server_.send(409, "text/plain", "No matching pending changes. Return to the menu.");
      return;
    }
    if (applyExitChoice(reason)) {
      exitPortal();
    } else {
      // A failed save keeps the AP open so the user can see the error and retry.
      server_.sendHeader("Connection", "close");
      server_.send(500, "text/plain", "Save failed. Nothing was written. The web access point is still open.");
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
  // Windows connectivity probes. A redirect with an absolute URL makes Windows open the portal page.
  // Probes are not user activity, so they do not reset the AP inactivity timer (design 11.4).
  for (const char* probe : {"/connecttest.txt", "/redirect", "/ncsi.txt"}) {
    server_.on(probe, HTTP_GET, [this] { redirect(kCaptiveLandingUrl); });
  }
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
  if (exitPending_ && static_cast<int32_t>(nowMs - exitAtMs_) >= 0) {
    exitPending_ = false;
    session_.close();
  }
  if (rebootPending_ && static_cast<int32_t>(nowMs - rebootAtMs_) >= 0) {
    Serial.println("Reboot: restarting now");
    // Pending minute records and the energy totals are stored before the restart (no interval wait).
    log_.flushNow(live_.clockValid ? static_cast<uint32_t>(live_.clockNow.unixtime()) : 0u);
    if (beforeRestart_) beforeRestart_();
    ESP.restart();
  }

  if (static_cast<int32_t>(nowMs - batterySampleAtMs_) >= 0) {
    batterySampleAtMs_ = nowMs + cfg::kOtaBatterySampleMs;
    batteryWindow_.push(live_.voltsValid ? live_.volts : NAN);
  }

  // Clients joining or leaving count as activity; the last one leaving closes the AP.
  // While a reboot is pending the AP stays up so the reboot page can be read.
  if (running_) {
    const uint8_t stations = WiFi.softAPgetStationNum();
    if (stations != apStationsShown_) {
      apStationsShown_ = stations;
      Serial.printf("AP: stations %u\n", static_cast<unsigned>(stations));
    }
    if (!rebootPending_) session_.setStationCount(stations, nowMs);
  }

  if (session_.isOpen() && !running_) {
    start();
  } else if (!session_.isOpen() && running_) {
    stop();
  }
  if (!running_) return;

  dns_.processNextRequest();
  server_.handleClient();
}

void Portal::start() {
  // The setting applies from this opening; a change saved while the AP is open waits for the next one.
  session_.setInactivityMs(static_cast<uint32_t>(live_.settings.apTimeoutMin) * 60000u);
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
  // Design 11.4: closing the AP, by Exit or by inactivity, drops anything not saved.
  discardUnsaved();
  Serial.println("Web AP closed");
}

void Portal::onRequest() {
  session_.touch(nowMs_);
  if (cfg::kDiagTiming) Serial.printf("DIAG PAGE %s at %lu ms\n", server_.uri().c_str(), static_cast<unsigned long>(millis()));
}

bool Portal::requireLogin() {
  if (session_.loggedIn()) return true;
  redirect("/");
  return false;
}

// For fetch() and form POSTs: a redirect would hand the page HTML where JSON or text is expected.
bool Portal::requireLoginApi() {
  if (session_.loggedIn()) return true;
  sendText(403, "Session ended. Reconnect to the AP and log in again.");
  return false;
}

void Portal::redirect(const char* location) {
  server_.sendHeader("Location", location);
  server_.sendHeader("Connection", "close");
  server_.send(303, "text/plain", "");
}

void Portal::sendPage(const char* html) {
  server_.sendHeader("Connection", "close");
  server_.send_P(200, "text/html", html);
}

void Portal::sendText(int code, const char* text) {
  server_.sendHeader("Connection", "close");
  server_.send(code, "text/plain", text);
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

// reason is save, cancel or exit. Save writes the settings; cancel and plain exit discard them.
// Returns false if the save failed, in which case the AP must stay open.
bool Portal::applyExitChoice(const String& reason) {
  if (reason == "save") return saveSettings();
  discardUnsaved();
  return true;
}

// Takes any candidate still waiting for the control loop, then writes all settings to NVS.
bool Portal::saveSettings() {
  settings::Values staged;
  if (live_.stagedSettings.takeStaged(staged)) live_.settings = staged;
  const settings::Error e = settings::save(store_, live_.settings);
  if (e != settings::Error::kNone) {
    Serial.printf("save failed: %s\n", settings::errorText(e));
    return false;
  }
  live_.savedSettings = live_.settings;
  Serial.println("settings saved");
  return true;
}

// Drops unsaved changes: any waiting candidate, and the active settings back to the saved ones.
void Portal::discardUnsaved() {
  settings::Values dropped;
  live_.stagedSettings.takeStaged(dropped);
  live_.settings = live_.savedSettings;
}

void Portal::settingsJson() {
  Json j{g_settingsJson, sizeof(g_settingsJson)};
  j.add("{");
  for (const char* key : kSettingKeys) {
    char text[24];
    if (!settings::formatField(live_.settings, key, text, sizeof text)) {
      sendText(500, "settings buffer error");
      return;
    }
    if (isTextKey(key)) {
      j.add("\"%s\":\"%s\",", key, text);
    } else {
      j.add("\"%s\":%s,", key, text);
    }
  }
  addClock(j, live_);
  j.add("\"clockPresent\":%s,", boolText(live_.clockPresent));
  j.add("\"pending\":%u}",
        static_cast<unsigned>(settings::countDifferences(live_.settings, live_.savedSettings)));
  if (!j.ok) {
    sendText(500, "settings buffer too small");
    return;
  }
  server_.sendHeader("Connection", "close");
  server_.send(200, "application/json", g_settingsJson);
}

void Portal::tempPage() { sendPage(kTempPage); }

// Takes any candidate the control loop has not picked up yet, so this form starts from the latest
// values. Then applies the listed fields to a copy, checks the whole candidate, and stages it.
// Sends the error reply and returns false when any step fails. Nothing is written to NVS here.
bool Portal::stageForm(const char* const* keys, size_t count, settings::Values& cand) {
  settings::Values pending;
  if (live_.stagedSettings.takeStaged(pending)) live_.settings = pending;
  cand = live_.settings;
  for (size_t i = 0; i < count; ++i) {
    const char* key = keys[i];
    if (!server_.hasArg(key)) {
      sendText(400, "Not applied: a field is missing from the form.");
      return false;
    }
    const settings::Error e = settings::setField(cand, key, server_.arg(key).c_str());
    if (e != settings::Error::kNone) {
      char msg[160];
      snprintf(msg, sizeof msg, "Not applied: %s", settings::errorText(e));
      sendText(400, msg);
      return false;
    }
  }
  const settings::Error cross = settings::check(cand);
  if (cross != settings::Error::kNone) {
    char msg[160];
    snprintf(msg, sizeof msg, "Not applied: %s", settings::errorText(cross));
    sendText(400, msg);
    return false;
  }
  live_.stagedSettings.stage(cand);
  return true;
}

void Portal::tempApply() {
  settings::Values cand;
  if (!stageForm(kTempKeys, sizeof kTempKeys / sizeof kTempKeys[0], cand)) return;
  sendText(200, "Applied. Use Save & Exit to keep them.");
}

void Portal::systemApply() {
  settings::Values cand;
  if (!stageForm(kSystemKeys, sizeof kSystemKeys / sizeof kSystemKeys[0], cand)) return;
  if (settings::lvcCutWarning(cand.lvcCutV)) {
    sendText(200, "Applied, with a warning: lvcCut is outside 11.0 to 12.0 V. Use Save & Exit to keep them.");
    return;
  }
  sendText(200, "Applied. Use Save & Exit to keep them.");
}

void Portal::clockPage() {
  char zones[384];
  size_t used = 0;
  for (size_t i = 0; i < tzone::zoneCount(); ++i) {
    const int n = snprintf(zones + used, sizeof zones - used, "%s'%s'", i ? "," : "", tzone::zoneAt(i)->label);
    if (n < 0 || static_cast<size_t>(n) >= sizeof zones - used) {
      sendText(500, "Clock page: the zone list is too long.");
      return;
    }
    used += static_cast<size_t>(n);
  }
  const int n = snprintf(g_clockHtml, sizeof g_clockHtml, kClockTemplate, zones);
  if (n < 0 || static_cast<size_t>(n) >= sizeof g_clockHtml) {
    sendText(500, "Clock page: the page is too long.");
    return;
  }
  sendPage(g_clockHtml);
}

// Reads and checks the tzIndex field of a clock form against a copy of the saved settings. The
// zone is saved only by saveZone, after the clock write, so nothing is written if any field fails.
bool Portal::zoneFromForm(uint8_t& tz) {
  if (!server_.hasArg("tzIndex")) {
    sendText(400, "Not set: the time zone is missing from the form.");
    return false;
  }
  settings::Values cand = live_.savedSettings;
  const settings::Error e = settings::setField(cand, "tzIndex", server_.arg("tzIndex").c_str());
  if (e != settings::Error::kNone) {
    char msg[160];
    snprintf(msg, sizeof msg, "Not set: %s", settings::errorText(e));
    sendText(400, msg);
    return false;
  }
  tz = cand.tzIndex;
  return true;
}

// Saves the time zone to NVS. Based on the saved settings, so unsaved edits elsewhere are not written.
// On success the live copies follow, and any waiting candidate takes the new zone.
bool Portal::saveZone(uint8_t tz) {
  settings::Values base = live_.savedSettings;
  base.tzIndex = tz;
  const settings::Error e = settings::save(store_, base);
  if (e != settings::Error::kNone) {
    Serial.printf("zone save failed: %s\n", settings::errorText(e));
    return false;
  }
  live_.savedSettings = base;
  live_.settings.tzIndex = tz;
  live_.stagedSettings.amendTzIndex(tz);
  return true;
}

// Local date and time in the chosen zone. Writes the DS3231 (UTC), then saves the zone.
void Portal::clockSet() {
  uint8_t tz = 0;
  if (!zoneFromForm(tz)) return;
  clockset::LocalTime lt{};
  if (!clockset::parseLocal(server_.arg("dt").c_str(), lt)) {
    sendText(400, "Not set: the date or time is not valid (year 2024 to 2099).");
    return;
  }
  if (!clock_.present()) {
    sendText(400, "Not set: the DS3231 clock was not found.");
    return;
  }
  const tzone::Civil local{lt.year, lt.month, lt.day, lt.hour, lt.minute, lt.second};
  DateTime utc;
  if (!local_time::fromLocal(local, tzone::load(tz), utc)) {
    sendText(400, "Not set: that local time does not exist (clocks go forward in spring).");
    return;
  }
  clock_.set(utc);
  if (!saveZone(tz)) {
    sendText(500, "Clock set, but the time zone could not be saved. Try again.");
    return;
  }
  Serial.printf("clock set from web: %04d-%02d-%02d %02d:%02d:%02d local, zone %u\n", lt.year, lt.month,
                lt.day, lt.hour, lt.minute, lt.second, static_cast<unsigned>(tz));
  sendText(200, "Clock set and time zone saved.");
}

// Sets the DS3231 from the browser's UTC time, then saves the chosen zone.
void Portal::clockSync() {
  const String text = server_.arg("epoch");
  char* end = nullptr;
  const unsigned long long epoch = strtoull(text.c_str(), &end, 10);
  if (text.isEmpty() || *end != '\0' || epoch < cfg::kClockSyncMinUnix || epoch > cfg::kClockSyncMaxUnix) {
    sendText(400, "Not synced: the device time is not valid.");
    return;
  }
  uint8_t tz = 0;
  if (!zoneFromForm(tz)) return;
  if (!clock_.present()) {
    sendText(400, "Not synced: the DS3231 clock was not found.");
    return;
  }
  clock_.set(DateTime(static_cast<uint32_t>(epoch)));
  if (!saveZone(tz)) {
    sendText(500, "Clock synced, but the time zone could not be saved. Try again.");
    return;
  }
  Serial.printf("clock synced from device: unix %lu UTC, zone %u\n", static_cast<unsigned long>(epoch),
                static_cast<unsigned>(tz));
  sendText(200, "Clock synced from this device and time zone saved.");
}

void Portal::factoryPage() {
  const char* buttons =
      "<button type='button' class='btn br' onclick='location.href=\"/factory/confirm\"'>Continue to reset</button>"
      "<button type='button' class='btn bk' onclick='location.href=\"/system\"'>Back</button>";
  if (!buildFactoryHtml(live_.settings, "#1fa3ec", "Factory reset",
                        "The settings below go back to their defaults. The controller then reboots.",
                        buttons)) {
    sendText(500, "factory page buffer too small");
    return;
  }
  sendPage(g_factoryHtml);
}

// Typed confirmation. The reset itself is a POST that checks the typed word again.
void Portal::factoryConfirmPage() {
  const bool bad = server_.arg("bad") == "1";
  char buttons[640];
  snprintf(buttons, sizeof buttons,
           "%s<form method='POST' action='/factory/reset' style='margin:0'>"
           "<input name='confirm' autocomplete='off' placeholder='Type RESET'>"
           "<button type='submit' class='btn br'>Reset to defaults and reboot</button></form>"
           "<button type='button' class='btn bk' onclick='location.href=\"/factory\"'>Back</button>",
           bad ? "<p style='color:#b00020'>Not reset: type RESET exactly.</p>" : "");
  if (!buildFactoryHtml(live_.settings, "#b00020", "Confirm factory reset",
                        "Type RESET to confirm. The settings below go back to their defaults, then the "
                        "controller reboots.",
                        buttons)) {
    sendText(500, "factory page buffer too small");
    return;
  }
  sendPage(g_factoryHtml);
}

void Portal::factoryReset() {
  if (server_.arg("confirm") != "RESET") {
    redirect("/factory/confirm?bad=1");
    return;
  }
  // One NVS write. If it fails nothing has changed, so the device keeps running with its settings.
  const settings::Error e = settings::save(store_, settings::defaults());
  if (e != settings::Error::kNone) {
    char msg[160];
    snprintf(msg, sizeof msg, "Factory reset failed: %s", settings::errorText(e));
    sendText(500, msg);
    return;
  }
  Serial.println("Web factory reset done. Rebooting.");
  rebootDevice();
}

// Energy page (design 11.6). The table and notice are refreshed in place by /energy/rows.
void Portal::energyPage() {
  // The poll is not user activity, so the page still times out when left idle (design 11.4).
  const char* body =
      "<button type='button' class='btn bk' onclick='location.href=\"/menu\"'>Menu</button>"
      "<script>setInterval(function(){fetch('/energy/rows').then(function(r){return r.ok?r.text():null;})"
      ".then(function(t){if(t!==null)document.getElementById('eb').innerHTML=t;}).catch(function(){});},2000);</script>";
  if (!buildEnergyRows(live_, g_energyRows, sizeof(g_energyRows)) ||
      !fillEnergyPage("#1fa3ec", "Cooler Energy", energyNotice(live_), g_energyRows, body)) {
    sendText(500, "energy page buffer too small");
    return;
  }
  sendPage(g_energyHtml);
}

// Fragment for the live refresh: the notice and the table, placed inside #eb on the page.
void Portal::energyRows() {
  if (!buildEnergyRows(live_, g_energyRows, sizeof(g_energyRows))) {
    sendText(500, "energy rows buffer too small");
    return;
  }
  const int n = snprintf(g_energyHtml, sizeof(g_energyHtml), "%s<table>%s</table>", energyNotice(live_),
                         g_energyRows);
  if (n < 0 || static_cast<size_t>(n) >= sizeof(g_energyHtml)) {
    sendText(500, "energy rows buffer too small");
    return;
  }
  sendPage(g_energyHtml);
}

// Trend page (design 11.7). The page draws the graph from /trend/data and refreshes the summary from /trend/summary. The summary is built once per page load.
// Trend JSON and CSV are sent in chunks, so they need no full-size buffer.
constexpr char kTrendTemplate[] = R"HTML(<!doctype html><html><head><meta charset='utf-8'><meta name='viewport' content='width=device-width,initial-scale=1'><title>Cooler Trend</title><style>body{font-family:sans-serif;background:#1a1a1a;margin:0;padding:10px;}.c{max-width:500px;margin:0 auto;background:#fff;border-radius:6px;overflow:hidden;}h1{background:#1fa3ec;color:#fff;padding:8px 14px;margin:0;font-size:1.1em;font-weight:bold;}.bdy{padding:10px 14px;color:#555;font-size:.9em;}h2{font-size:1em;color:#555;margin:12px 0 4px;}table{width:100%%;border-collapse:collapse;font-size:.9em;}td{padding:4px;border-bottom:1px solid #eee;}td:first-child{font-weight:bold;color:#555;}th{text-align:left;color:#555;font-size:.85em;}th.n{text-align:right;}td.n{text-align:right;font-variant-numeric:tabular-nums;}select{padding:6px;border:2px solid #ccc;border-radius:4px;font-size:.95em;background:#fff;flex:1;min-width:0;}.s1{border-color:#1fa3ec;}.s2{border-color:#e65100;}.row{display:flex;gap:8px;align-items:center;margin:6px 0;}.zb{background:#fff;border:1px solid #888;border-radius:4px;padding:3px 5px;cursor:pointer;line-height:0;}.zl{flex:1;text-align:center;font-weight:bold;color:#555;}.lt{background:#1fa3ec;color:#fff;border:0;border-radius:4px;padding:8px 10px;font-size:.9em;cursor:pointer;}canvas{width:100%%;height:240px;display:block;touch-action:pan-y;background:#fafafa;border:1px solid #ddd;border-radius:4px;}input[type=range]{width:100%%;margin:6px 0;}.msg{background:#fff3cd;border:1px solid #ffc107;padding:8px;border-radius:4px;margin:6px 0;color:#555;font-size:.9em;}.btn{display:block;width:100%%;padding:11px;border:0;border-radius:4px;font-size:1em;font-family:inherit;cursor:pointer;margin:5px 0;color:#fff;text-align:center;text-decoration:none;box-sizing:border-box;}.bn{background:#1fa3ec;}.bk{background:#888;}</style></head><body><div class='c'><h1>Cooler Trend</h1><div class='bdy'>%s
<div class='row'><select id='c1' class='s1'><option value='0'>None</option><option value='1' selected>Temperature (&deg;C)</option><option value='2'>12 V (V)</option><option value='3'>Current (A)</option><option value='4'>Power (W)</option></select><select id='c2' class='s2'><option value='0' selected>None</option><option value='1'>Temperature (&deg;C)</option><option value='2'>12 V (V)</option><option value='3'>Current (A)</option><option value='4'>Power (W)</option></select></div>
<div class='row'><button class='zb' id='zo' title='Zoom out'><svg width='22' height='22' viewBox='0 0 24 24'><circle cx='10' cy='10' r='6' fill='none' stroke='#333' stroke-width='2'/><line x1='15' y1='15' x2='21' y2='21' stroke='#333' stroke-width='2.5'/><line x1='7' y1='10' x2='13' y2='10' stroke='#333' stroke-width='2'/></svg></button><span class='zl' id='sl'></span><button class='zb' id='zi' title='Zoom in'><svg width='22' height='22' viewBox='0 0 24 24'><circle cx='10' cy='10' r='6' fill='none' stroke='#333' stroke-width='2'/><line x1='15' y1='15' x2='21' y2='21' stroke='#333' stroke-width='2.5'/><line x1='7' y1='10' x2='13' y2='10' stroke='#333' stroke-width='2'/><line x1='10' y1='7' x2='10' y2='13' stroke='#333' stroke-width='2'/></svg></button><button class='lt' id='lt'>Latest</button></div>
<canvas id='g'></canvas>
<input type='range' id='sc' min='0' max='1000' value='1000'>
<h2>Summary</h2><div id='sum'>%s</div>
<div id='m' class='msg' style='display:none'></div>
<button class='btn bn' onclick="location.href='/log.csv'">Download CSV</button>
<button class='btn bk' onclick="location.href='/menu'">Menu</button>
</div></div>
<script>
var OK=%s;
var SP=[1,3,6,12,24,48],HR=3600,RET=172800,W0=46,W1=46,H0=8,H1=22;
// Smallest axis span per quantity (index = channel id: 1 temp, 2 volts, 3 current, 4 power), so flat traces stay readable.
var MINSPAN=[0,0.5,0.2,0.1,1];
var span=2,follow=true,end=0,now=0,data=null,busy=false,drag=null;
var cv=document.getElementById('g'),cx=cv.getContext('2d'),sc=document.getElementById('sc');
var c1=document.getElementById('c1'),c2=document.getElementById('c2');
function sec(){return SP[span]*HR;}
function msg(t){var m=document.getElementById('m');m.textContent=t;m.style.display=t?'block':'none';}
function clamp(){var lo=now-RET+sec();if(end>now)end=now;if(end<lo)end=lo;}
function syncUi(){document.getElementById('sl').textContent=SP[span]+' h';var lo=now-RET+sec(),d=now-lo;sc.value=d>0?Math.round(1000*(end-lo)/d):1000;}
function lab(t){var d=new Date((t+data.o)*1000),p=function(n){return('0'+n).slice(-2);};var hm=p(d.getUTCHours())+':'+p(d.getUTCMinutes());return sec()>=86400?(d.getUTCMonth()+1)+'/'+d.getUTCDate()+' '+hm:hm;}
function rng(pts,k,f,ch){if(!f)return null;var lo=1e300,hi=-1e300;for(var i=0;i<pts.length;i++){var v=pts[i][k];if(v===null)continue;v=v/f;if(v<lo)lo=v;if(v>hi)hi=v;}if(lo>hi)return null;var p=(hi-lo)*0.05;lo-=p;hi+=p;var m=MINSPAN[ch];if(hi-lo<m){var mid=(lo+hi)/2;lo=mid-m/2;hi=mid+m/2;}var s=hi-lo;return [lo,hi,s<1?2:s<10?1:0];}
function draw(){
 var W=cv.clientWidth,H=cv.clientHeight;cv.width=W;cv.height=H;
 cx.clearRect(0,0,W,H);cx.font='11px sans-serif';cx.textBaseline='middle';
 var pw=W-W0-W1,ph=H-H0-H1,s=sec(),x0=end-s,pts=data?data.p:[];
 if(!pts.length){cx.fillStyle='#555';cx.textAlign='left';cx.fillText('No data for this period',W0,H/2);return;}
 var r1=rng(pts,1,data.s1,+c1.value),r2=rng(pts,2,data.s2,+c2.value);
 function X(t){return W0+(t-x0)/s*pw;}
 function Y(v,r){return H0+ph-(v-r[0])/(r[1]-r[0])*ph;}
 cx.strokeStyle='#eee';cx.lineWidth=1;
 for(var g=0;g<=4;g++){var y=H0+ph*g/4;cx.beginPath();cx.moveTo(W0,y);cx.lineTo(W0+pw,y);cx.stroke();
  if(r1){cx.fillStyle='#1fa3ec';cx.textAlign='right';  cx.fillText((r1[1]-(r1[1]-r1[0])*g/4).toFixed(r1[2]),W0-4,y);}
    if(r2){cx.fillStyle='#e65100';cx.textAlign='left';cx.fillText((r2[1]-(r2[1]-r2[0])*g/4).toFixed(r2[2]),W0+pw+4,y);}}
 cx.fillStyle='#777';cx.textAlign='center';cx.textBaseline='top';
 for(var k=0;k<=4;k++){cx.fillText(lab(x0+s*k/4),W0+pw*k/4,H0+ph+4);}
 function plot(k,r,f,col){if(!r)return;cx.strokeStyle=col;cx.lineWidth=1.5;cx.beginPath();var pen=false;
  for(var i=0;i<pts.length;i++){var v=pts[i][k];if(v===null){pen=false;continue;}
   var x=X(pts[i][0]+150),y=Y(v/f,r);if(pen)cx.lineTo(x,y);else cx.moveTo(x,y);pen=true;}
  cx.stroke();}
 plot(1,r1,data.s1,'#1fa3ec');plot(2,r2,data.s2,'#e65100');
}
function load(auto){
 if(!OK||busy)return;busy=true;
 var u='/trend/data?ch1='+c1.value+'&ch2='+c2.value+'&span='+sec()+'&to='+(follow?0:Math.round(end))+(auto?'':'&u=1');
 fetch(u).then(function(r){if(!r.ok)throw new Error(r.status);return r.json();})
 .then(function(j){data=j;now=j.now;if(follow)end=now;clamp();msg('');syncUi();draw();})
 .catch(function(e){msg('Trend data not available ('+e.message+').');})
 .then(function(){busy=false;});
}
function zoom(d){var k=span+d;if(k<0||k>=SP.length)return;span=k;clamp();syncUi();load();}
function endDrag(){if(!drag)return;drag=null;if(end>=now)follow=true;load();}
cv.addEventListener('pointerdown',function(e){drag={x:e.clientX,e:end};follow=false;cv.setPointerCapture(e.pointerId);});
cv.addEventListener('pointermove',function(e){if(!drag)return;var pw=cv.clientWidth-W0-W1;end=drag.e-(e.clientX-drag.x)*sec()/pw;clamp();draw();});
cv.addEventListener('pointerup',endDrag);
cv.addEventListener('pointercancel',endDrag);
sc.addEventListener('input',function(){var lo=now-RET+sec(),d=now-lo;follow=(+sc.value>=1000);end=follow?now:lo+d*sc.value/1000;});
sc.addEventListener('change',function(){load();});
document.getElementById('zo').onclick=function(){zoom(1);};
document.getElementById('zi').onclick=function(){zoom(-1);};
document.getElementById('lt').onclick=function(){follow=true;load();};
c1.onchange=function(){load();};c2.onchange=function(){load();};
function sumLoad(){
 if(!OK)return;
 fetch('/trend/summary').then(function(r){if(!r.ok)throw new Error(r.status);return r.text();})
 .then(function(t){document.getElementById('sum').innerHTML=t;})
 .catch(function(){});
}
if(OK){load(true);sumLoad();setInterval(function(){if(follow)load(true);sumLoad();},30000);}
</script></body></html>)HTML";

char g_trendHtml[sizeof(kTrendTemplate) + 1024];
char g_trendSummary[640];

namespace {

// Spans the trend page offers, in hours (must match SP in kTrendTemplate).
constexpr uint32_t kTrendSpansHours[] = {1, 3, 6, 12, 24, 48};

// Parses a query value in [lo, hi]. Rejects empty text and anything that is not a decimal number.
bool parseRange(const String& text, uint64_t lo, uint64_t hi, unsigned long& out) {
  if (text.length() == 0) return false;
  uint64_t v = 0;
  for (size_t i = 0; i < text.length(); ++i) {
    const char c = text.charAt(i);
    if (c < '0' || c > '9') return false;
    v = v * 10 + static_cast<uint64_t>(c - '0');
    if (v > hi) return false;
  }
  if (v < lo) return false;
  out = static_cast<unsigned long>(v);
  return true;
}

// The span arrives in seconds (design 11.7), and must match one of the zoom presets.
bool parseSpan(const String& text, unsigned long& spanS) {
  unsigned long seconds = 0;
  if (!parseRange(text, 3600, 48ul * 3600ul, seconds)) return false;
  for (uint32_t h : kTrendSpansHours) {
    if (seconds == static_cast<unsigned long>(h) * 3600ul) {
      spanS = seconds;
      return true;
    }
  }
  return false;
}

// Output is batched into kHttpChunkBytes sends. A send per small piece (one trend point or CSV row) was slow on the softAP.
struct ChunkBuffer {
  WebServer* server;
  char buf[cfg::kHttpChunkBytes];
  size_t used;
  unsigned long calls;
  unsigned long bytes;
};

void sendRaw(ChunkBuffer* b, const char* data, size_t n) {
  b->server->sendContent(data, n);
  b->calls++;
  b->bytes += n;
}

void flushChunk(ChunkBuffer* b) {
  if (b->used > 0) {
    sendRaw(b, b->buf, b->used);
    b->used = 0;
  }
}

void bufferChunk(void* ctx, const char* data, size_t n) {
  ChunkBuffer* b = static_cast<ChunkBuffer*>(ctx);
  // CSV rows are read from flash one at a time, so the watchdog is fed on every piece.
  board_io::feedWatchdog();
  if (n >= sizeof b->buf) {
    flushChunk(b);
    sendRaw(b, data, n);
    return;
  }
  if (b->used + n > sizeof b->buf) {
    flushChunk(b);
  }
  memcpy(b->buf + b->used, data, n);
  b->used += n;
}

// One summary cell. A day with no minutes yet shows "--". Field 0 on time, 1 cycles, 2 min, 3 max.
void summaryCell(const logrec::Summary& s, int field, char* out, size_t n) {
  if (s.minutes == 0 || (field >= 2 && s.tempMinutes == 0)) {
    return;
  }
  switch (field) {
    case 0: snprintf(out, n, "%.1f%%", s.onPercent); break;
    case 1: snprintf(out, n, "%lu", static_cast<unsigned long>(s.cycles)); break;
    case 2: snprintf(out, n, "%.2f &deg;C", s.minTempCentiC / 100.0); break;
    default: snprintf(out, n, "%.2f &deg;C", s.maxTempCentiC / 100.0); break;
  }
}

// Today (so far) and Yesterday table (design 11.7). Returns false if it does not fit or a day cannot be read.
bool buildTrendSummary(const app::Live& live, const minute_log::Log& log, char* out, size_t size) {
  const tzone::Parsed zone = tzone::load(live.settings.tzIndex);
  const int64_t today = tzone::localDayIndex(static_cast<int64_t>(live.clockNow.unixtime()), zone);
  logrec::Summary cur{};
  logrec::Summary prev{};
  if (!log_export::daySummary(log, today, cur) || !log_export::daySummary(log, today - 1, prev)) {
    return false;
  }
  char cells[4][2][24];
  for (int f = 0; f < 4; ++f) {
    summaryCell(cur, f, cells[f][0], sizeof cells[f][0]);
    summaryCell(prev, f, cells[f][1], sizeof cells[f][1]);
  }
  const int n = snprintf(out, size,
                         "<table><tr><th></th><th class='n'>Today (so far)</th><th class='n'>Yesterday</th></tr>"
                         "<tr><td>On time</td><td class='n'>%s</td><td class='n'>%s</td></tr>"
                         "<tr><td>Cycles</td><td class='n'>%s</td><td class='n'>%s</td></tr>"
                         "<tr><td>Min temp</td><td class='n'>%s</td><td class='n'>%s</td></tr>"
                         "<tr><td>Max temp</td><td class='n'>%s</td><td class='n'>%s</td></tr>"
                         "</table>",
                         cells[0][0], cells[0][1], cells[1][0], cells[1][1], cells[2][0], cells[2][1],
                         cells[3][0], cells[3][1]);
  return n > 0 && static_cast<size_t>(n) < size;
}

}  // namespace

// Writes the pending partial batch first, so the trend, summary and CSV include the latest minutes (D-114).
void Portal::flushLog() {
  log_.flushPartial(live_.clockValid ? static_cast<uint32_t>(live_.clockNow.unixtime()) : 0u);
}

void Portal::trendPage() {
  const uint32_t t0 = millis();
  const bool ok = live_.clockValid;
  const char* notice = ok ? "" : "<div class='msg'>Clock not set. Set the clock to see the trend.</div>";
  if (!ok) {
    g_trendSummary[0] = '\0';
  } else if (!buildTrendSummary(live_, log_, g_trendSummary, sizeof g_trendSummary)) {
    snprintf(g_trendSummary, sizeof g_trendSummary, "<div class='msg'>Summary not available.</div>");
  }
  const int n = snprintf(g_trendHtml, sizeof g_trendHtml, kTrendTemplate, notice, g_trendSummary, ok ? "true" : "false");
  if (n < 0 || static_cast<size_t>(n) >= sizeof g_trendHtml) {
    sendText(500, "trend page buffer too small");
    return;
  }
  sendPage(g_trendHtml);
  if (cfg::kDiagTiming) Serial.printf("DIAG trendPage %lu ms\n", static_cast<unsigned long>(millis() - t0));
}

// Summary table only. The open Trend page calls this every 30 s so Today's values stay current (design 11.7).
void Portal::trendSummary() {
  if (!live_.clockValid) {
    server_.send(200, "text/html", "");
    return;
  }
  if (!buildTrendSummary(live_, log_, g_trendSummary, sizeof g_trendSummary)) {
    snprintf(g_trendSummary, sizeof g_trendSummary, "<div class='msg'>Summary not available.</div>");
  }
  server_.send(200, "text/html", g_trendSummary);
}

// Trend JSON for the page. A clock that is not valid has no meaningful times, so it is refused (D-118).
void Portal::trendData() {
  if (!live_.clockValid) {
    sendText(503, "Clock not set");
    return;
  }
  const uint32_t t0 = millis();
  unsigned long ch1 = 0;
  unsigned long ch2 = 0;
  unsigned long spanS = 0;
  unsigned long toS = 0;
  if (!parseRange(server_.arg("ch1"), 0, 4, ch1) || !parseRange(server_.arg("ch2"), 0, 4, ch2) ||
      !parseSpan(server_.arg("span"), spanS) || !parseRange(server_.arg("to"), 0, 0xFFFFFFFFull, toS)) {
    sendText(400, "bad trend request");
    return;
  }
  const uint32_t nowS = static_cast<uint32_t>(live_.clockNow.unixtime());
  const uint32_t endS = (toS == 0 || toS > nowS) ? nowS : static_cast<uint32_t>(toS);
  const uint32_t startS = endS > spanS ? endS - static_cast<uint32_t>(spanS) : 0u;
  const tzone::Parsed zone = tzone::load(live_.settings.tzIndex);
  server_.setContentLength(CONTENT_LENGTH_UNKNOWN);
  server_.send(200, "application/json", "");
  ChunkBuffer out{&server_, {}, 0, 0, 0};
  log_export::writeTrendJson(log_, zone, nowS, startS, endS, static_cast<uint8_t>(ch1),
                             static_cast<uint8_t>(ch2), bufferChunk, &out);
  flushChunk(&out);
  if (cfg::kDiagTiming) {
    Serial.printf("DIAG trendData %lu ms span %lu s, %lu sends, %lu bytes\n", static_cast<unsigned long>(millis() - t0),
                  spanS, out.calls, out.bytes);
  }
}

// Full log as CSV, sent as a download (design 11.7). Content-Disposition asks for a file save. The type is
// text/csv so iOS Safari keeps the .csv extension. The octet-stream type saved the file with no extension.
void Portal::logCsv() {
  const uint32_t t0 = millis();
  if (cfg::kDiagTiming) Serial.printf("DIAG DOWNLOAD start at %lu ms, control and logging paused\n", static_cast<unsigned long>(t0));
  flushLog();
  const tzone::Parsed zone = tzone::load(live_.settings.tzIndex);
  server_.sendHeader("Content-Disposition", "attachment; filename=\"cooler-log.csv\"");
  server_.sendHeader("Connection", "close");
  server_.setContentLength(CONTENT_LENGTH_UNKNOWN);
  server_.send(200, "text/csv", "");
  ChunkBuffer out{&server_, {}, 0, 0, 0};
  log_export::streamCsv(log_, zone, bufferChunk, &out);
  flushChunk(&out);
  if (cfg::kDiagTiming) {
    Serial.printf("DIAG DOWNLOAD done %lu ms, %lu sends, %lu bytes, page unblocked at %lu ms\n",
                  static_cast<unsigned long>(millis() - t0), out.calls, out.bytes,
                  static_cast<unsigned long>(millis()));
  }
}

// Typed RESET confirmation for one period, the same pattern as factory reset (design 11.2).
void Portal::energyConfirmPage() {
  const String key = server_.arg("p");
  const char* label = energyPeriodLabel(key);
  if (label == nullptr) {
    redirect("/energy");
    return;
  }
  const char* notice = server_.arg("bad") == "1" ? "<div class='msg'>Not reset: type RESET exactly.</div>" : "";
  char body[640];
  snprintf(body, sizeof body,
           "<p>Type RESET to clear the actual and no-control totals for %s. The other periods are not changed.</p>"
           "<form method='POST' action='/energy/reset' style='margin:0'>"
           "<input type='hidden' name='p' value='%s'>"
           "<input name='confirm' autocomplete='off' placeholder='Type RESET'>"
           "<button type='submit' class='btn br'>Reset %s</button></form>"
           "<button type='button' class='btn bk' onclick='location.href=\"/energy\"'>Back</button>",
           label, key.c_str(), label);
  if (!fillEnergyPage("#b00020", "Confirm energy reset", notice, "", body)) {
    sendText(500, "energy page buffer too small");
    return;
  }
  sendPage(g_energyHtml);
}

// The reset is applied in RAM and marked writeNow, so the 1 s energy task saves it to NVS at once.
// The reset stamp is UTC; 0 when the clock is not valid, which shows "not set".
void Portal::energyReset() {
  const String key = server_.arg("p");
  if (energyPeriodLabel(key) == nullptr) {
    redirect("/energy");
    return;
  }
  if (server_.arg("confirm") != "RESET") {
    redirect(("/energy/confirm?p=" + key + "&bad=1").c_str());
    return;
  }
  const uint32_t nowUtcS = live_.clockValid ? static_cast<uint32_t>(live_.clockNow.unixtime()) : 0u;
  if (key == "today") {
    energy::resetToday(live_.energyTotals, nowUtcS);
  } else if (key == "yesterday") {
    energy::resetYesterday(live_.energyTotals, nowUtcS);
  } else {
    energy::resetContinuous(live_.energyTotals, nowUtcS);
  }
  redirect("/energy");
}

// Exit choices are reached only from the menu, so Back returns there. A choice that does not match the
// pending changes goes back to the menu without a confirm page.
void Portal::exitConfirm() {
  const String reason = server_.arg("reason");
  const unsigned pending = pendingCount(live_);
  if (!exitChoiceAllowed(reason, pending)) {
    redirect("/menu");
    return;
  }
  const char* backUrl = "/menu";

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
    snprintf(text, sizeof(text), "Save %u changes and close the web access point?", pending);
  } else if (reason == "cancel") {
    title = "Cancel &amp; Exit?";
    reasonId = "cancel";
    btnClass = "bo";
    btnLabel = "Cancel &amp; Exit";
    snprintf(text, sizeof(text), "Discard %u unsaved changes and close the web access point?", pending);
  } else {
    snprintf(text, sizeof(text), "Close the web access point now?");
  }
  snprintf(g_exitConfirmHtml, sizeof(g_exitConfirmHtml), kExitConfirmPage, title, text, reasonId, btnClass,
           btnLabel, backUrl);
  sendPage(g_exitConfirmHtml);
}

// Menu page. Save and Cancel are enabled only with pending changes, and Exit only without them (design 11.7).
void Portal::menuPage() {
  const unsigned pending = pendingCount(live_);
  char exitRows[768];
  if (pending == 0) {
    snprintf(exitRows, sizeof(exitRows),
             "<button type='button' class='btn bg' disabled>Save &amp; Exit - no changes</button>"
             "<button type='button' class='btn bo' disabled>Cancel &amp; Exit - no changes</button>"
             "<button type='button' class='btn bn' onclick='location.href=\"/exit/confirm?reason=exit\"'>Exit</button>");
  } else {
    char count[16];
    if (pending == 1) {
      snprintf(count, sizeof(count), "1 change");
    } else {
      snprintf(count, sizeof(count), "%u changes", pending);
    }
    snprintf(exitRows, sizeof(exitRows),
             "<button type='button' class='btn bg' onclick='location.href=\"/exit/confirm?reason=save\"'>Save &amp; Exit - save %s</button>"
             "<button type='button' class='btn bo' onclick='location.href=\"/exit/confirm?reason=cancel\"'>Cancel &amp; Exit - discard %s</button>"
             "<button type='button' class='btn bn' disabled>Exit</button>",
             count, count);
  }
  if (snprintf(g_menuHtml, sizeof(g_menuHtml), kMenuTemplate, exitRows) >= static_cast<int>(sizeof(g_menuHtml))) {
    sendText(500, "menu buffer too small");
    return;
  }
  sendPage(g_menuHtml);
}

void Portal::aboutPage() {
  char link[256];
  if (cfg::kProjectUrl[0] == '\0') {
    snprintf(link, sizeof(link), "not set");
  } else {
    snprintf(link, sizeof(link), "<a href='%s'>%s</a>", cfg::kProjectUrl, cfg::kProjectUrl);
  }
  if (snprintf(g_aboutHtml, sizeof(g_aboutHtml),   kAboutTemplate, cfg::kProjectName, cfg::kFwVersion, link) >= static_cast<int>(sizeof(g_aboutHtml))) {
    sendText(500, "about buffer too small");
    return;
  }
  sendPage(g_aboutHtml);
}


void Portal::rebootDevice() {
  sendPage(kRebootPage);
  rebootPending_ = true;
  rebootAtMs_ = nowMs_ + cfg::kRebootDelayMs;
}

}  // namespace web_portal
