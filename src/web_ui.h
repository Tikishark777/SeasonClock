#pragma once
#include <Arduino.h>

static const char SEASON_UI[] PROGMEM = R"FESTIVEHTML(
<!doctype html><html lang="en"><head><meta charset="utf-8"><meta name="viewport" content="width=device-width,initial-scale=1">
<meta name="theme-color" content="#101418"><title>Season Clock</title>
<style>
:root{color-scheme:dark;--bg:#101418;--card:#191f25;--line:#2b343d;--ink:#f4f1ea;--muted:#98a4ad;--accent:#e3c58a;--field:#11161b}
*{box-sizing:border-box}[hidden]{display:none!important}
body{margin:0;background:var(--bg);color:var(--ink);font:16px/1.5 system-ui,-apple-system,"Segoe UI",sans-serif}
.wrap{max-width:620px;margin:auto;padding:0 16px}
header{display:flex;justify-content:space-between;align-items:center;gap:10px;padding:18px 0 10px}
h1{font-size:1.3rem;margin:0;letter-spacing:-.02em}
#status{font-size:12px;color:var(--muted);border:1px solid var(--line);border-radius:99px;padding:4px 11px}
#status.on{color:#9fd8a8;border-color:#3d6b48}
nav{position:sticky;top:0;z-index:2;background:var(--bg);border-bottom:1px solid var(--line)}
nav .wrap{display:flex;gap:2px}
nav button{flex:1;background:none;border:0;border-bottom:3px solid transparent;border-radius:0;color:var(--muted);padding:12px 2px;font-size:14px}
nav button[aria-selected=true]{color:var(--ink);border-bottom-color:var(--accent)}
main{padding-top:16px;padding-bottom:110px}
.card{background:var(--card);border:1px solid var(--line);border-radius:14px;padding:18px;margin-bottom:14px}
h2{font-size:12px;text-transform:uppercase;letter-spacing:.12em;color:var(--muted);margin:0 0 12px}
label{display:block;font-size:14px;font-weight:600;margin:12px 0 5px}
input,select,button{font:inherit}
input,select{width:100%;min-height:46px;padding:10px 12px;color:var(--ink);background:var(--field);border:1px solid var(--line);border-radius:10px}
input:focus-visible,select:focus-visible,button:focus-visible{outline:2px solid var(--accent);outline-offset:2px}
button{min-height:44px;padding:10px 16px;border:0;border-radius:10px;background:var(--accent);color:#1c160b;font-weight:700;cursor:pointer}
button.quiet{background:#28313a;color:var(--ink)}
button.wide{width:100%;margin-top:12px}
.two{display:grid;grid-template-columns:1fr 1fr;gap:12px}
.sw{display:flex;align-items:center;justify-content:space-between;gap:14px;font-weight:400;padding:11px 0;margin:0;border-top:1px solid var(--line)}
.sw b{display:block;font-size:15px}.sw small,p,.hint{color:var(--muted);font-size:13px;margin:6px 0 0}
.sw input{width:22px;height:22px;min-height:0;flex:none;accent-color:var(--accent)}
.hero{text-align:center;padding:26px 18px}
.hero .big{font-size:4.2rem;font-weight:800;line-height:1.05;color:var(--accent)}
.hero .name{font-size:1.35rem;font-weight:700}
dl{display:grid;grid-template-columns:auto 1fr;gap:8px 16px;margin:0;font-size:14px}dt{color:var(--muted)}dd{margin:0;text-align:right;overflow-wrap:anywhere}
.date-row{display:grid;grid-template-columns:1fr 1fr 80px;gap:8px;margin-top:8px}.date-row input:first-child{grid-column:1/-1}
.date-row{grid-template-columns:1fr 90px;margin-bottom:14px}
.msg{font-size:13px;color:var(--muted);margin-top:10px}.msg.bad{color:#f0a29a}
.setup{border-color:var(--accent)}
.result{display:block;width:100%;text-align:left;margin-top:6px;background:#28313a;color:var(--ink);font-weight:500}
details summary{cursor:pointer;color:var(--muted);font-size:14px}
#savebar{position:fixed;left:0;right:0;bottom:0;background:#151b20;border-top:1px solid var(--line);padding:12px 0 calc(12px + env(safe-area-inset-bottom))}
#savebar .wrap{display:flex;align-items:center;gap:12px}#displayMsg{flex:1;margin:0}
footer{color:var(--muted);font-size:12px;text-align:center;padding:14px}
@media(max-width:420px){.two{grid-template-columns:1fr}}
</style></head><body>
<header class="wrap"><h1>Season Clock</h1><span id="status">Connecting…</span></header>
<nav><div class="wrap" role="tablist">
<button type="button" role="tab" data-tab="home">Home</button><button type="button" role="tab" data-tab="holidays">Holidays</button><button type="button" role="tab" data-tab="screens">Screens</button><button type="button" role="tab" data-tab="clock">Clock</button><button type="button" role="tab" data-tab="wifi">Wi-Fi</button>
</div></nav>
<main class="wrap">

<section data-panel="home">
<div class="card hero"><p>Next celebration</p><div class="name" id="occasion">Waiting for the clock</div><div class="big" id="days">—</div><p id="eventDate"></p></div>
<div class="card"><h2>Weather</h2><p id="weather">Set your location on the Clock tab to see local weather.</p></div>
<div class="card"><h2>About this day</h2><p id="funFact">Choose your region on the Holidays tab.</p></div>
<div class="card"><h2>Your clock</h2><dl><dt>Time zone</dt><dd id="zone">UTC</dd><dt>Scene stage</dt><dd id="sceneStage">—</dd><dt>Address</dt><dd id="network">—</dd></dl></div>
</section>

<section data-panel="holidays">
<div class="card"><h2>Calendar</h2>
<label for="region">Country</label><select id="region"><option value="0">United States</option><option value="1">United Kingdom</option><option value="3">Canada</option><option value="2">Ireland</option><option value="4">Australia</option><option value="6">Germany</option><option value="7">Sweden</option><option value="8">Norway</option><option value="9">Denmark</option></select>
<label for="mode">What to count down to</label><select id="mode"><option value="1">The next holiday, automatically</option><option value="0">One holiday that I pick</option></select>
<div id="manualWrap"><label for="holiday">Holiday</label><select id="holiday"></select><label class="sw"><span><b>Include other countries</b><small>Adds their holidays to the list above</small></span><input type="checkbox" id="world"></label></div>
<label class="sw"><span><b>Religious and cultural days</b><small>Such as Ascension, Lucia and Good Friday</small></span><input type="checkbox" id="cultural"></label></div>
<div class="card"><h2>Add more holidays</h2><p>Tick the ones you celebrate. Dates run through 2035; Eid dates are estimates.</p><label class="sw"><span><b>Lunar New Year</b></span><input type="checkbox" id="x0"></label><label class="sw"><span><b>Diwali</b></span><input type="checkbox" id="x1"></label><label class="sw"><span><b>Hanukkah</b></span><input type="checkbox" id="x2"></label><label class="sw"><span><b>Eid al-Fitr</b></span><input type="checkbox" id="x3"></label><label class="sw"><span><b>Eid al-Adha</b></span><input type="checkbox" id="x4"></label></div>
<div class="card"><h2>My dates</h2><p>Up to three birthdays or anniversaries. They repeat every year.</p><div class="date-row"><input id="name0" maxlength="24" placeholder="Birthday, anniversary…" aria-label="Name of date 1"><select id="month0" aria-label="Month of date 1"><option value="0">—</option><option value="1">January</option><option value="2">February</option><option value="3">March</option><option value="4">April</option><option value="5">May</option><option value="6">June</option><option value="7">July</option><option value="8">August</option><option value="9">September</option><option value="10">October</option><option value="11">November</option><option value="12">December</option></select><input id="day0" type="number" min="1" max="31" placeholder="Day" aria-label="Day of date 1"></div><div class="date-row"><input id="name1" maxlength="24" placeholder="Birthday, anniversary…" aria-label="Name of date 2"><select id="month1" aria-label="Month of date 2"><option value="0">—</option><option value="1">January</option><option value="2">February</option><option value="3">March</option><option value="4">April</option><option value="5">May</option><option value="6">June</option><option value="7">July</option><option value="8">August</option><option value="9">September</option><option value="10">October</option><option value="11">November</option><option value="12">December</option></select><input id="day1" type="number" min="1" max="31" placeholder="Day" aria-label="Day of date 2"></div><div class="date-row"><input id="name2" maxlength="24" placeholder="Birthday, anniversary…" aria-label="Name of date 3"><select id="month2" aria-label="Month of date 3"><option value="0">—</option><option value="1">January</option><option value="2">February</option><option value="3">March</option><option value="4">April</option><option value="5">May</option><option value="6">June</option><option value="7">July</option><option value="8">August</option><option value="9">September</option><option value="10">October</option><option value="11">November</option><option value="12">December</option></select><input id="day2" type="number" min="1" max="31" placeholder="Day" aria-label="Day of date 3"></div></div>
</section>

<section data-panel="screens">
<div class="card"><h2>Theme</h2><label for="theme">Look of both screens</label><select id="theme"><option value="0">Classic</option><option value="1">Seasons</option></select><p>Seasons matches the TikiShark faceplate: a clean clock face, and a landscape that changes with the season and with day and night. The holiday’s own animation returns on the eve and the day.</p><label for="testSeason">Preview a season</label><select id="testSeason"><option value="-1">Off</option><option value="0">Spring</option><option value="1">Summer</option><option value="2">Autumn</option><option value="3">Winter</option></select></div>
<div class="card"><h2>Right screen</h2><div><div><label for="view">Shows</label><select id="view"><option value="0">Holiday scene</option><option value="1">Sun and Moon</option><option value="2">Year Wheel</option><option value="3">Next two occasions</option><option value="5">Weather</option><option value="4">My rotation</option></select></div></div><div id="periodWrap"><p style="margin-bottom:8px">Tick the views to include. They play in this order.</p><label class="sw"><span><b>Holiday scene</b></span><input type="checkbox" id="r0" checked></label><label class="sw"><span><b>Sun and Moon</b></span><input type="checkbox" id="r1" checked></label><label class="sw"><span><b>Year Wheel</b></span><input type="checkbox" id="r2" checked></label><label class="sw"><span><b>Next two occasions</b></span><input type="checkbox" id="r3" checked></label><label class="sw"><span><b>Weather</b></span><input type="checkbox" id="r4" checked></label><label for="period">Change every</label><select id="period"><option value="10">10 seconds</option><option value="15">15 seconds</option><option value="20">20 seconds</option><option value="30">30 seconds</option><option value="45">45 seconds</option><option value="60">60 seconds</option></select></div></div></div>
<div class="card"><h2>Scenery</h2><label class="sw"><span><b>Animation</b><small>Snow, lights, leaves and sparkles</small></span><input type="checkbox" id="motionEnabled"></label><label class="sw"><span><b>Seasonal scenery</b><small>When the next holiday is over 30 days away</small></span><input type="checkbox" id="seasonalScenes"></label></div>
<div class="card"><h2>Screen alignment</h2><p>Turn a picture slightly if a screen sits crooked in your housing. Right means clockwise. Press Save to see it.</p><div class="two"><div><label for="tiltLeft">Left screen</label><select id="tiltLeft"><option value="-10">10° left</option><option value="-9">9° left</option><option value="-8">8° left</option><option value="-7">7° left</option><option value="-6">6° left</option><option value="-5">5° left</option><option value="-4">4° left</option><option value="-3">3° left</option><option value="-2">2° left</option><option value="-1">1° left</option><option value="0" selected>Straight</option><option value="1">1° right</option><option value="2">2° right</option><option value="3">3° right</option><option value="4">4° right</option><option value="5">5° right</option><option value="6">6° right</option><option value="7">7° right</option><option value="8">8° right</option><option value="9">9° right</option><option value="10">10° right</option></select></div><div><label for="tiltRight">Right screen</label><select id="tiltRight"><option value="-10">10° left</option><option value="-9">9° left</option><option value="-8">8° left</option><option value="-7">7° left</option><option value="-6">6° left</option><option value="-5">5° left</option><option value="-4">4° left</option><option value="-3">3° left</option><option value="-2">2° left</option><option value="-1">1° left</option><option value="0" selected>Straight</option><option value="1">1° right</option><option value="2">2° right</option><option value="3">3° right</option><option value="4">4° right</option><option value="5">5° right</option><option value="6">6° right</option><option value="7">7° right</option><option value="8">8° right</option><option value="9">9° right</option><option value="10">10° right</option></select></div></div></div>
<div class="card"><h2>Night mode</h2><label class="sw"><span><b>Turn down at night</b><small>Both screens, between the times below</small></span><input type="checkbox" id="nightOn"></label><div class="two"><div><label for="nightStart">From</label><input id="nightStart" type="time" value="22:00"></div><div><label for="nightEnd">Until</label><input id="nightEnd" type="time" value="07:00"></div></div><label for="nightLevel">At night</label><select id="nightLevel"><option value="0">Dim</option><option value="1">Very dim</option><option value="2">Screens black</option></select></div>
<div class="card"><details><summary>Preview a scene stage (testing)</summary><label for="testStage">Stage</label><select id="testStage"><option value="-1">Off: follow the calendar</option><option value="0">30+ days before</option><option value="1">30 to 8 days before</option><option value="2">Final week</option><option value="3">The day before</option><option value="4">The day itself</option></select><p>Changes the artwork only, not the countdown. Turns off after a restart.</p></details></div>
</section>

<section data-panel="clock">
<div id="locStep" class="card setup" hidden><h2>Step 2 of 2</h2>Find your city so the clock shows the right time and weather.</div>
<div class="card"><h2>Location</h2><p>Current: <b id="place">Not set</b></p><label for="searchQuery">Find your city</label><input id="searchQuery" placeholder="e.g. Seattle"><button id="search" class="quiet wide" type="button">Search</button><div id="results"></div>
<details style="margin-top:12px"><summary>Enter coordinates instead</summary><form id="location"><label for="site">Name</label><input id="site" maxlength="30"><div class="two"><div><label for="lat">Latitude</label><input id="lat" type="number" min="-90" max="90" step="any" required></div><div><label for="lon">Longitude</label><input id="lon" type="number" min="-180" max="180" step="any" required></div></div><button type="submit" class="quiet wide">Save location</button></form></details><div id="locMsg" class="msg" role="status"></div></div>
<div class="card"><h2>Left screen</h2><label for="tzMode">Time zone</label><select id="tzMode"><option value="0">Automatic from location</option><option value="1">US / Canada · Pacific (PST/PDT)</option><option value="2">US / Canada · Mountain (MST/MDT)</option><option value="3">US / Canada · Central (CST/CDT)</option><option value="4">US / Canada · Eastern (EST/EDT)</option><option value="5">Alaska (AKST/AKDT)</option><option value="6">Arizona (MST, no DST)</option><option value="7">Hawaii (HST)</option><option value="8">United Kingdom (GMT/BST)</option><option value="9">Ireland (GMT/IST)</option><option value="10">Central Europe (CET/CEST)</option><option value="11">Eastern Europe (EET/EEST)</option><option value="12">Australia · Sydney/Melbourne (AEST/AEDT)</option><option value="13">Australia · Queensland (AEST)</option><option value="14">New Zealand (NZST/NZDT)</option><option value="15">India (IST)</option><option value="16">Japan (JST)</option><option value="17">China (CST)</option><option value="18">UTC</option></select><div class="two"><div><label for="clock24">Time format</label><select id="clock24"><option value="0">12-hour</option><option value="1">24-hour</option></select></div><div><label for="date">Date format</label><select id="date"><option value="0">MM/DD/YYYY</option><option value="1">DD/MM/YYYY</option><option value="2">YYYY-MM-DD</option></select></div></div><label for="tempUnit">Temperature</label><select id="tempUnit"><option value="0">Automatic for your country</option><option value="1">Fahrenheit</option><option value="2">Celsius</option></select><label class="sw" style="margin-top:14px"><span><b>Seconds ring</b><small>Lights up around the edge of the dial</small></span><input type="checkbox" id="seconds"></label></div>
</section>

<section data-panel="wifi">
<div id="wifiStep" class="card setup" hidden><h2>Step 1 of 2</h2>Connect the clock to your home Wi-Fi.</div>
<div class="card"><h2>Home Wi-Fi</h2><button type="button" id="scan" class="quiet wide" style="margin-top:0">Scan for networks</button><label for="networks">Networks found</label><select id="networks"><option value="">Scan first, or type the name below</option></select>
<form id="wifi"><label for="ssid">Network name</label><input id="ssid" required maxlength="32" autocomplete="off"><label for="wifiPassword">Password</label><input id="wifiPassword" type="password" maxlength="63"><button type="submit" class="wide">Connect</button></form><div id="wifiMsg" class="msg" role="status">2.4 GHz networks only.</div></div>
<div class="card"><h2>Can't reach the clock?</h2><p>Join the <b>SeasonClock-Setup</b> network and open <b>http://192.168.4.1/</b>. The password is different on every clock. It appears on the right screen whenever the clock can't get on your Wi-Fi.</p></div>
<div class="card"><h2>Settings password</h2><p id="lockState">No password set.</p><form id="lock"><label for="pagePassword">New password</label><input id="pagePassword" type="password" minlength="6" maxlength="32" autocomplete="new-password" placeholder="At least 6 characters"><button type="submit" class="wide">Set password</button></form><button type="button" id="unlock" class="quiet wide" hidden>Remove password</button><p>Sign in with the name <b>clock</b>. Forgot it? Hold the BOOT button on the ESP32 for five seconds.</p><div id="lockMsg" class="msg" role="status"></div></div>
</section>
<footer>Season Clock v1.2.0 · John Christensen (@Tikishark777)</footer>
</main>
<div id="savebar" hidden><div class="wrap"><div id="displayMsg" class="msg" role="status">Unsaved changes</div><button id="apply" type="button">Save</button></div></div>
<script>
const $=x=>document.getElementById(x);
const form=x=>new URLSearchParams(x);
async function api(url,options){const r=await fetch(url,{...options,headers:{...options?.headers,'X-Clock':'1'}}),txt=await r.text();let j;try{j=JSON.parse(txt)}catch{throw Error('Unexpected response (HTTP '+r.status+')')}if(!r.ok||j.error)throw Error(j.error||'HTTP '+r.status);return j}
function note(id,msg,bad=false){$(id).textContent=msg;$(id).classList.toggle('bad',bad)}
function show(tab){for(const p of document.querySelectorAll('[data-panel]'))p.hidden=p.dataset.panel!==tab;for(const b of document.querySelectorAll('[data-tab]'))b.setAttribute('aria-selected',b.dataset.tab===tab);window.scrollTo(0,0)}
for(const b of document.querySelectorAll('[data-tab]'))b.onclick=()=>show(b.dataset.tab);
show('home');
let loadedHolidays=[];
function toggleMode(){$('manualWrap').hidden=$('mode').value==='1';$('periodWrap').hidden=$('view').value!=='4'}
function rotation(){let v=0;for(let i=0;i<5;i++)if($('r'+i).checked)v|=1<<i;return v}
function extras(){let v=0;for(let i=0;i<5;i++)if($('x'+i).checked)v|=1<<i;return v}
function updateHolidayOptions(){
  const region=Number($('region').value),world=$('world').checked,previous=$('holiday').value;
  $('holiday').replaceChildren();
  for(const item of loadedHolidays){
    const allowed=item.extra?(extras()&item.extra):(world || item.custom || (Number(item.regions)&(1<<region))) && ($('cultural').checked || !item.cultural);
    if(!allowed)continue;
    const opt=document.createElement('option');opt.value=item.id;
    opt.textContent=item.name||'Custom occasion';$('holiday').append(opt);
  }
  if([...$('holiday').options].some(x=>x.value===previous))$('holiday').value=previous;
  else if($('holiday').options.length)$('holiday').selectedIndex=0;
}
$('mode').addEventListener('change',toggleMode);
$('view').addEventListener('change',toggleMode);
$('region').addEventListener('change',updateHolidayOptions);
$('world').addEventListener('change',updateHolidayOptions);
$('cultural').addEventListener('change',updateHolidayOptions);
for(let i=0;i<5;i++)$('x'+i).addEventListener('change',updateHolidayOptions);
let initial=true,dirty=false;
function fill(d){
  $('site').value=d.site||'';$('lat').value=d.locationSet?d.lat:'';$('lon').value=d.locationSet?d.lon:'';
  // A country saved by an older version may no longer be offered.
  $('region').value=d.region??0;const dropped=$('region').selectedIndex<0;if(dropped)$('region').value=0;
  $('mode').value=d.autoHoliday?'1':'0';loadedHolidays=d.holidays||[];$('world').checked=!!d.showWorldwide;
  $('seasonalScenes').checked=d.seasonalScenes!==false;$('motionEnabled').checked=d.motionEnabled!==false;$('cultural').checked=d.includeObservances!==false;
  for(let i=0;i<5;i++)$('r'+i).checked=!!((d.rotation??31)&(1<<i));
  for(let i=0;i<5;i++)$('x'+i).checked=!!((d.extras||0)&(1<<i));
  $('nightOn').checked=!!d.nightOn;$('nightStart').value=d.nightStart||'22:00';$('nightEnd').value=d.nightEnd||'07:00';$('nightLevel').value=d.nightLevel??0;$('tiltLeft').value=d.tiltLeft??0;$('tiltRight').value=d.tiltRight??0;
  updateHolidayOptions();if([...$('holiday').options].some(x=>x.value===String(d.holiday??0)))$('holiday').value=d.holiday??0;
  $('view').value=d.view??0;$('tempUnit').value=d.tempUnit??0;$('testStage').value=d.testStage??-1;$('theme').value=d.theme??0;$('testSeason').value=d.testSeason??-1;$('period').value=d.rotateSeconds??20;$('clock24').value=d.clock24?'1':'0';$('tzMode').value=d.tzMode??0;$('date').value=d.dateFormat??0;$('seconds').checked=!!d.seconds;
  for(let i=0;i<3;i++){const c=d.custom?.[i]||{};$('name'+i).value=c.name||'';$('month'+i).value=c.month||0;$('day'+i).value=c.day||''}
  toggleMode();
  if(dropped){setDirty(true);note('displayMsg','Please choose your country on the Holidays tab, then save.')}
}
function setDirty(on){dirty=on;$('savebar').hidden=!on}
async function refresh(){try{
  const d=await api('/api/config'),online=d.wifi==='connected';
  $('status').textContent=online?'Connected':'Setup mode';$('status').classList.toggle('on',online);
  $('network').textContent='http://'+(online?d.homeIp:'192.168.4.1')+'/';
  $('occasion').textContent=d.nextName||'Waiting for the time';
  $('days').textContent=d.daysLeft===undefined?'—':d.daysLeft===0?'Today!':d.daysLeft;
  $('eventDate').textContent=d.daysLeft===undefined?'':(d.daysLeft>0?(d.daysLeft===1?'day to go · ':'days to go · '):'')+d.nextDate;
  $('zone').textContent=d.tzMode===0&&!d.autoZoneReady?'UTC (set your location)':d.tzAbbr||'UTC';
  $('funFact').textContent=d.funFact||'Choose your region on the Holidays tab.';
  $('sceneStage').textContent=d.sceneDescription||'—';
  const w=d.weather;
  $('weather').textContent=w?w.temp+'°'+w.unit+' · '+w.text.toLowerCase()+' · high '+w.high+'°, low '+w.low+'° · rain '+w.rain+'%':d.locationSet?'Waiting for the next weather update.':'Set your location on the Clock tab to see local weather.';
  $('lockState').textContent=d.locked?'This page is password protected.':'No password set. Anyone on your network can change settings.';
  $('unlock').hidden=!d.locked;
  $('place').textContent=d.locationSet?(d.site||d.lat+', '+d.lon):'Not set';
  $('wifiStep').hidden=online;$('locStep').hidden=!online||d.locationSet;
  if(initial){fill(d);initial=false;show(!online?'wifi':!d.locationSet?'clock':'home')}
}catch(e){$('status').textContent='Not reachable';$('status').classList.remove('on')}}
async function saveLocation(){try{const d=await api('/api/location',{method:'POST',body:form({site:$('site').value,lat:$('lat').value,lon:$('lon').value})});note('locMsg',d.message);await refresh()}catch(e){note('locMsg',e.message,true)}}
// Anything on these tabs is stored by the Save button.
for(const id of ['region','mode','holiday','world','cultural','view','period','motionEnabled','seasonalScenes','testStage','theme','testSeason','tzMode','tempUnit','r0','r1','r2','r3','r4','x0','x1','x2','x3','x4','nightOn','nightStart','nightEnd','nightLevel','tiltLeft','tiltRight','clock24','date','seconds','name0','month0','day0','name1','month1','day1','name2','month2','day2'])
  $(id).addEventListener('input',()=>{setDirty(true);note('displayMsg','Unsaved changes')});
async function setPassword(value){try{const d=await api('/api/password',{method:'POST',body:form({password:value})});$('pagePassword').value='';note('lockMsg',d.message);if(value)setTimeout(()=>location.reload(),2500);else await refresh()}catch(e){note('lockMsg',e.message,true)}}
$('lock').onsubmit=e=>{e.preventDefault();setPassword($('pagePassword').value)};
$('unlock').onclick=()=>setPassword('');
$('scan').onclick=async()=>{note('wifiMsg','Scanning Wi-Fi…');try{const d=await api('/api/scan');const list=$('networks');list.replaceChildren();const blank=document.createElement('option');blank.value='';blank.textContent='Select network';list.append(blank);let seen=new Set();for(const n of d.networks||[]){if(!n.ssid||seen.has(n.ssid))continue;seen.add(n.ssid);const op=document.createElement('option');op.value=n.ssid;op.textContent=n.ssid+' ('+n.rssi+' dBm)';list.append(op)}note('wifiMsg','Found '+seen.size+' networks. Select yours and enter its password.')}catch(e){note('wifiMsg',e.message,true)}};
$('networks').onchange=()=>{if($('networks').value)$('ssid').value=$('networks').value};
$('wifi').onsubmit=async e=>{e.preventDefault();try{const d=await api('/api/wifi',{method:'POST',body:form({ssid:$('ssid').value,password:$('wifiPassword').value})});note('wifiMsg',d.message)}catch(e){note('wifiMsg',e.message,true)}};
$('search').onclick=async()=>{const q=$('searchQuery').value.trim();if(q.length<2){note('locMsg','Enter a city name.',true);return}const pane=$('results');pane.textContent='Searching cities…';try{const r=await fetch('https://geocoding-api.open-meteo.com/v1/search?name='+encodeURIComponent(q)+'&count=6&language=en&format=json');if(!r.ok)throw Error('City search unavailable');const d=await r.json();pane.replaceChildren();for(const item of d.results||[]){const place=[item.name,item.admin1,item.country].filter(Boolean).join(', ');const btn=document.createElement('button');btn.className='result';btn.type='button';btn.textContent=place;btn.onclick=()=>{$('site').value=place.slice(0,30);$('lat').value=item.latitude;$('lon').value=item.longitude;pane.replaceChildren();saveLocation()};pane.append(btn)}if(!(d.results||[]).length)pane.textContent='No results. Enter coordinates manually.'}catch(e){pane.textContent='City search unavailable. You can enter coordinates manually.'}};
$('location').onsubmit=e=>{e.preventDefault();saveLocation()};
$('apply').onclick=async()=>{const args={tiltLeft:$('tiltLeft').value,tiltRight:$('tiltRight').value,region:$('region').value,holiday:$('holiday').value,autoHoliday:$('mode').value,showWorldwide:$('world').checked?'1':'0',seasonalScenes:$('seasonalScenes').checked?'1':'0',motionEnabled:$('motionEnabled').checked?'1':'0',includeObservances:$('cultural').checked?'1':'0',testStage:$('testStage').value,theme:$('theme').value,testSeason:$('testSeason').value,view:$('view').value,tempUnit:$('tempUnit').value,extras:extras(),rotation:rotation(),nightOn:$('nightOn').checked?'1':'0',nightStart:$('nightStart').value,nightEnd:$('nightEnd').value,nightLevel:$('nightLevel').value,rotateSeconds:$('period').value,clock24:$('clock24').value,tzMode:$('tzMode').value,dateFormat:$('date').value,seconds:$('seconds').checked?'1':'0'};for(let i=0;i<3;i++){args['name'+i]=$('name'+i).value;args['month'+i]=$('month'+i).value||'0';args['day'+i]=$('day'+i).value||'0'}note('displayMsg','Saving…');try{const d=await api('/api/display',{method:'POST',body:form(args)});note('displayMsg','Saved');dirty=false;setTimeout(()=>{if(!dirty)setDirty(false)},1500);await refresh()}catch(e){note('displayMsg',e.message,true)}};
refresh();setInterval(refresh,15000);
</script></body></html>
)FESTIVEHTML";
