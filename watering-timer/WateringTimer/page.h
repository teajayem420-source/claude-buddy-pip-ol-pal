#pragma once
static const char PAGE[] PROGMEM = R"HTML(<!DOCTYPE html>
<html lang="en"><head><meta charset="utf-8">
<meta name="viewport" content="width=device-width,initial-scale=1,viewport-fit=cover">
<meta name="theme-color" content="#17694a"><meta name="mobile-web-app-capable" content="yes">
<meta name="apple-mobile-web-app-capable" content="yes"><meta name="apple-mobile-web-app-title" content="Watering">
<link rel="manifest" href="/manifest.json"><link rel="icon" href="/icon.png"><link rel="apple-touch-icon" href="/icon.png">
<title>Watering timer</title>
<style>
:root{color-scheme:light dark;--bg:#f3f5f1;--card:#fff;--ink:#1c2a22;--dim:#5b6a61;--line:#d5dcd5;--go:#17694a;--on:#fff;--bad:#a3341f}
@media(prefers-color-scheme:dark){:root{--bg:#131a16;--card:#1c2620;--ink:#e6eee8;--dim:#9cada2;--line:#34423a;--go:#63c79a;--on:#0c1a13;--bad:#f08c74}}
*{box-sizing:border-box}
body{margin:0;background:var(--bg);color:var(--ink);font:16px/1.45 system-ui,sans-serif}
main{max-width:1000px;margin:auto;padding:16px}
header{display:flex;flex-wrap:wrap;gap:8px 16px;align-items:center;margin-bottom:16px}
h1{font-size:1.3rem;margin:0}#clock{color:var(--dim);font-variant-numeric:tabular-nums;flex:1}
#zones{display:grid;grid-template-columns:repeat(auto-fit,minmax(min(100%,400px),1fr));gap:16px;align-items:start}
.zone{background:var(--card);border:1px solid var(--line);border-radius:8px;padding:16px}
.zone.open{border-color:var(--go);box-shadow:inset 0 3px var(--go)}
h2{font-size:1.1rem;margin:0}.status{color:var(--dim);margin:0 0 12px}.open .status{color:var(--go);font-weight:600}
.row{display:flex;flex-wrap:wrap;gap:8px;align-items:center;margin:8px 0}
button,input,select{font:inherit;color:inherit;background:transparent;border:1px solid var(--line);border-radius:6px;min-height:44px;padding:6px 10px}
button{cursor:pointer}.main{background:var(--go);border-color:var(--go);color:var(--on)}
select option{color:#1c2a22;background:#fff}
input[type=number]{width:5.5em}input[type=checkbox]{min-height:0;width:20px;height:20px;accent-color:var(--go)}
input.rm{width:3.8em}input[type=time]{padding:6px 4px;width:112px}
:focus-visible{outline:2px solid var(--go);outline-offset:2px}
fieldset{border:0;padding:0;margin:12px 0}legend{font-weight:600;padding:0}
.days label{display:flex;flex-direction:column;align-items:center;font-size:.85rem;min-width:34px}
summary{cursor:pointer;min-height:44px;display:flex;align-items:center;color:var(--go)}
.slot{border-top:1px solid var(--line);padding:8px 0}.opt{display:flex;gap:8px;align-items:center;min-height:40px}.moist{font-size:1.25rem;font-weight:600;margin:0 0 8px;font-variant-numeric:tabular-nums}[hidden]{display:none}.hint{color:var(--dim);font-size:.88rem;margin:4px 0}#msg{min-height:1.5em;margin:0 0 8px}.bad{color:var(--bad)}
main{padding:max(16px,env(safe-area-inset-top)) max(16px,env(safe-area-inset-right)) max(16px,env(safe-area-inset-bottom)) max(16px,env(safe-area-inset-left))}
#dash{display:grid;grid-template-columns:repeat(auto-fill,minmax(min(100%,158px),1fr));gap:12px}
.w{background:var(--card);border:1px solid var(--line);border-radius:8px;padding:12px;display:flex;flex-direction:column;gap:4px;min-width:0}
.w.off{opacity:.55}.w.live{border-color:var(--go);box-shadow:inset 0 3px var(--go)}
.w h3{font-size:.95rem;margin:0;overflow-wrap:anywhere}.w .v{font-size:1.7rem;font-weight:600;line-height:1.15}.w .n{color:var(--dim);font-size:.85rem;flex:1;overflow-wrap:anywhere}
.m{position:relative;height:10px;border-radius:4px;background:var(--line);margin:4px 0}.m i{display:block;height:100%;border-radius:4px;background:var(--go);width:0}
.m b{position:absolute;top:-3px;width:2px;height:16px;background:var(--ink)}.w .ed{display:flex;gap:4px}.w .ed button{flex:1;padding:6px 2px}
#wx{margin-bottom:16px}#wx .big{font-size:2.6rem;font-weight:600;line-height:1.1;margin:4px 0}#wx dl{display:grid;grid-template-columns:repeat(auto-fill,minmax(130px,1fr));gap:12px;margin:12px 0 0}
#wx dt{color:var(--dim);font-size:.85rem}#wx dd{margin:0;font-size:1.15rem;font-weight:600;font-variant-numeric:tabular-nums}#wx dd small{display:block;color:var(--dim);font-weight:400;font-size:.8rem}
#login{max-width:360px;margin:12vh auto}#login input{width:100%;margin:4px 0 12px}
.offline #app button{opacity:.45;pointer-events:none}
</style></head><body><main>
<form id="login" hidden><h1>Watering timer</h1><p id="lmsg" role="alert" class="bad"></p>
<input type="text" name="username" autocomplete="username" value="watering" hidden>
<label>Password<input type="password" name="password" autocomplete="current-password" required></label>
<button class="main">Sign in</button></form><div id="app" hidden>
<header><h1>Watering timer</h1><span id="clock">Connecting…</span><button id="pause">Stop all watering</button></header>
<p id="msg" role="status"></p>
<section id="wx" class="zone"><h2>Current weather</h2><p class="big"></p><p class="hint"></p><dl></dl></section>
<section aria-label="Widgets"><div id="dash"></div><div class="row"><button id="dedit" aria-pressed="false">Edit widgets</button><button id="pip" hidden>Floating window</button></div></section><form id="light" class="zone" style="margin-bottom:16px"><h2>Sunlight</h2><p class="status" id="lux"></p>
<div class="row"><label><input type="checkbox" name="hold"> Protect overhead zones from sun</label></div>
<div class="row">Overhead hours <input type="time" name="es" aria-label="Overhead from" required> to <input type="time" name="ee" aria-label="Overhead until" required></div>
<div class="row"><label><input type="checkbox" name="uv"> UV sensor fitted.</label><label>Max UV index <input type="number" name="muv" min="0.5" max="15" step="0.1" required></label></div>
<div class="row"><label>Too harsh above <input type="number" name="max" min="100" max="100000" required style="width:6.5em"> lux</label><button class="main">Save sun settings</button></div></form>
<form id="drought" class="zone" style="margin-bottom:16px"><h2>Drought restrictions</h2><p class="status" id="dstat"></p>
<div class="row"><button type="button" id="dtoggle" class="main"></button></div>
<details><summary>Restriction rules</summary>
<fieldset class="days"><legend>Allowed days</legend><div class="row" id="ddays"></div></fieldset>
<div class="row"><label>Dates <select name="parity"><option value="0">odd and even</option><option value="1">odd only</option><option value="2">even only</option></select></label></div>
<fieldset><legend>Allowed hours</legend><div class="row"><input type="time" name="start" aria-label="Allowed from" required> to <input type="time" name="end" aria-label="Allowed until" required></div></fieldset>
<div class="row"><label>Each zone, per day, at most <input type="number" name="cap" min="0" max="240" step="any" required> min</label></div>
<p class="hint">0 minutes means no watering. All watering today counts, including before restrictions were turned on.</p>
<div class="row"><label><input type="checkbox" name="manual"> Restrict manual runs too</label></div>
<button class="main">Save rules</button></details></form>
<form id="climate" class="zone" style="margin-bottom:16px"><h2>Fan, heater and grow light</h2><p class="status" id="cstat"></p>
<fieldset><legend>Fan</legend><div class="row"><select name="fan" aria-label="Fan"><option value="0">off</option><option value="1">automatic</option><option value="2">always on</option></select></div>
<div class="row"><label>On at <input type="number" name="ft" step="0.5" required></label><select name="unit" aria-label="Temperature unit"><option value="C">&deg;C</option><option value="F">&deg;F</option></select><label>or at <input type="number" name="fh" min="20" max="95" required> % humidity</label></div>
<p class="hint">Stops once it is 1.5 &deg;C (2.7 &deg;F) cooler and 5% drier. If the sensor fails, an automatic fan keeps running, unless it was cold and the heater is in use.</p></fieldset>
<fieldset><legend>Heater</legend><div class="row"><select name="heat" aria-label="Heater"><option value="0">off</option><option value="1">automatic</option></select></div>
<div class="row"><label>On at or below <input type="number" name="ht" step="any" required></label><span id="hunit"></span></div>
<p class="hint">Stops 1.5 &deg;C (2.7 &deg;F) warmer. Stays off if the sensor fails. Use a heater with its own thermostat and tip-over shutoff.</p></fieldset>
<fieldset><legend>Grow light</legend><div class="row"><select name="lamp" aria-label="Grow light"><option value="0">off</option><option value="1">automatic</option><option value="2">always on</option></select></div>
<div class="row">Hours <input type="time" name="ls" aria-label="Light from" required> to <input type="time" name="le" aria-label="Light until" required></div>
<div class="row"><label>Off at <input type="number" name="lo" min="100" max="100000" required style="width:6.5em"> lux,</label><label>back on at <input type="number" name="lb" min="0" max="80000" required style="width:6.5em"> lux</label></div>
<p class="hint">Keep the light sensor out of the lamp's beam, or the lamp can turn itself off. It waits 10 minutes between lux changes. The same start and end means all day.</p></fieldset>
<button class="main">Save climate settings</button></form>
<div id="zones"></div>
<div class="row"><button id="plink">Share with Pip</button><button id="pkey" hidden>Show Pip key</button><button id="wkey">Show widget key</button><button id="logout">Sign out all devices</button></div></div></main><script>
const $=(s,r=document)=>r.querySelector(s),DAYS=['Sun','Mon','Tue','Wed','Thu','Fri','Sat'];
const hm=m=>String(m/60|0).padStart(2,'0')+':'+String(m%60).padStart(2,'0');
const mins=t=>{const[a,b]=t.split(':');return a*60+ +b};
const unit=s=>s&&s%3600==0?3600:s&&s%60==0?60:1;
let built=false,state,timeSent=false;
function say(t,bad){$('#msg').textContent=t;$('#msg').className=bad?'bad':''}
async function post(path,data){
  try{
    const r=await fetch('/api/'+path,{method:'POST',headers:{'X-Watering':'1'},body:new URLSearchParams(data)});
    if(r.status==401){signIn();return false}
    if(!r.ok)throw Error(await r.text());
    await refresh();return true;
  }catch(e){say(e.message||'Could not reach the timer',true);return false}
}
const dur=(k,label,s)=>{const u=unit(s);return `<div class="row"><label>${label} <input type="number" name="${k}" min="0" step="1" required value="${s/u}"></label>
<select name="${k}u" aria-label="${label} unit">${[[1,'seconds'],[60,'minutes'],[3600,'hours']].map(([v,n])=>`<option value="${v}"${v==u?' selected':''}>${n}</option>`).join('')}</select></div>`};
function build(){
  $('#zones').innerHTML=state.zones.map((z,i)=>`<section class="zone"><h2></h2><p class="status"></p><p class="moist"></p>
<div class="row"><label>Run for <input type="number" class="rm" min="1" max="60" value="5"> min</label><button class="run main">Run now</button><button class="halt">Stop</button></div>
<details><summary>Calibrate probe</summary><p class="hint">Dry: hold the clean probe in air. Wet: put it in water up to its line, never over the electronics. Wait 15 seconds before each button, dry first.</p><p class="hint lm" hidden>Landmark: press its reset button first. It then reports every 5 seconds for 10 minutes.</p><p class="mv"></p><div class="row"><button class="dry">Set dry</button><button class="wet">Set wet</button></div></details>
<details><summary>Settings</summary><form>
<div class="row"><label>Name <input name="name" maxlength="20" required></label></div>
<div class="row"><label><input type="checkbox" name="enabled"${z.enabled?' checked':''}> Automatic watering on</label></div>
<div class="row"><label>Water by <select name="mode">${[[2,"set times"],[1,"moisture"],[0,"repeating cycle"]].map(([v,n])=>`<option value="${v}"${v==z.mode?" selected":""}>${n}</option>`).join("")}</select></label></div>
<div class="row"><label>Watering type <select name="drip"><option value="0"${z.drip?"":" selected"}>overhead</option><option value="1"${z.drip?" selected":""}>drip / soaker hose</option></select></label></div>
<div class="row"><label>Moisture probe <select name="probe"><option value="0">wired to the timer</option>${state.probeKey||z.probe?Array.from({length:40},(_,k)=>`<option value="${k+1}"${z.probe==k+1?" selected":""}>Landmark ${k+1}${state.landmarks.some(l=>l.n==k+1&&l.ok)?" (reporting)":""}</option>`).join(""):""}</select></label></div>
<p class="hint">After changing the probe, calibrate it again.${state.radio?" TIMER_RADIO for soil-powered Landmarks: "+state.radio:""}</p>
<p class="hint">Overhead waits for the evening hours and for light and UV to drop. Drip ignores the sun.</p>
<fieldset class="mo"><legend>Moisture</legend><div class="row"><label>Start at or below <input type="number" name="startPct" min="0" max="100" required value="${z.start}"> %</label></div><div class="row"><label>Stop at <input type="number" name="stopPct" min="0" max="100" required value="${z.stop}"> %</label></div><div class="row"><label>Daily limit <input type="number" name="daily" min="0" step="any" required value="${+(z.daily/60).toFixed(2)}"> min</label></div></fieldset>
<fieldset class="tm"><legend>Watering times</legend>${z.slots.map((s,k)=>`<div class="slot"><div class="row"><label><input type="checkbox" name="t${k}used"${s.used?" checked":""}> Time ${k+1}</label><input type="time" name="t${k}start" aria-label="Time ${k+1} start" required value="${hm(s.start)}"></div>
${dur("t"+k+"dur","Water for",s.dur)}
<div class="days"><div class="row">${DAYS.map((d,n)=>`<label><input type="checkbox" name="t${k}d${n}"${s.days>>n&1?" checked":""}>${d}</label>`).join("")}</div></div>
${[["skip","Skip unless dry"],["extra","Water extra when dry, until the next time"]].map(([n,t])=>`<label class="opt"><input type="checkbox" name="t${k}${n}"${s[n]?" checked":""}> ${t}</label>`).join("")}</div>`).join("")}
<p class="hint">Overhead: a time waits for the next evening hours, even if the soil is dry.</p></fieldset>
<fieldset><legend>Cycle</legend>${dur('on','Water for',z.on)}${dur('off','then wait',z.off)}
<p class="hint">Moisture and extra watering: water, wait for it to soak in, then check again. Repeating cycle: repeats inside each window; a wait of 0 waters the whole window.</p></fieldset>
<fieldset class="wn"><legend>Windows</legend>${z.win.map((w,k)=>`<div class="row"><input type="checkbox" name="used${k}" aria-label="Use window ${k+1}"${w.used?' checked':''}><input type="time" name="start${k}" aria-label="Window ${k+1} start" required value="${hm(w.start)}"> to <input type="time" name="end${k}" aria-label="Window ${k+1} end" required value="${hm(w.end)}"></div>`).join('')}
<p class="hint">The same start and end means all 24 hours. A window may pass midnight.</p></fieldset>
<fieldset class="days wn"><legend>Days a window starts</legend><div class="row">${DAYS.map((d,k)=>`<label><input type="checkbox" name="d${k}"${z.days>>k&1?' checked':''}>${d}</label>`).join('')}</div></fieldset>
<button class="main">Save settings</button></form></details></section>`).join('');
  document.querySelectorAll('#zones .zone').forEach((el,id)=>{
    $('[name=name]',el).value=state.zones[id].name;
    const mode=$('[name=mode]',el),sync=()=>{$('.mo',el).hidden=mode.value=='0';$('.tm',el).hidden=mode.value!='2';el.querySelectorAll('.wn').forEach(f=>f.hidden=mode.value=='2')};mode.onchange=sync;sync();
    for(const wet of [0,1])$(wet?'.wet':'.dry',el).onclick=async()=>{if(await post('calibrate',{id,wet}))say(wet?'Wet point saved. Probe is calibrated.':'Dry point saved. Now set wet.')};
    $('.run',el).onclick=async()=>{if(await post('run',{id,minutes:$('.rm',el).value}))say('Manual run started')};
    $('.halt',el).onclick=async()=>{if(await post('run',{id,minutes:0}))say(state.zones[id].enabled&&!state.paused?'Manual run stopped. The schedule is still on.':'Manual run stopped')};
    $('form',el).onsubmit=async e=>{
      e.preventDefault();const f=e.target,v=n=>f.elements[n],d={id,name:v('name').value,enabled:+v('enabled').checked,days:0,on:v('on').value*v('onu').value,off:v('off').value*v('offu').value,mode:v('mode').value,drip:v('drip').value,probe:v('probe').value,startPct:v('startPct').value,stopPct:v('stopPct').value,daily:Math.round(v('daily').value*60)};
      for(let k=0;k<7;k++)if(v('d'+k).checked)d.days|=1<<k;
      for(let k=0;k<3;k++){d['used'+k]=+v('used'+k).checked;d['start'+k]=mins(v('start'+k).value);d['end'+k]=mins(v('end'+k).value)}
      for(let k=0;k<4;k++){const p='t'+k;d[p+'start']=mins(v(p+'start').value);d[p+'dur']=v(p+'dur').value*v(p+'duru').value;d[p+'days']=0;for(let n=0;n<7;n++)if(v(p+'d'+n).checked)d[p+'days']|=1<<n;for(const n of ['used','skip','extra'])d[p+n]=+v(p+n).checked}
      if(await post('zone',d))say('Settings saved');
    };
  });
  const L=$('#light');L.elements.hold.checked=state.lightHold;L.elements.max.value=state.maxLux;L.elements.es.value=hm(state.eveStart);L.elements.ee.value=hm(state.eveEnd);L.elements.uv.checked=state.useUv;L.elements.muv.value=state.maxUv10/10;
  L.onsubmit=async e=>{e.preventDefault();if(await post('light',{hold:+L.elements.hold.checked,maxLux:L.elements.max.value,useUv:+L.elements.uv.checked,maxUv10:Math.round(L.elements.muv.value*10),eveStart:mins(L.elements.es.value),eveEnd:mins(L.elements.ee.value)}))say('Sun settings saved')};
  const D=$("#drought"),d=state.drought,E=D.elements;
  $("#ddays").innerHTML=DAYS.map((n,k)=>`<label><input type="checkbox" name="d${k}"${d.days>>k&1?" checked":""}>${n}</label>`).join("");
  E.parity.value=d.parity;E.start.value=hm(d.start);E.end.value=hm(d.end);E.cap.value=+(d.cap/60).toFixed(2);E.manual.checked=d.manual;
  // Turning restrictions on or off uses the saved rules, never half-edited ones.
  $("#dtoggle").onclick=async()=>{const d=state.drought;if(await post("drought",{...d,on:d.on?0:1,manual:+d.manual}))say(d.on?"Drought restrictions off":"Drought restrictions on")};
  D.onsubmit=async e=>{e.preventDefault();const b={on:+state.drought.on,manual:+E.manual.checked,days:0,parity:E.parity.value,start:mins(E.start.value),end:mins(E.end.value),cap:Math.round(E.cap.value*60)};
    for(let k=0;k<7;k++)if(E["d"+k].checked)b.days|=1<<k;
    if(await post("drought",b))say("Restriction rules saved")};
  const C=$("#climate").elements,c=state.climate;
  C.fan.value=c.fanMode;C.fh.value=c.fanHum;C.lamp.value=c.lightMode;C.ls.value=hm(c.lightStart);C.le.value=hm(c.lightEnd);C.lo.value=c.lightOff;C.lb.value=c.lightBack;
  const lim=()=>{const f=C.unit.value=="F";C.ft.min=f?41:5;C.ft.max=f?122:50;C.ht.min=f?34:1;C.ht.max=f?86:30;$("#hunit").innerHTML="&deg;"+C.unit.value};
  C.unit.value=unitT();C.ft.value=+toT(c.fanTemp10/10).toFixed(1);C.ft.step="any";C.heat.value=c.heatMode;C.ht.value=+toT(c.heatTemp10/10).toFixed(1);lim();
  C.unit.onchange=()=>{const f=C.unit.value=="F";for(const x of [C.ft,C.ht]){const v=x.value;if(v!=="")x.value=+(f?v*9/5+32:(v-32)*5/9).toFixed(1)}try{localStorage.setItem("unit",C.unit.value)}catch(e){}unitNow=C.unit.value;lim();show();dash()};
  $("#climate").onsubmit=async e=>{e.preventDefault();const t=x=>Math.round((C.unit.value=="F"?(x.value-32)*5/9:+x.value)*10);
    if(await post("climate",{fanMode:C.fan.value,fanTemp10:t(C.ft),heatMode:C.heat.value,heatTemp10:t(C.ht),fanHum:C.fh.value,lightMode:C.lamp.value,lightStart:mins(C.ls.value),lightEnd:mins(C.le.value),lightOff:C.lo.value,lightBack:C.lb.value}))say("Climate settings saved")};
  built=true;
}
// Temperatures travel in Celsius; the unit shown is this device's choice.
let unitNow;try{unitNow=localStorage.getItem("unit")}catch(e){}
const unitT=()=>unitNow=="F"||unitNow=="C"?unitNow:navigator.language=="en-US"?"F":"C";
const toT=c=>unitT()=="F"?c*9/5+32:c;
const showT=c=>toT(c).toFixed(1)+" \u00b0"+unitT();
const fanText=()=>{const c=state.climate;return"Fan "+(c.fanOn?"on":"off")+(c.fanMode==2?", always on":!c.fanMode?"":!c.ok?(c.fanOn?", sensor not responding":", waiting for the sensor"):", limit "+showT(c.fanTemp10/10)+" or "+c.fanHum+"%")};
const heatText=()=>{const c=state.climate;return!c.heatMode?"":" Heater "+(c.heatOn?"on":"off")+(c.ok?", on at "+showT(c.heatTemp10/10):", no sensor reading")+"."};
const lampText=()=>{const c=state.climate;return c.lightMode==2?"Always on":!c.lightMode?"Not in use":!state.clock?"Waiting for the clock":!c.inHours?"Starts at "+hm(c.lightStart):c.bright?"Bright enough, back on at "+c.lightBack.toLocaleString()+" lux":"Until "+hm(c.lightEnd)+(state.lux<0?", no light reading":" or "+c.lightOff.toLocaleString()+" lux")};
// Everything the sensors on the timer measure, plus dew point and VPD worked out from it.
function weather(){
  const c=state.climate,ok=c.ok,f=unitT()=="F",es=.6108*Math.exp(17.27*c.temp/(c.temp+237.3)),g=Math.log(Math.max(c.hum,1)/100)+17.27*c.temp/(c.temp+237.3),vpd=es*(1-c.hum/100);
  $("#wx .big").textContent=ok?showT(c.temp):"No reading";
  $("#wx .hint").textContent=ok?"Measured where your air sensor sits":"Air sensor not responding";
  const L=[["Humidity",ok?c.hum+"%":"--"],["Dew point",ok?showT(237.3*g/(17.27-g)):"--"],
    ["Pressure",ok&&c.press?(f?(c.press*.02953).toFixed(2)+" inHg":c.press.toFixed(0)+" hPa"):"--","at your altitude"],
    ["VPD",ok?vpd.toFixed(2)+" kPa":"--",ok?(vpd<.4?"very moist air":vpd>1.6?"very dry air":"typical for growing"):""],
    ["Air (gas)",ok&&c.gas>=0?c.gas.toFixed(0)+" k\u03a9":"--","higher is cleaner"],
    ["Light",state.lux<0?"--":state.lux.toLocaleString()+" lux"],["UV index",state.uv<0?"--":state.uv.toFixed(1)]];
  const D=$("#wx dl");if(!D.children.length)D.innerHTML=L.map(()=>"<div><dt></dt><dd><span></span><small></small></dd></div>").join("");
  L.forEach(([t,v,n],i)=>{const e=D.children[i];$("dt",e).textContent=t;$("span",e).textContent=v;$("small",e).textContent=n||""});
}
function show(){
  weather();
  $('#clock').textContent=state.clock||'Clock not set: schedules are waiting';
  $('#pause').textContent=state.paused?'Resume schedules':'Stop all watering';
  $('#pause').className=state.paused?'main':'';
  const d=state.drought;$('#dtoggle').textContent=d.on?'Turn restrictions off':'Turn restrictions on';
  $('#dstat').textContent=!d.on?'Off':'On: '+(!d.cap||!d.days?'no watering allowed':DAYS.filter((n,k)=>d.days>>k&1).join(', ')+(d.parity?(d.parity==1?', odd':', even')+' dates':'')+', '+(d.start==d.end?'all day':hm(d.start)+' to '+hm(d.end))+', '+ +(d.cap/60).toFixed(2)+' min per zone');
  $('#lux').textContent=(state.lux<0?'Light sensor not responding':state.lux.toLocaleString()+' lux')+', '+(state.uv<0?(state.useUv?'UV sensor not responding':'no UV sensor'):'UV '+state.uv)+'. '+(!state.lightHold?'Sun protection is OFF.':state.lux<0||state.useUv&&state.uv<0?'Assuming harsh sun 9:00 to 20:00.':state.harsh?'Too harsh for overhead watering.':!state.evening?'Overhead waits for '+hm(state.eveStart)+'.':'Overhead may water.');
  const c=state.climate;$("#cstat").textContent=(c.ok?showT(c.temp)+", "+c.hum+"% humidity":"Air sensor not responding")+". "+fanText()+"."+heatText()+" Light "+(c.lightOn?"on":"off")+": "+lampText()+".";
  document.querySelectorAll('#zones .zone').forEach((el,i)=>{
    const z=state.zones[i],lm=state.landmarks.find(l=>l.n==z.probe);$('.lm',el).hidden=!z.probe;$('.moist',el).textContent=z.pct>=0?'Moisture '+z.pct+'%':z.probe&&!(lm&&lm.ok)?'No reading from Landmark '+z.probe:!z.dry||!z.wet?'Probe not calibrated':'Probe fault: check its wiring';$('.moist',el).textContent+=' | '+ +(z.used/60).toFixed(1)+' min today'+(lm?' | Landmark '+lm.n+': '+(lm.age<90?lm.age+' s':(lm.age/60|0)+' min')+' ago'+(lm.batt>=0?', battery '+lm.batt+'%':''):'');$('.mv',el).textContent='Reading '+z.mv+' mV (dry '+(z.dry||'not set')+', wet '+(z.wet||'not set')+')';el.classList.toggle('open',z.open);$('h2',el).textContent=z.name;
    $('.status',el).textContent=z.tripped?'Shut by safety limit':z.open?(z.manual?`Watering, manual: ${z.left/60|0}m ${z.left%60}s left`:z.mode==2&&z.job?'Watering, time '+z.job+': '+(z.jobLeft/60|0)+'m '+z.jobLeft%60+'s left':z.mode==2?'Watering extra, soil is dry':'Watering'):state.paused?'Schedules paused':state.drought.on&&z.block?['','Drought: not an allowed time','Drought: daily allowance used','Drought: waiting for the clock'][z.block]:!z.enabled?'Automatic watering off':z.mode==2&&z.wait?['','Time '+(z.job||'due')+': waiting for evening and softer sun','Drought: watering time is waiting','Waiting for the probe'][z.wait]:z.mode==2&&z.thirsty&&z.noBudget?'Dry, extra watering limit reached':z.mode==2?'Waiting for next time':!z.mode?(!z.drip&&(state.harsh||!state.evening)?'Cycle held for evening and softer sun':'Waiting for schedule'):z.pct<0?'No automatic watering: probe not ready':z.thirsty&&z.noBudget?'Daily limit reached: check for a leak or bad probe':z.thirsty&&!z.drip&&(state.harsh||!state.evening)?'Needs water, waiting for evening and softer sun':z.thirsty&&z.soaking?'Soaking in':z.await?'Dry, waiting for a new Landmark reading':z.thirsty?'Needs water, outside its window':'Moist enough';
  });
}
// ---- Widgets: order and visibility are kept on this device ----
const pos=n=>Math.max(0,Math.min(100,n))+"%";
let dashKey="",editing=false;
function layout(){
  const all=["sun","uv","drought","today","air","lamp",...state.zones.map((z,i)=>"z"+i)];
  let L=[];try{L=JSON.parse(localStorage.getItem("widgets"))||[]}catch(e){}
  if(!Array.isArray(L))L=[];
  L=L.filter((w,i)=>w&&all.includes(w.k)&&L.findIndex(x=>x&&x.k==w.k)==i);
  // A new install leads with the zones and leaves UV off until a sensor is fitted.
  const c=state.climate;
  for(const k of [...all.slice(6),...all.slice(0,6)])if(!L.some(w=>w.k==k))L.push({k,hide:k=="uv"&&!state.useUv||k=="air"&&!c.ok&&!c.fanMode&&!c.heatMode||k=="lamp"&&!c.lightMode});
  return L;
}
function keep(L,focus){try{localStorage.setItem("widgets",JSON.stringify(L))}catch(e){say("This browser cannot save the layout",true)}dash(true);const b=focus&&$(`[data-k=${focus[0]}] .${focus[1]}`);if(b)(b.disabled?$(`[data-k=${focus[0]}] .hide`):b).focus()}
function widget(k){
  if(k=="sun"){const s=state,bad=s.lux<0;return{t:"Sunlight",v:bad?"No reading":s.lux.toLocaleString()+" lux",m:bad?null:s.lux/s.maxLux*50,ticks:[50],n:bad?"Light sensor not responding":"Limit "+s.maxLux.toLocaleString()+(!s.lightHold?". Protection is OFF":s.harsh?". Too harsh for overhead":!s.evening?". Overhead waits for "+hm(s.eveStart):". Overhead may water")}}
  if(k=="uv"){const bad=state.uv<0,M=state.maxUv10/10;return{t:"UV index",v:bad?"No reading":state.uv.toFixed(1),m:bad?null:state.uv/M*50,ticks:[50],n:bad?(state.useUv?"UV sensor not responding":"No UV sensor fitted"):"Limit "+M+(state.useUv?"":", not in use")}}
  if(k=="drought")return{t:"Drought",v:state.drought.on?"On":"Off",n:state.drought.on?$("#dstat").textContent.replace(/^On: /,""):"No restrictions",b:state.drought.on?"Turn off":"Turn on",go:()=>$("#dtoggle").click()};
  if(k=="today"){const u=state.zones.reduce((a,z)=>a+z.used,0);return{t:"Watered today",v:+(u/60).toFixed(1)+" min",n:state.zones.length+" zones added together"}}
  if(k=="air"){const c=state.climate;return{t:"Air",v:c.ok?showT(c.temp):"No reading",n:(c.ok?c.hum+"% humidity. ":"")+fanText()+"."+heatText(),live:c.fanOn||c.heatOn}}
  if(k=="lamp"){const c=state.climate;return{t:"Grow light",v:c.lightOn?"On":"Off",n:lampText(),live:c.lightOn}}
  const id=+k.slice(1),z=state.zones[id],stop=z.manual||z.job;
  return{t:z.name,v:z.pct>=0?z.pct+"%":"No reading",m:z.pct>=0?z.pct:null,ticks:z.mode?[z.start,z.stop]:[],live:z.open,
    n:document.querySelectorAll("#zones .zone .status")[id].textContent+(z.mode&&z.pct>=0?`. Start ${z.start}%, stop ${z.stop}%`:""),
    b:stop?"Stop":z.open?"Watering":"Run 5 min",no:z.open&&!stop,
    go:async()=>{const z=state.zones[id],off=z.manual||z.job;if(await post("run",{id,minutes:off?0:5}))say(off?z.name+": stopped. Its automatic watering is still set.":z.name+": running for 5 minutes")}};
}
function dash(force){
  const L=layout(),key=JSON.stringify([L,editing]);
  if(force||key!=dashKey){
    dashKey=key;$("#dash").textContent="";
    L.forEach((w,i)=>{
      if(w.hide&&!editing)return;
      const e=document.createElement("article");e.className="w";e.dataset.k=w.k;
      e.innerHTML=`<h3></h3><div class="v"></div><div class="m" role="img"><i></i></div><div class="n"></div>`+(editing?`<div class="ed"><button class="up" aria-label="Move earlier">&#8593;</button><button class="dn" aria-label="Move later">&#8595;</button><button class="hide">${w.hide?"Show":"Hide"}</button></div>`:`<button class="act main"></button>`);
      e.classList.toggle("off",!!w.hide);$("#dash").append(e);
      if(editing){
        const mv=(d,c)=>{const N=layout();N.splice(i+d,0,N.splice(i,1)[0]);keep(N,[w.k,c])};
        $(".up",e).disabled=!i;$(".dn",e).disabled=i==L.length-1;
        $(".up",e).onclick=()=>mv(-1,"up");$(".dn",e).onclick=()=>mv(1,"dn");
        $(".hide",e).onclick=()=>{const N=layout();N[i].hide=!N[i].hide;keep(N,[w.k,"hide"])};
      }else $(".act",e).onclick=()=>widget(w.k).go();
    });
  }
  document.querySelectorAll("#dash .w").forEach(e=>{
    const d=widget(e.dataset.k),M=$(".m",e),A=$(".act",e);
    $("h3",e).textContent=d.t;$(".v",e).textContent=d.v;$(".n",e).textContent=d.n;e.classList.toggle("live",!!d.live);
    M.hidden=d.m==null;
    if(d.m!=null){$("i",M).style.width=pos(d.m);M.querySelectorAll("b").forEach(b=>b.remove());for(const t of d.ticks){const b=document.createElement("b");b.style.left=`calc(${pos(t)} - 1px)`;M.append(b)}M.setAttribute("aria-label",d.t+" "+d.v+". "+d.n);M.title=d.v+". "+d.n}
    if(A){A.hidden=!d.b;A.textContent=d.b||"";A.disabled=!!d.no}
  });
}
$("#dedit").onclick=()=>{editing=!editing;$("#dedit").textContent=editing?"Done":"Edit widgets";$("#dedit").setAttribute("aria-pressed",editing);dash(true)};
let shut=false;
function signIn(){shut=true;if(pipOn()){if(document.exitPictureInPicture)document.exitPictureInPicture().catch(()=>{});else pip.v.webkitSetPresentationMode("inline")}$("#app").hidden=true;$("#login").hidden=false}
$("#login").onsubmit=async e=>{
  e.preventDefault();const P=e.target.elements.password;$("#lmsg").textContent="";
  try{
    const r=await fetch("/api/login",{method:"POST",headers:{"X-Watering":"1"},body:new URLSearchParams({password:P.value})});
    if(!r.ok)throw Error(await r.text());
    P.value="";shut=false;built=false;$("#login").hidden=true;await refresh();
  }catch(x){$("#lmsg").textContent=x instanceof TypeError?"Could not reach the timer":x.message}
};
// ---- Picture-in-picture, read and write. The readings are drawn as a video, which
// works over plain HTTP. Its media buttons control the timer: next and previous pick a
// zone, play and pause run or stop it. Runs go through the same checks as the app.
let pip=null,pick=0;
const pipOn=()=>!!pip&&(document.pictureInPictureElement==pip.v||pip.v.webkitPresentationMode=="picture-in-picture");
const canPip=()=>{const v=document.createElement("video");return!!HTMLCanvasElement.prototype.captureStream&&(!!document.pictureInPictureEnabled||!!(v.webkitSupportsPresentationMode&&v.webkitSupportsPresentationMode("picture-in-picture")))};
$("#pip").hidden=!canPip();
function drawPip(lost){
  if(!pip||!state)return;
  const c=pip.c,g=c.getContext("2d"),fit=(t,w)=>{if(g.measureText(t).width<=w)return t;while(t&&g.measureText(t+"...").width>w)t=t.slice(0,-1);return t+"..."};
  pip.lost=!!lost;g.fillStyle="#131a16";g.fillRect(0,0,c.width,c.height);
  g.fillStyle=lost?"#f08c74":"#9cada2";g.font="22px system-ui";
  g.fillText(fit(lost?"Not connected: old readings":pip.note||(state.paused?"Schedules paused":state.clock||"Clock not set"),600),20,36);
  state.zones.forEach((z,i)=>{
    const d=widget("z"+i),y=92+i*62;
    if(i==pick){g.fillStyle="#34423a";g.fillRect(8,y-40,624,56);g.fillStyle="#63c79a";g.fillRect(8,y-40,6,56)}
    g.fillStyle=d.live?"#63c79a":"#e6eee8";g.font="600 28px system-ui";g.fillText(fit(d.t,190),26,y);g.fillText(z.pct>=0?d.v:"--",230,y);
    g.fillStyle="#9cada2";g.font="20px system-ui";g.fillText(fit(d.n,290),330,y);
  });
  g.fillStyle="#9cada2";g.font="20px system-ui";g.fillText((state.lux<0?"No light reading":state.lux.toLocaleString()+" lux")+(state.drought.on?"   Drought rules on":""),20,360);
  const z=state.zones[pick];if("mediaSession"in navigator)navigator.mediaSession.playbackState=z.manual||z.job?"playing":"paused";
}
async function pipAct(){
  if(!state||!pip||pip.lost||pip.busy)return;
  const id=pick,d=widget("z"+id);if(d.no)return;
  pip.busy=true;say("");
  try{await d.go();pip.note=$("#msg").textContent;clearTimeout(pip.t);pip.t=setTimeout(()=>{pip.note="";drawPip(pip.lost)},5000);drawPip(pip.lost)}finally{pip.busy=false}
  pip.v.play().catch(()=>{});
}
const pipPick=n=>{if(state){pick=(pick+n+state.zones.length)%state.zones.length;drawPip(pip&&pip.lost)}};
$("#pip").onclick=async()=>{
  try{
    if(pipOn()){if(document.exitPictureInPicture)await document.exitPictureInPicture();else pip.v.webkitSetPresentationMode("inline");return}
    if(!pip){
      const c=document.createElement("canvas"),v=document.createElement("video");c.width=640;c.height=380;v.muted=true;v.playsInline=true;v.setAttribute("aria-hidden","true");
      v.style.cssText="position:fixed;width:1px;height:1px;opacity:0;pointer-events:none";pip={c,v};drawPip();v.srcObject=c.captureStream(2);document.body.append(v);
      if("mediaSession"in navigator){
        const S=(a,f)=>{try{navigator.mediaSession.setActionHandler(a,f)}catch(e){}};
        S("nexttrack",()=>pipPick(1));S("previoustrack",()=>pipPick(-1));
        // Each button does only what its icon says, even if the picture is out of date.
        S("play",()=>{const z=state.zones[pick];if(!z.manual&&!z.job)pipAct()});
        S("pause",()=>{const z=state.zones[pick];if(z.manual||z.job)pipAct()});
      }
    }
    drawPip();await pip.v.play();
    if(pip.v.requestPictureInPicture)await pip.v.requestPictureInPicture();else pip.v.webkitSetPresentationMode("picture-in-picture");
  }catch(e){say("This browser would not open the floating window",true)}
};
// Pip link: off until the owner turns it on here.
async function pipLink(on){
  try{
    const r=await fetch("/api/pip",{method:"POST",headers:{"X-Watering":"1"},body:new URLSearchParams({on})});
    if(r.status==401)return signIn();
    const t=await r.text();if(!r.ok){await refresh();throw Error(t)}
    await refresh();say(on?"Sharing with Pip. Add this timer's address and this key in Pip under Friends: "+t:"Sharing with Pip is off and its key is erased");scrollTo(0,0);
  }catch(e){say(e instanceof TypeError?"Could not reach the timer":e.message,true)}
}
$("#plink").onclick=()=>{if(state)pipLink(state.pipLink?0:1)};
$("#pkey").onclick=()=>pipLink(1);
$("#wkey").onclick=async()=>{try{const r=await fetch("/api/widgetkey",{method:"POST",headers:{"X-Watering":"1"}});if(r.status==401)return signIn();if(!r.ok)throw 0;say("Widget key (read only): "+await r.text());scrollTo(0,0)}catch(e){say("Could not get the key",true)}};
$("#logout").onclick=async()=>{
  try{
    const r=await fetch("/api/logout",{method:"POST",headers:{"X-Watering":"1"}}),t=await r.text();
    if(r.ok||r.status==401)signIn();
    else if(r.status==500){signIn();$("#lmsg").textContent=t}
    else say(t,true);
  }catch(e){say("Could not reach the timer",true)}
};
async function refresh(){
  if(shut||document.hidden&&!pipOn())return;
  try{
    const r=await fetch('/api/state',{signal:AbortSignal.timeout?AbortSignal.timeout(8000):undefined});if(r.status==401)return signIn();if(!r.ok)throw 0;state=await r.json();$('#app').hidden=false;document.body.classList.remove('offline');
    if(!built)build();$("#plink").textContent=state.pipLink?"Stop sharing with Pip":"Share with Pip";$("#pkey").hidden=!state.pipLink;show();dash();drawPip();
    if(!state.clock&&!timeSent){timeSent=true;post('time',{epoch:Date.now()/1000|0})}
  }catch(e){$('#app').hidden=false;document.body.classList.add('offline');drawPip(true);$('#clock').textContent='Not connected to the timer';timeSent=false}
}
$('#pause').onclick=async()=>{if(!state)return;const on=state.paused?0:1;if(await post('pause',{on}))say(on?'All valves stopped. Schedules stay paused until you resume.':'Schedules resumed')};
refresh();setInterval(refresh,2000);document.addEventListener("visibilitychange",refresh);
</script></body></html>
)HTML";
