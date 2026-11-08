#include "web_portal.h"

#include <Arduino.h>
#include <WiFi.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "board_io.h"
#include "clock_set.h"
#include "config.h"
#include "energy.h"
#include "faults.h"
#include "local_time.h"
#include "secrets.h"
#include "settings.h"
#include "timezone.h"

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

// Menu page. %s is the exit button block, built by Portal::menuPage() from the pending change count.
constexpr char kMenuTemplate[] = R"HTML(<!doctype html><html><head><meta charset='utf-8'><meta name='viewport' content='width=device-width,initial-scale=1'><title>Cooler Menu</title><style>body{font-family:sans-serif;background:#1a1a1a;margin:0;padding:10px;}.c{max-width:500px;margin:0 auto;background:#fff;border-radius:6px;overflow:hidden;}h1{background:#1fa3ec;color:#fff;padding:8px 14px;margin:0;font-size:1.1em;font-weight:bold;}.bdy{padding:10px 14px;}.btn{display:block;width:100%%;padding:11px;border:0;border-radius:4px;font-size:1em;font-family:inherit;cursor:pointer;margin:5px 0;color:#fff;text-align:center;text-decoration:none;box-sizing:border-box;}.bn{background:#1fa3ec;}.bk{background:#888;}.bg{background:#2e7d32;}.bo{background:#e65100;}.btn:disabled{background:#cfcfcf;color:#777;cursor:not-allowed;}</style></head><body><div class='c'><h1>Cooler Menu</h1><div class='bdy'>
<button type='button' class='btn bn' onclick='location.href="/main"'>Main</button>
<button type='button' class='btn bn' onclick='location.href="/temp"'>Temperature</button>
<button type='button' class='btn bn' onclick='location.href="/clock"'>Clock</button>
<button type='button' class='btn bn' onclick='location.href="/energy"'>Energy</button>
<button type='button' class='btn bn' onclick='location.href="/system"'>System</button>
<button type='button' class='btn bn' onclick='location.href="/about"'>About</button>
%s
</div></div></body></html>)HTML";

// About page. %s fields: project name, firmware version, last build, project link (raw HTML).
constexpr char kAboutTemplate[] = R"HTML(<!doctype html><html><head><meta charset='utf-8'><meta name='viewport' content='width=device-width,initial-scale=1'><title>Cooler About</title><style>body{font-family:sans-serif;background:#1a1a1a;margin:0;padding:10px;}.c{max-width:500px;margin:0 auto;background:#fff;border-radius:6px;overflow:hidden;}h1{background:#1fa3ec;color:#fff;padding:8px 14px;margin:0;font-size:1.1em;font-weight:bold;}.bdy{padding:10px 14px;}table{width:100%%;border-collapse:collapse;font-size:.9em;}td{padding:5px 4px;border-bottom:1px solid #eee;vertical-align:top;}td:first-child{font-weight:bold;color:#555;width:40%%;}a{word-break:break-all;}.btn{display:block;width:100%%;padding:11px;border:0;border-radius:4px;font-size:1em;font-family:inherit;cursor:pointer;margin:5px 0;color:#fff;text-align:center;text-decoration:none;box-sizing:border-box;}.bn{background:#1fa3ec;}.bk{background:#888;}</style></head><body><div class='c'><h1>Cooler About</h1><div class='bdy'>
<table>
<tr><td>Project</td><td>%s</td></tr>
<tr><td>Firmware version</td><td>%s</td></tr>
<tr><td>Last build</td><td>%s</td></tr>
<tr><td>Project link</td><td>%s</td></tr>
</table>
<button type='button' class='btn bk' onclick='location.href="/menu"'>Menu</button>
</div></div></body></html>)HTML";

// Main status page: same markup and CSS as the matrix clock pages.
constexpr char kMainPage[] = R"HTML(<!doctype html><html><head><meta charset='utf-8'><meta name='viewport' content='width=device-width,initial-scale=1'><title>Cooler Main</title><style>body{font-family:sans-serif;background:#1a1a1a;margin:0;padding:10px;}.c{max-width:500px;margin:0 auto;background:#fff;border-radius:6px;overflow:hidden;}h1{background:#1fa3ec;color:#fff;padding:8px 14px;margin:0;font-size:1.1em;font-weight:bold;}h2{color:#333;margin:14px 14px 4px;font-size:.95em;border-bottom:1px solid #ddd;padding-bottom:4px;}.bdy{padding:10px 14px;}table{width:100%;border-collapse:collapse;font-size:.9em;}td{padding:5px 4px;border-bottom:1px solid #eee;}td:first-child{font-weight:bold;color:#555;width:44%;}.btn{display:block;width:100%;padding:11px;border:0;border-radius:4px;font-size:1em;font-family:inherit;cursor:pointer;margin:5px 0;color:#fff;text-align:center;text-decoration:none;box-sizing:border-box;}.bn{background:#1fa3ec;}.bk{background:#888;}.bg{background:#2e7d32;}.msg{background:#fff3cd;border:1px solid #ffc107;padding:8px;border-radius:4px;margin:6px 0;color:#555;font-size:.9em;}</style></head><body><div class='c'><h1>Cooler Main</h1><div class='bdy'>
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
    if (!addEnergyCells(j, r.period->actualWh) || !addEnergyCells(j, r.period->noControlWh) ||
        !addEnergyCells(j, r.period->noControlWh - r.period->actualWh)) {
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
               ClockRtc& clock)
    : live_(live), session_(session), store_(store), clock_(clock), server_(cfg::kWebPort) {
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
    ESP.restart();
  }

  // Clients joining or leaving count as activity; the last one leaving closes the AP.
  if (running_) session_.setStationCount(WiFi.softAPgetStationNum(), nowMs);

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

// About page. The build stamp is the compile time of this file, so it changes when this file is rebuilt.
void Portal::aboutPage() {
  char build[32];
  snprintf(build, sizeof(build), "%s %s", __DATE__, __TIME__);
  char link[256];
  if (cfg::kProjectUrl[0] == '\0') {
    snprintf(link, sizeof(link), "not set");
  } else {
    snprintf(link, sizeof(link), "<a href='%s'>%s</a>", cfg::kProjectUrl, cfg::kProjectUrl);
  }
  if (snprintf(g_aboutHtml, sizeof(g_aboutHtml), kAboutTemplate, cfg::kProjectName, cfg::kFwVersion, build,
               link) >= static_cast<int>(sizeof(g_aboutHtml))) {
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
