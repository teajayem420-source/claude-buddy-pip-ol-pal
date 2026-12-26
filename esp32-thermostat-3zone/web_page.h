#pragma once
const char LOGIN_PAGE[] PROGMEM = R"HTML(<!DOCTYPE html>
<html lang="en"><head><meta charset="utf-8">
<meta name="viewport" content="width=device-width,initial-scale=1">
<link rel="icon" href="data:,">
<title>Sign in - thermostat</title><style>
[hidden]{display:none!important}*{box-sizing:border-box}
body{margin:0;background:#12181f;color:#eef2f5;font:16px system-ui,sans-serif}
form{max-width:360px;margin:40px auto;padding:20px;background:#1a232d;border-radius:14px;display:grid;gap:12px}
h1{font-size:22px;margin:0 0 4px}label{display:grid;gap:4px}
input,button{font:inherit;color:inherit;background:#222d38;border:1px solid #3b4a59;border-radius:10px;min-height:44px;padding:0 10px}
button{background:#2f7dd1;cursor:pointer}:disabled{opacity:.5}input:focus-visible,button:focus-visible{outline:2px solid #fff}
#msg{color:#ffb38a;min-height:24px}.hint{color:#a9b7c4}
</style></head><body>
<form id="signin"><h1>Thermostat</h1>
<label>Name<input id="name" autocomplete="username" required maxlength="16" autocapitalize="words"></label>
<label>Password<input id="pass" type="password" autocomplete="current-password" maxlength="64"></label>
<div class="hint">First time? Leave the password empty and choose one next.</div>
<button>Sign in</button><div id="msg" role="status"></div></form>
<form id="choose" hidden><h1>Choose your password</h1>
<div class="hint">You need one before you can use the thermostat. 8 characters or more.</div>
<label>New password<input id="new1" type="password" autocomplete="new-password" minlength="8" maxlength="64" required></label>
<label>Type it again<input id="new2" type="password" autocomplete="new-password" minlength="8" maxlength="64" required></label>
<button>Save and continue</button><div id="msg2" role="status"></div></form>
<script>
async function post(url,data){const r=await fetch(url,{method:'POST',headers:{'X-Thermostat':'1'},body:new URLSearchParams(data),cache:'no-store'});if(!r.ok)throw Error(await r.text()||'No response');return r.json()}
const $=id=>document.getElementById(id);
$('signin').onsubmit=async e=>{e.preventDefault();$('msg').textContent='';
  try{const r=await post('/login',{name:$('name').value,pass:$('pass').value});
    if(r.setPassword){$('signin').hidden=true;$('choose').hidden=false;$('new1').focus()}else location.href='/'}
  catch(err){$('msg').textContent=err.message||'No response'}};
$('choose').onsubmit=async e=>{e.preventDefault();$('msg2').textContent='';
  if($('new1').value!==$('new2').value){$('msg2').textContent='The two passwords are different';return}
  try{await post('/api/password',{pass:$('new1').value});location.href='/'}
  catch(err){$('msg2').textContent=err.message||'No response'}};
$('name').focus();</script></body></html>)HTML";

const char PAGE[] PROGMEM = R"HTML(<!DOCTYPE html>
<html lang="en"><head><meta charset="utf-8">
<meta name="viewport" content="width=device-width,initial-scale=1">
<meta name="mobile-web-app-capable" content="yes">
<link rel="icon" href="data:,">
<title>3-zone thermostat</title><style>
[hidden]{display:none!important}*{box-sizing:border-box}
body{margin:0;background:#12181f;color:#eef2f5;font:16px system-ui,sans-serif}
main{max-width:1000px;margin:auto;padding:16px;display:grid;gap:16px;grid-template-columns:repeat(auto-fit,minmax(270px,1fr))}
section{background:#1a232d;border-radius:14px;padding:16px}
h2{font-size:18px;margin:0}.temp{font-size:48px;font-weight:300}.state{color:#a9b7c4;min-height:24px}
.row{display:flex;flex-wrap:wrap;align-items:center;justify-content:space-between;gap:8px;margin:12px 0}
button,input,select{font:inherit;color:inherit;background:#222d38;border:1px solid #3b4a59;border-radius:10px;min-height:44px}
button{flex:1;cursor:pointer}input{width:96px;padding:0 8px}
button[aria-pressed=true]{background:#2f7dd1}:disabled{opacity:.5}
button:focus-visible,input:focus-visible{outline:2px solid #fff}
summary{cursor:pointer;padding:8px 0}
form{max-width:420px;margin:0 auto;padding:16px}form input{width:200px}form button{width:100%}#msg{color:#ffb38a;text-align:center;min-height:24px;padding:8px}
.bar{max-width:1000px;margin:auto;padding:12px 16px 0;display:flex;gap:12px;align-items:center;justify-content:flex-end}.bar button{flex:0 0 auto;padding:0 16px}
.urow button{flex:0 0 auto;padding:0 10px}input[type=checkbox]{width:44px}
#rt,#tl{grid-template-columns:1fr}.help{border:1px solid #3b4a59;border-radius:12px;padding:10px 12px;margin:10px 0}.help h4{margin:0 0 4px;font-size:15px}.help p{margin:4px 0;font-size:14px;color:#cfd8e0}.help button{margin-top:6px;width:auto;padding:0 14px}.hint{color:#a9b7c4;font-size:14px;margin-top:8px}#rates label{flex:1}form#rates{max-width:640px}.chart{margin:14px 0 6px}.chart h3{font-size:16px;margin:0 0 4px}
.chart svg{width:100%;height:auto;display:block;touch-action:manipulation}.legend{display:flex;flex-wrap:wrap;gap:4px 16px;color:#a9b7c4;font-size:14px;margin-bottom:4px}
.sw{display:inline-block;width:10px;height:10px;border-radius:2px;margin-right:6px}
#tip{position:fixed;pointer-events:none;background:#0b0f14;border:1px solid #3b4a59;border-radius:8px;padding:6px 10px;font-size:14px;white-space:pre;z-index:9}
table{width:100%;border-collapse:collapse;font-size:14px}td,th{text-align:left;padding:6px 4px;border-bottom:1px solid #2c3846}th{color:#a9b7c4;font-weight:500}
details.group{border:1px solid #3b4a59;border-radius:12px;padding:0 12px;margin:12px 0}details.group[open]{padding-bottom:12px}details.group>button{width:100%;margin-top:8px}
</style></head><body><div class="bar"><span id="who"></span><button type="button" id="logout">Log out</button></div><div id="msg" role="status"></div><main id="zones"></main><main id="air"><section><h2>BME680</h2><div class="state" id="airState"></div><div id="airRows"></div></section><section id="wsec"><h2>Wireless sensors</h2><div class="state" id="wState"></div><div id="wSlots"></div><details><summary>Sensors heard nearby</summary><div id="wHeard"></div></details></section></main>
<main id="rt"><section><h2>When it runs, and for how long</h2><div class="state" id="rtNow"></div>
<div class="row" id="rtRange"><button type="button" data-r="today">Today</button><button type="button" data-r="7">7 days</button><button type="button" data-r="30">30 days</button></div>
<div id="rtCharts"></div>
<details><summary>Recent runs</summary><table><thead><tr><th scope="col">Started</th><th scope="col">What</th><th scope="col">How long</th></tr></thead><tbody id="rtRuns"></tbody></table><div class="state" id="rtTotal"></div></details>
<div class="row" id="tzRow" hidden><label for="tz">Time zone</label><select id="tz"><option value="0">Newfoundland</option><option value="1">Atlantic</option><option value="2">Eastern</option><option value="3">Central</option><option value="4">Saskatchewan</option><option value="5">Mountain</option><option value="6">Yukon</option><option value="7">Pacific</option></select></div>
</section></main><main id="tl"><section><h2>Temperatures and hysteresis</h2><div class="state" id="tlNote"></div>
<div class="row" id="tlRange"><button type="button" data-h="2">2 hours</button><button type="button" data-h="6">6 hours</button><button type="button" data-h="24">24 hours</button></div>
<div id="tlCharts"></div><div id="tlRatio"></div><h3>Hysteresis helper</h3><div class="hint">Hysteresis is the band around the target: a zone starts calling at the bottom of the band and stops at the top. Too narrow and it switches on and off often; too wide and the room swings. Each zone is judged on the hours shown above.</div><div id="tlHelp"></div></section></main><div id="tip" hidden></div>
<form id="account"><details><summary>My password</summary><div class="row"><label for="oldpw">Current password</label><input id="oldpw" type="password" maxlength="64" autocomplete="current-password"></div><div class="row"><label for="newpw">New password</label><input id="newpw" type="password" minlength="8" maxlength="64" autocomplete="new-password"></div><button>Change my password</button></details></form>
<form id="bdayForm"><details><summary>My birthday</summary><div class="state">Pip wishes you happy birthday on the screen, in a party hat. Month and day only.</div><div class="row"><label for="bdM">Month</label><select id="bdM"></select></div><div class="row"><label for="bdD">Day</label><select id="bdD"></select></div><button>Save my birthday</button></details></form>
<form id="users" hidden><details id="usersBox"><summary>Users</summary><div id="userList"></div><div class="row"><label for="uname">New user's name</label><input id="uname" maxlength="16" autocomplete="off"></div><div class="row"><label for="uadmin">Admin</label><input id="uadmin" type="checkbox"></div><div class="state">They choose their own password the first time they sign in.</div><button>Add user</button></details></form>
<form id="pip"><details><summary>Pip friend</summary><div class="row"><button type="button" id="pipOn">Share with Pip</button><button type="button" id="pipOff">Stop sharing</button></div><div id="pipKey" style="word-break:break-all"></div>
<h3>Watering timer on the screen</h3><div class="state">Pip on the thermostat's screen can pass on the watering timer's news. On the watering timer's page, turn on sharing with Pip and copy its key here. Both keys only read: they can't change anything on the timer, and they are never shown again here.</div>
<div class="row"><label for="wtAddr">Watering timer address</label><input id="wtAddr" maxlength="64" autocomplete="off" value="watering.local"></div>
<div class="row"><label for="wtKey">Its Pip key (its news)</label><input id="wtKey" type="password" maxlength="128" autocomplete="off"></div>
<div class="row"><label for="wtWkey">Its widget key (its readings: Show widget key on its page)</label><input id="wtWkey" type="password" maxlength="128" autocomplete="off"></div>
<div class="state" id="wtState"></div><div class="row"><button type="button" id="wtSave">Save</button><button type="button" id="wtOff">Stop</button></div></details></form>
<form id="fw"><details><summary>Update firmware</summary><div class="state">Choose the firmware .bin file. It installs over Wi-Fi and the thermostat restarts. Settings and users are kept.</div><div class="row"><input id="fwfile" type="file" accept=".bin" style="width:100%;padding:8px"></div><button>Install and restart</button></details></form>
<form id="wifi"><details><summary>Wi-Fi setup</summary><div class="row"><label for="ssid">Network (2.4 GHz)</label><input id="ssid" maxlength="32" autocomplete="off"></div><div class="row"><label for="pw">Password</label><input id="pw" type="password" maxlength="63" autocomplete="new-password"></div><button>Save and restart</button></details></form>
<form id="rates"><details><summary>Rates</summary><div class="hint" id="rateHint">Your price and each zone's power, from the bill and the nameplates. Cost and wood are worked out from the run time.</div>
<div class="row"><label for="r0">Electricity price ($ per kWh)</label><input id="r0" data-k="0" type="number" min="0" max="5" step="any" inputmode="decimal"></div>
<div class="row"><label for="r2">Heat pump heating (kW)</label><input id="r2" data-k="2" type="number" min="0" max="30" step="any" inputmode="decimal"></div>
<div class="row"><label for="r3">Heat pump cooling (kW)</label><input id="r3" data-k="3" type="number" min="0" max="30" step="any" inputmode="decimal"></div>
<div class="row"><label for="r4">Fan (kW)</label><input id="r4" data-k="4" type="number" min="0" max="30" step="any" inputmode="decimal"></div>
<div class="row"><label for="r1">Wood stove blower, if any (kW)</label><input id="r1" data-k="1" type="number" min="0" max="30" step="any" inputmode="decimal"></div>
<div class="row"><label for="r5">A load of wood lasts, air open (hours)</label><input id="r5" data-k="5" type="number" min="0" max="72" step="any" inputmode="decimal"></div>
<div class="row"><label for="r6">A load of wood lasts, air closed (hours)</label><input id="r6" data-k="6" type="number" min="0" max="72" step="any" inputmode="decimal"></div>
<div class="row"><label for="r7">Loads in a cord</label><input id="r7" data-k="7" type="number" min="0" max="2000" step="any" inputmode="decimal"></div>
<div class="row"><label for="r8">Price of a cord ($)</label><input id="r8" data-k="8" type="number" min="0" max="5000" step="any" inputmode="decimal"></div>
<details class="group" id="calib"><summary>Calibrate the wood</summary><div class="hint">How much wood did you really burn? The two "a load lasts" times are adjusted to match, keeping their ratio.</div>
<div class="row"><label for="calSince">Since (up to 30 days ago)</label><input id="calSince" type="date" style="width:170px"></div>
<div class="row"><label for="calAmt">Wood burned</label><input id="calAmt" type="number" min="0" step="any" inputmode="decimal"><select id="calUnit"><option value="loads">loads</option><option value="cords">cords</option></select></div>
<div class="state" id="calInfo"></div><button type="button" id="calGo">Calibrate</button></details>
<h3 style="font-size:16px;margin:16px 0 4px">Cost and wood used</h3><div class="state" id="costHint"></div><div id="costCharts"></div></details></form><script>
const MODES=['Off','Heat','Cool'],FMODES=['Off','Auto','On','With stove'],ONOFF=['Off','On'],SENSORS=['None','Wired','','','BME680','W1','W2','W3','W4'],ui=[];
let pending=0,seq=0;
const msg=t=>document.getElementById('msg').textContent=t;
function el(tag,text,cls){const e=document.createElement(tag);if(text)e.textContent=text;if(cls)e.className=cls;return e}
function build(i,s){
  const z={el:el('section'),inputs:{},modes:[],sensors:[],knobs:[],eshut:[]};
  const fan=s.type===2;
  z.temp=el('div','--','temp');z.state=el('div','','state');
  z.el.append(el('h2',s.name),z.temp,z.state);
  const group=(box,label,names,list,key,allowed,ask)=>{
    const r=el('div','','row');r.append(el('span',label));
    for(const v of allowed){const b=el('button',names[v]);b.onclick=()=>{if(ask&&!ask(v))return;send(i,key,v)};list.push([v,b]);r.append(b)}
    box.append(r);
  };
  const field=(box,key,label,step)=>{
    const r=el('div','','row'),l=el('label',label),n=el('input');
    n.type='number';n.step=step;n.inputMode='decimal';n.id=key+i;l.htmlFor=n.id;
    n.onchange=()=>send(i,key,n.value);n.onkeydown=e=>{if(e.key==='Enter')n.blur()};
    z.inputs[key]=n;r.append(l,n);box.append(r);
  };
  group(z.el,'Mode',fan?FMODES:MODES,z.modes,'mode',fan?[0,1,2,3]:s.type===1?[0,1,2]:[0,1]);
  group(z.el,'Sensor',SENSORS,z.sensors,'sensor',[0,1,4,5,6,7,8]);
  if(!fan)group(z.el,'Knob',ONOFF,z.knobs,'knob',[0,1]);
  field(z.el,'heat',fan?'Auto: run above (°C)':'Heat to (°C)',.1);
  if(s.type===1)field(z.el,'cool','Cool to (°C)',.1);
  if(s.type===0){
    // Emergency shutdown: its own group. Switch, temperature drop, hours.
    const e=el('details','','group');z.esum=el('summary','Emergency shutdown');e.append(z.esum);
    group(e,'Emergency shutdown',ONOFF,z.eshut,'eshut',[0,1],v=>v||confirm('Switch emergency shutdown off? The stove will not be shut down if its fire goes out.'));
    field(e,'drop','Shut down after a drop of (°C)',.01);
    field(e,'hours','Once held at temperature for (hours)',.25);
    z.reset=el('button','Reset emergency shutdown');
    z.reset.onclick=()=>{if(confirm('Check the stove first. Let it feed air to the fire again?'))send(i,'reset','1')};
    e.append(z.reset);z.el.append(e);z.egroup=e;
  }
  const d=el('details');d.append(el('summary','More settings'));
  field(d,'hyst','Hysteresis (°C)',.1);field(d,'offset','Sensor correction (°C)',.1);
  if(fan)field(d,'run','With stove: keep running after (s)',1);
  z.el.append(d);document.getElementById('zones').append(z.el);return z;
}
function enable(on){document.querySelectorAll('button,input,select').forEach(e=>e.disabled=!on)}
function showAir(a){
  document.getElementById('airState').textContent=a.ok?'':'Not found. Check its wiring.';
  const box=document.getElementById('airRows');box.replaceChildren();
  if(!a.ok)return;
  const iaq=a.iaq<0?'Learning, about '+a.iaqWait+' min':a.iaq+' – '+a.iaqText;
  for(const [k,v] of [['Air quality (IAQ)',iaq],['Temperature',a.c.toFixed(2)+' \u00b0C'],['Humidity',a.rh.toFixed(1)+' %'],['Pressure',a.hpa.toFixed(1)+' hPa'],['Gas resistance',a.kohm<0?'Waiting or not available':a.kohm.toFixed(1)+' k\u03a9']]){
    const r=el('div','','row');r.append(el('span',k),el('span',v));box.append(r);
  }
}
function wText(h){if(!h)return'Nothing received yet';const p=[];if(h.c!==null)p.push(h.c.toFixed(1)+' \u00b0C');if(h.rh!==null)p.push(h.rh.toFixed(0)+' %');if(h.hpa!==null)p.push(h.hpa.toFixed(0)+' hPa');if(h.batt>=0)p.push('battery '+h.batt+' %');if(h.mv>0)p.push((h.mv/1000).toFixed(2)+' V');p.push(h.age<120?h.age+' s ago':Math.round(h.age/60)+' min ago');return p.join(', ')}
function wSend(slot,mac){return request('/api/wireless',{method:'POST',headers:{'X-Thermostat':'1'},body:new URLSearchParams({slot,mac})}).then(s=>{msg('');show(s)},e=>msg('Not saved: '+(e.message||'no response')))}
function showWireless(w){
  if(!w)return;
  document.getElementById('wState').textContent='Sensor nodes need this address: '+w.me;
  const slots=document.getElementById('wSlots');slots.replaceChildren();
  w.slots.forEach((s,k)=>{const r=el('div','','row');r.append(el('span','W'+(k+1)+': '+(s.mac?s.mac+(s.ok?'':' (no recent reading)'):'not set')));if(s.mac){const b=el('button','Clear');b.style.flex='0 0 auto';b.onclick=()=>{if(confirm('Clear W'+(k+1)+'? A zone using it will stop heating.'))wSend(k+1,'')};r.append(b)}slots.append(r);if(s.mac)slots.append(el('div',wText(s.last),'state'))});
  const box=document.getElementById('wHeard');if(box.contains(document.activeElement))return;box.replaceChildren();
  if(!w.heard.length)box.append(el('div','None heard yet. Bluetooth thermometers need pvvx or ATC firmware.','state'));
  for(const h of w.heard){const r=el('div','','row');r.append(el('span',(h.kind===2?'Bluetooth ':'Sensor node ')+h.mac+' ('+h.rssi+' dBm)'));const sel=el('select');sel.append(new Option('Use as...',''));for(let k=1;k<=4;k++)sel.append(new Option('W'+k,k));sel.onchange=()=>{if(sel.value)wSend(sel.value,h.mac)};r.append(sel);box.append(r,el('div',wText(h),'state'))}
}
function showMe(me){
  if(!me)return;
  document.getElementById('who').textContent='Signed in as '+me.name;
  for(const id of ['users','pip','fw','wifi','wsec'])document.getElementById(id).hidden=!me.admin;
  isAdmin=me.admin;
  showBirthday(me);
}
function show(d){
  const all=d.zones;showMe(d.me);showAir(d.bme);showWireless(d.wireless);
  all.forEach((s,i)=>{
    const z=ui[i]??=build(i,s);
    z.temp.textContent=s.fault?'--':s.temp.toFixed(1)+'°C';
    const fan=s.type===2;
    z.state.textContent=!s.enabled?'Disabled':fan?(s.mode===0?'Off':s.call?'Running':s.mode===1&&s.fault?'Sensor fault, will not run on Auto':'Waiting'):
      s.emergency?'EMERGENCY SHUTDOWN: air cut':!s.sensor?'No sensor chosen, will not heat or cool':s.fault?'Sensor fault, will not heat or cool':
      s.mode===0?'Off':s.call?(s.mode===2?'Cooling':'Heating'):'Idle';
    if(z.reset){z.reset.hidden=!s.emergency;if(s.emergency)z.egroup.open=true;z.esum.textContent='Emergency shutdown: '+(s.emergency?'SHUT DOWN':s.eshut?'On':'Off')}
    for(const [v,b] of z.modes)b.setAttribute('aria-pressed',v===s.mode);
    for(const [v,b] of z.sensors)b.setAttribute('aria-pressed',v===s.sensor);
    for(const [v,b] of z.knobs)b.setAttribute('aria-pressed',v===s.knob);
    for(const [v,b] of z.eshut)b.setAttribute('aria-pressed',v===s.eshut);
    for(const k in z.inputs)if(document.activeElement!==z.inputs[k])z.inputs[k].value=s[k];
  });
  enable(true);
}
async function request(url,options){
  const c=new AbortController(),t=setTimeout(()=>c.abort(),6000);
  try{
    const r=await fetch(url,{...options,signal:c.signal,cache:'no-store'});
    if(r.status===401){location.href='/login';throw Error('Please sign in again')}
    if(!r.ok)throw Error(await r.text());
    return await r.json();
  }finally{clearTimeout(t)}
}async function send(z,k,v){
  pending++;seq++;
  try{
    const s=await request('/api/settings',{method:'POST',headers:{'X-Thermostat':'1'},body:new URLSearchParams({z,k,v})});
    msg('');show(s);
  }catch(e){msg('Not saved: '+(e.message||'no response'))}
  finally{pending--}
}
async function poll(){
  const n=seq;
  try{
    const s=await request('/api/status');
    if(!pending&&n===seq){show(s);if(document.getElementById('msg').textContent.startsWith('Lost'))msg('')}
  }catch(e){
    msg('Lost connection to thermostat');enable(false);
    document.getElementById('airRows').replaceChildren();document.getElementById('airState').textContent='Disconnected';
    ui.forEach(z=>{z.temp.textContent='--';z.state.textContent='Disconnected'});
  }
  setTimeout(poll,2000);
}
async function pip(on){
  const out=document.getElementById('pipKey');
  try{
    const r=await request('/api/pip',{method:'POST',headers:{'X-Thermostat':'1'},body:new URLSearchParams({on})});
    out.textContent=r.key?'In Pip: Friends > Add a friend. Use this thermostat\'s number address and this key: '+r.key:'Sharing is off and the key is erased.';
  }catch(e){out.textContent='Not changed: '+(e.message||'no response')}
}
const post=(url,data)=>request(url,{method:'POST',headers:{'X-Thermostat':'1'},body:new URLSearchParams(data)});
document.getElementById('logout').onclick=async()=>{try{await post('/logout',{})}catch(e){}location.href='/login'};
document.getElementById('account').onsubmit=async e=>{
  e.preventDefault();
  const o=document.getElementById('oldpw'),n=document.getElementById('newpw');
  try{await post('/api/password',{old:o.value,pass:n.value});o.value=n.value='';msg('Password changed. You are signed out on your other devices.')}
  catch(e){msg('Not changed: '+(e.message||'no response'))}
};
function showUsers(r){
  const box=document.getElementById('userList');box.replaceChildren();
  for(const u of r.users){
    const row=el('div','','row urow');
    row.append(el('span',u.name+(u.admin?' (admin)':'')+(u.hasPassword?'':', no password yet')+(u.me?', you':'')+(u.birthday?', birthday '+bdText(u.birthday):'')));
    const act=(label,data,ask)=>{const b=el('button',label);b.type='button';b.onclick=async()=>{if(ask&&!confirm(ask))return;try{showUsers(await post('/api/users',{name:u.name,...data}));msg('')}catch(e){msg('Not changed: '+(e.message||'no response'))}};row.append(b)};
    {const b=el('button','Birthday');b.type='button';b.onclick=async()=>{const v=prompt('Birthday for '+u.name+': month and day, like 03-18. Leave empty for none.',u.birthday||'');if(v===null)return;try{showUsers(await post('/api/users',{name:u.name,action:'birthday',v:v.trim()}));msg('')}catch(e){msg('Not changed: '+(e.message||'no response'))}};row.append(b)}
    if(!u.me){
      act(u.admin?'Make normal':'Make admin',{action:'admin',on:u.admin?0:1});
      act('Reset password',{action:'reset'},'Clear '+u.name+'\'s password? They will choose a new one when they next sign in, and anyone on your Wi-Fi could sign in as them until then.');
      act('Remove',{action:'remove'},'Remove '+u.name+'?');
    }
    box.append(row);
  }
}
document.getElementById('usersBox').ontoggle=async e=>{if(e.target.open)try{showUsers(await request('/api/users'))}catch(err){msg('Users not loaded: '+(err.message||'no response'))}};
document.getElementById('users').onsubmit=async e=>{
  e.preventDefault();
  const n=document.getElementById('uname'),a=document.getElementById('uadmin');
  try{showUsers(await post('/api/users',{action:'add',name:n.value,admin:a.checked?1:0}));n.value='';a.checked=false;msg('Added. They choose a password the first time they sign in.')}
  catch(e){msg('Not added: '+(e.message||'no response'))}
};
// ---- Birthdays ----
const MONTHS=['January','February','March','April','May','June','July','August','September','October','November','December'];
const bdText=s=>{const [m,d]=s.split('-').map(Number);return MONTHS[m-1].slice(0,3)+' '+d};
{const m=document.getElementById('bdM'),d=document.getElementById('bdD');m.append(new Option('None',''));MONTHS.forEach((n,i)=>m.append(new Option(n,String(i+1).padStart(2,'0'))));for(let i=1;i<=31;i++)d.append(new Option(i,String(i).padStart(2,'0')))}
let bdShown=null;
function showBirthday(me){if(!me||me.birthday===bdShown)return;const f=document.getElementById('bdayForm');if(f.contains(document.activeElement))return;bdShown=me.birthday;const [m,d]=(me.birthday||'-').split('-');document.getElementById('bdM').value=m||'';document.getElementById('bdD').value=d||'01'}
document.getElementById('bdayForm').onsubmit=async e=>{e.preventDefault();const m=document.getElementById('bdM').value,v=m?m+'-'+document.getElementById('bdD').value:'';
  try{const r=await post('/api/birthday',{v});bdShown=r.birthday;msg(r.birthday?'Saved: '+bdText(r.birthday)+'.':'Birthday removed.')}catch(err){msg('Not saved: '+(err.message||'no response'))}};
// ---- Watering timer on the screen (admins) ----
function showWt(r){const st={off:'off',waiting:'saved, checking within a minute',ok:'working',denied:'refused: copy the key again from its page',away:'can\'t reach it: check the address and that it is on',paused:'sharing is paused on the timer'};
  document.getElementById('wtState').textContent='News: '+(st[r.status]||r.status)+'. Readings: '+(st[r.readings]||r.readings)+'.';const a=document.getElementById('wtAddr');if(document.activeElement!==a)a.value=r.addr}
async function wtLoad(){try{showWt(await request('/api/watering-link'))}catch(e){}}
document.getElementById('wtSave').onclick=async()=>{const k=document.getElementById('wtKey'),w=document.getElementById('wtWkey');try{showWt(await post('/api/watering-link',{addr:document.getElementById('wtAddr').value,key:k.value,wkey:w.value}));k.value=w.value='';msg('')}catch(e){msg('Not saved: '+(e.message||'no response'))}};
document.getElementById('wtOff').onclick=async()=>{if(!confirm('Stop showing the watering timer on the screen and erase both its keys here?'))return;try{showWt(await post('/api/watering-link',{clear:1}));msg('')}catch(e){msg('Not changed: '+(e.message||'no response'))}};
document.querySelector('#pip details').addEventListener('toggle',e=>{if(e.target.open&&isAdmin)wtLoad()});
document.getElementById('pipOn').onclick=()=>pip(1);
document.getElementById('pipOff').onclick=()=>{if(confirm('Stop sharing with Pip and erase the key?'))pip(0)};
document.getElementById('fw').onsubmit=async e=>{
  e.preventDefault();
  const f=document.getElementById('fwfile').files[0];
  if(!f){msg('Choose the firmware file first');return}
  if(!confirm('Install '+f.name+'? The thermostat restarts and every relay switches off for a few seconds.'))return;
  const fd=new FormData();fd.append('firmware',f,f.name);
  msg('Uploading '+Math.round(f.size/1024)+' KB. Keep this page open...');
  try{
    const r=await fetch('/api/update',{method:'POST',headers:{'X-Thermostat':'1'},body:fd,cache:'no-store'});
    if(!r.ok)throw Error(await r.text()||'no response');
    msg('Installed. Restarting: the page comes back in about 30 seconds.');setTimeout(()=>location.reload(),30000);
  }catch(err){msg('Not updated: '+(err.message||'no response'))}
};
document.getElementById('wifi').onsubmit=async e=>{
  e.preventDefault();
  const name=document.getElementById('ssid'),pass=document.getElementById('pw');
  if(!confirm('Restart the thermostat with this Wi-Fi? All outputs switch off while it restarts.'))return;
  try{
    await request('/api/wifi',{method:'POST',headers:{'X-Thermostat':'1'},body:new URLSearchParams({name:name.value,pass:pass.value})});
    pass.value='';msg('Saved. Rejoin your home Wi-Fi and open http://thermostat.local/');
  }catch(e){msg('Not saved: '+(e.message||'no response'))}
};
// ---- Run time graphs: one per zone. Heating orange, cooling blue, fan aqua. ----
let isAdmin=false,rtData=null,rtRange='today';
const HEAT='#e76624',COOL='#338ced',FAN='#00a888',GRID='#2c3846',AXIS='#475563',INK2='#a9b7c4';
const CLOSED='#9887ef';
const CHARTS=[{title:'Wood stove',series:[[0,'Air open (heating)',HEAT],[4,'Air closed',CLOSED]]},{title:'Heat pump',series:[[1,'Heating',HEAT],[2,'Cooling',COOL]]},{title:'Fan',series:[[3,'Running',FAN]]}];
const TZ_GUESS={St_Johns:0,Halifax:1,Glace_Bay:1,Moncton:1,Goose_Bay:1,Toronto:2,New_York:2,Montreal:2,Nipigon:2,Thunder_Bay:2,Iqaluit:2,Detroit:2,Winnipeg:3,Chicago:3,Rankin_Inlet:3,Resolute:3,Regina:4,Swift_Current:4,Edmonton:5,Denver:5,Yellowknife:5,Cambridge_Bay:5,Inuvik:5,Whitehorse:6,Dawson:6,Creston:6,Fort_Nelson:6,Dawson_Creek:6,Phoenix:6,Vancouver:7,Los_Angeles:7};
function dur(s){s=Math.round(s);if(s<60)return s?'under 1 min':'0 min';const h=Math.floor(s/3600),m=Math.round(s%3600/60);return h?h+' h'+(m?' '+m+' min':''):m+' min'}
function ymd(n){return new Date(Math.floor(n/10000),Math.floor(n/100)%100-1,n%100)}
function key(d){return d.getFullYear()*10000+(d.getMonth()+1)*100+d.getDate()}
const NS='http://www.w3.org/2000/svg';
function sv(tag,a){const e=document.createElementNS(NS,tag);for(const k in a)e.setAttribute(k,a[k]);return e}
// Bins for the chosen range: [{label, tip, values:[seconds per series]}]
function bins(series){
  const d=rtData,out=[];
  if(rtRange==='today'){
    for(let h=0;h<24;h++)out.push({label:h%6?'':(h%12||12)+(h<12?' am':' pm'),tip:(h%12||12)+(h<12?' am':' pm')+' to '+((h+1)%12||12)+((h+1)%24<12?' am':' pm'),values:series.map(s=>d.ch[s[0]].hours[h])});
    return out;
  }
  const n=+rtRange,by={};for(const r of d.days)by[r[0]]=r;
  const last=d.today?ymd(d.today):new Date();
  for(let i=n-1;i>=0;i--){
    const day=new Date(last);day.setDate(last.getDate()-i);const r=by[key(day)];
    out.push({label:n===7?day.toLocaleDateString([],{weekday:'short'}):(i%5?'':day.getDate()+''),tip:day.toLocaleDateString([],{weekday:'short',month:'short',day:'numeric'}),values:series.map(s=>r?r[1+s[0]]:0)});
  }
  return out;
}
function niceMax(s){if(rtRange==='today')return 3600;const h=s/3600;for(const v of [1,2,4,6,8,12,16,20,24])if(h<=v)return v*3600;return 86400}
// Round up to 1, 2, 2.5 or 5 times a power of ten
function niceNum(v){if(!(v>0))return 1;const p=Math.pow(10,Math.floor(Math.log10(v)));for(const m of [1,2,2.5,5,10])if(v<=m*p*1.0000001)return m*p;return 10*p}
// c.series: [[counter,name,colour]] from run time. A derived chart also has
// c.out (its own [[,name,colour]]), c.map(seconds[],src) -> values[], c.fmt and c.detail.
function chart(c){
  const src=c.series.filter(s=>rtData.ch[s[0]].show);if(!src.length)return null;
  const raw=bins(src),series=c.out||src,fmt=c.fmt||dur;
  const b=c.map?raw.map(x=>({...x,raw:x.values,values:c.map(x.values,src)})):raw;
  const box=el('div','','chart');
  box.append(el('h3',c.title));
  const leg=el('div','','legend');
  for(const [i,[,name,col]] of series.entries()){const t=b.reduce((a,x)=>a+x.values[i],0);const s=el('span');const w=el('span','','sw');w.style.background=col;s.append(w,document.createTextNode(name+': '+(c.total?c.total(t,raw,src):fmt(t))));leg.append(s)}
  box.append(leg);
  const mx=Math.max(0,...b.flatMap(x=>x.values));
  const W=600,H=170,L=c.map?56:44,R=6,T=8,B=22,pw=W-L-R,ph=H-T-B,top=c.map?niceNum(mx):niceMax(Math.max(1,mx));
  const svg=sv('svg',{viewBox:`0 0 ${W} ${H}`,role:'img','aria-label':c.title+' run time, '+series.map(s=>s[1]).join(' and ')});
  for(const f of [0,.5,1]){const y=T+ph*(1-f);svg.append(sv('line',{x1:L,x2:W-R,y1:y,y2:y,stroke:f?GRID:AXIS,'stroke-width':1}));
    const t=sv('text',{x:L-6,y:y+4,'text-anchor':'end','font-size':12,fill:INK2});t.textContent=c.map?fmt(top*f):rtRange==='today'?Math.round(60*f)+(f?' min':''):dur(top*f).replace(' 0 min','');if(f)svg.append(t)}
  const bw=pw/b.length,k=series.length,gap=2,inner=bw*.78,w=Math.max(1,(inner-gap*(k-1))/k);
  b.forEach((bin,i)=>{
    const x0=L+i*bw+(bw-inner)/2;
    bin.values.forEach((v,j)=>{if(!v)return;const h=Math.max(1,ph*Math.min(1,v/top)),x=x0+j*(w+gap),y=T+ph-h,r=Math.min(4,w/2,h);
      svg.append(sv('path',{d:`M${x},${T+ph}V${y+r}Q${x},${y} ${x+r},${y}H${x+w-r}Q${x+w},${y} ${x+w},${y+r}V${T+ph}Z`,fill:series[j][2]}))});
    if(bin.label){const t=sv('text',{x:L+i*bw+bw/2,y:H-6,'text-anchor':'middle','font-size':12,fill:INK2});t.textContent=bin.label;svg.append(t)}
    const hit=sv('rect',{x:L+i*bw,y:T,width:bw,height:ph,fill:'transparent'});
    const tip=bin.tip+'\n'+series.map((s,j)=>s[1]+': '+fmt(bin.values[j])).join('\n')+(c.detail?c.detail(bin.raw,src):'');
    hit.onpointerenter=hit.onpointermove=e=>showTip(e,tip);hit.onpointerleave=hideTip;hit.onclick=e=>showTip(e,tip);
    svg.append(hit);
  });
  box.append(svg);return box;
}
function showTip(e,t){const p=document.getElementById('tip');p.textContent=t;p.hidden=false;const x=Math.min(e.clientX+12,innerWidth-p.offsetWidth-8);p.style.left=x+'px';p.style.top=Math.max(8,e.clientY-p.offsetHeight-12)+'px'}
function hideTip(){document.getElementById('tip').hidden=true}
function showRuntime(){
  const d=rtData;if(!d)return;
  const now=d.ch.filter(c=>c.on).map(c=>c.name+' now, for '+dur(c.runSec)+(c.since?' (since '+new Date(c.since*1000).toLocaleTimeString([],{hour:'numeric',minute:'2-digit'})+')':''));
  document.getElementById('rtNow').textContent=(now.length?now.join('. '):'Nothing is running now.')+(d.synced?'':' Waiting for the internet clock: time is still counted and dated once it arrives.');
  for(const b of document.querySelectorAll('#rtRange button'))b.setAttribute('aria-pressed',b.dataset.r===rtRange);
  const box=document.getElementById('rtCharts');box.replaceChildren(...CHARTS.map(chart).filter(Boolean));
  showCost();
  const body=document.getElementById('rtRuns');body.replaceChildren();
  if(!d.runs.length){const r=el('tr');const td=el('td','No finished runs yet.');td.colSpan=3;r.append(td);body.append(r)}
  for(const [c,t,s] of d.runs){const r=el('tr');r.append(el('td',t?new Date(t*1000).toLocaleString([],{weekday:'short',month:'short',day:'numeric',hour:'numeric',minute:'2-digit'}):'Time unknown'),el('td',d.ch[c].name),el('td',dur(s)));body.append(r)}
  document.getElementById('rtTotal').textContent='Since counting began: '+d.ch.filter(c=>c.show).map(c=>c.name+' '+dur(c.total)).join(', ')+'.';
  const tzRow=document.getElementById('tzRow');tzRow.hidden=!isAdmin;
  const sel=document.getElementById('tz');if(document.activeElement!==sel)sel.value=d.tz;
  if(isAdmin&&!d.tzChosen&&!tzTried){tzTried=true;const g=TZ_GUESS[(Intl.DateTimeFormat().resolvedOptions().timeZone||'').split('/').pop()];if(g!==undefined)setTz(g)}
}
// ---- Cost and wood: run seconds times the rates entered below ----
// Electricity counters 0 stove blower, 1 heat pump heating, 2 heat pump cooling, 3 fan use rates 1..4; rate 0 is $/kWh.
// Wood: a load lasts rate 5 hours with the air open (counter 0) and rate 6 hours closed (counter 4); rate 7 loads a cord, rate 8 $ a cord.
const COST='#d28e05',WOOD='#e24d8b';
const money=v=>'$'+(v<10?v.toFixed(2):Math.round(v).toLocaleString());
const loads=v=>(v<10?(+v.toFixed(1)).toString():Math.round(v).toLocaleString())+(Math.abs(v-1)<.05?' load':' loads');
const cords=v=>(v<1?+v.toFixed(2):+v.toFixed(1))+(v===1?' cord':' cords');
const kwh=v=>(v<10?+v.toFixed(2):Math.round(v).toLocaleString())+' kWh';
function showCost(){
  const d=rtData,r=d.rates||[0,0,0,0,0,0,0,0,0],price=r[0],box=document.getElementById('costCharts'),out=[];
  const elec=[0,1,2,3].filter(i=>r[1+i]>0).map(i=>[i,d.ch[i].name,COOL]);
  const kWhOf=(secs,src)=>secs.reduce((a,s,j)=>a+s/3600*r[1+src[j][0]],0);
  if(elec.length&&price>0)out.push(chart({title:'Electricity cost',series:elec,out:[[,'Electricity',COST]],fmt:money,
    map:(v,src)=>[kWhOf(v,src)*price],
    total:(t,raw,src)=>money(t)+' ('+kwh(t/price)+')',
    detail:(v,src)=>'\n'+src.map((s,j)=>s[1]+': '+money(v[j]/3600*r[1+s[0]]*price)).join('\n')}));
  const life=c=>c===0?r[5]:r[6],perCord=r[7],cordPrice=r[8];
  const woodExtra=n=>perCord>0?' ('+cords(n/perCord)+(cordPrice>0?', '+money(n/perCord*cordPrice):'')+')':'';
  if(r[5]>0||r[6]>0)out.push(chart({title:'Wood burned',series:[[0,'Air open',HEAT],[4,'Air closed',CLOSED]],out:[[,'Wood',WOOD]],fmt:loads,
    map:(v,src)=>[v.reduce((a,s,j)=>a+(life(src[j][0])>0?s/3600/life(src[j][0]):0),0)],
    total:t=>loads(t)+woodExtra(t),
    detail:(v,src)=>{const n=v.reduce((a,s,j)=>a+(life(src[j][0])>0?s/3600/life(src[j][0]):0),0);return woodExtra(n)?'\n'+woodExtra(n).slice(2,-1):''}}));
  box.replaceChildren(...out.filter(Boolean));
  const miss=[];if(!(price>0))miss.push('your electricity price');if(!elec.length)miss.push('the power of the heat pump or fan');
  if(!(r[5]>0))miss.push('how long a load lasts with the air open');if(!(r[6]>0))miss.push('how long a load lasts with the air closed');
  if(!(perCord>0))miss.push('loads in a cord');else if(!(cordPrice>0))miss.push('the price of a cord');
  document.getElementById('costHint').textContent=miss.length?'To see '+(out.length?'the rest':'these graphs')+', enter '+miss.join(', ')+' under Rates.':'';
  calShow();
  for(const inp of document.querySelectorAll('#rates input[data-k]')){inp.disabled=!isAdmin;if(document.activeElement!==inp)inp.value=r[+inp.dataset.k]||''}
  document.getElementById('rateHint').textContent=isAdmin?"Your price and each zone's power, from the bill and the nameplates. Cost and wood are worked out from the run time.":'Only an admin can change the rates.';
}
// ---- Wood calibration: scale both "a load lasts" times so the estimate matches what was burned ----
function calHours(){
  const d=rtData,v=$i('calSince').value;if(!d||!v)return null;
  const since=+v.replace(/-/g,'');let open=0,closed=0;
  for(const r of d.days)if(r[0]>=since){open+=r[1];closed+=r[5]||0}
  return {open:open/3600,closed:closed/3600};
}
function calShow(){
  const d=rtData;if(!d)return;const s=$i('calSince'),info=$i('calInfo');
  const days=d.days.map(r=>r[0]).sort();
  if(days.length){const f=n=>String(n).replace(/(\d{4})(\d\d)(\d\d)/,'$1-$2-$3');s.min=f(days[0]);s.max=f(days[days.length-1]);if(!s.value)s.value=s.min}
  for(const e of ['calSince','calAmt','calUnit','calGo'])$i(e).disabled=!isAdmin;
  const h=calHours();
  info.textContent=!days.length?'No days counted yet.':h?'The stove had the air open '+(+h.open.toFixed(1))+' h and closed '+(+h.closed.toFixed(1))+' h since then.':'';
}
const $i=id=>document.getElementById(id);
$i('calSince').onchange=calShow;
$i('calGo').onclick=async()=>{
  const msg=t=>$i('calInfo').textContent=t;   // shown beside the button, not at the top of the page
  const r=rtData.rates,h=calHours(),amt=parseFloat($i('calAmt').value);
  if(!h||!(amt>0)){msg('Enter a date and how much wood was burned.');return}
  let loadsBurned=amt;
  if($i('calUnit').value==='cords'){if(!(r[7]>0)){msg('Enter loads in a cord first, or give the amount in loads.');return}loadsBurned=amt*r[7]}
  let open=r[5]>0?r[5]:0,closed=r[6]>0?r[6]:0;
  if(!open&&!closed){open=4;closed=11}else if(!open)open=closed*4/11;else if(!closed)closed=open*11/4;
  const est=h.open/open+h.closed/closed;
  if(!(est>0)){msg('The stove has no counted time since that date.');return}
  const f=est/loadsBurned,no=open*f,nc=closed*f;   // more wood than estimated -> loads last less long
  if(no>72||nc>72||no<.1){msg('That gives a load lasting '+no.toFixed(1)+' h open and '+nc.toFixed(1)+' h closed, which looks wrong. Check the date and amount.');return}
  if(!confirm('A load would last '+(+no.toFixed(1))+' h with the air open and '+(+nc.toFixed(1))+' h closed (now '+(+open.toFixed(1))+' and '+(+closed.toFixed(1))+'). Save?'))return;
  try{await post('/api/rates',{k:5,v:no.toFixed(2)});rtData=await post('/api/rates',{k:6,v:nc.toFixed(2)});showRuntime();msg('Wood calibrated.')}
  catch(e){msg('Not saved: '+(e.message||'no response'))}
};
document.getElementById('rates').onsubmit=e=>{e.preventDefault();document.activeElement.blur()};
for(const inp of document.querySelectorAll('#rates input[data-k]'))inp.onchange=async()=>{
  const v=inp.value.trim()===''?'0':inp.value.trim();
  try{rtData=await post('/api/rates',{k:inp.dataset.k,v});showRuntime()}catch(e){msg('Rate not saved: '+(e.message||'no response'))}};
let tzTried=false;
async function setTz(v){try{await post('/api/timezone',{tz:v});loadRuntime()}catch(e){msg('Time zone not saved: '+(e.message||'no response'))}}
document.getElementById('tz').onchange=e=>setTz(e.target.value);
for(const b of document.querySelectorAll('#rtRange button'))b.onclick=()=>{rtRange=b.dataset.r;showRuntime()};
async function loadRuntime(){try{rtData=await request('/api/runtime');showRuntime()}catch(e){}}
async function rtLoop(){await loadRuntime();setTimeout(rtLoop,30000)}

// ---- Temperatures: each zone's temperature, its target and hysteresis band, and when it called ----
let tlData=null,tlHours=6;
const TEMP='#e8eef3',SETC='#a9b7c4',BANDC='rgba(169,183,196,.16)',ZCOL=[HEAT,COOL,FAN];
const hm=d=>d.toLocaleTimeString([],{hour:'numeric',minute:'2-digit'});
function tlSlice(z){const n=Math.min(z.t.length,Math.round(tlHours*3600/tlData.step)),s=z.t.length-n;return{t:z.t.slice(s),set:z.set.slice(s),on:z.on.slice(s)}}
function tlTime(i,n){return new Date(Date.now()-(tlData.age+(n-1-i)*tlData.step)*1000)}
function tlChart(z){
  const d=tlSlice(z),n=d.t.length,half=z.hyst/2,vals=[];if(n<2)return null;
  d.t.forEach(v=>v!=null&&vals.push(v/10));d.set.forEach(v=>v!=null&&vals.push(v/10+half,v/10-half));if(!vals.length)return null;
  let lo=Math.floor((Math.min(...vals)-.3)*2)/2,hi=Math.ceil((Math.max(...vals)+.3)*2)/2;if(hi-lo<2){const m=(hi+lo)/2;lo=m-1;hi=m+1}
  const W=600,H=214,L=44,R=8,T=8,B=22,CS=12,ph=H-T-B-CS-6,pw=W-L-R,X=i=>L+i*pw/(n-1),Y=v=>T+ph*(1-(v-lo)/(hi-lo)),call=z.mode===2?COOL:HEAT;
  const box=el('div','','chart');box.append(el('h3',z.name));
  const leg=el('div','','legend');
  for(const [name,col] of [['Temperature',TEMP],['Target',SETC],['Hysteresis band','#56636f'],['Calling',call]]){const s=el('span'),w=el('span','','sw');w.style.background=col;s.append(w,document.createTextNode(name));leg.append(s)}
  box.append(leg);
  const svg=sv('svg',{viewBox:`0 0 ${W} ${H}`,role:'img','aria-label':z.name+': temperature, target, hysteresis band and calling over the last '+tlHours+' hours'});
  const g=hi-lo>8?2:hi-lo>4?1:.5;
  for(let v=Math.ceil(lo/g)*g;v<=hi+1e-9;v+=g){const y=Y(v);svg.append(sv('line',{x1:L,x2:W-R,y1:y,y2:y,stroke:GRID,'stroke-width':1}));const t=sv('text',{x:L-6,y:y+4,'text-anchor':'end','font-size':12,fill:INK2});t.textContent=(+v.toFixed(1))+'°';svg.append(t)}
  const runs=[];let cur=null;d.set.forEach((v,i)=>{if(v==null){cur=null;return}if(!cur){cur=[];runs.push(cur)}cur.push(i)});
  for(const r of runs){
    const up=r.map(i=>X(i)+','+Y(d.set[i]/10+half)),dn=r.slice().reverse().map(i=>X(i)+','+Y(d.set[i]/10-half));
    svg.append(sv('polygon',{points:up.concat(dn).join(' '),fill:BANDC}));
    svg.append(sv('polyline',{points:r.map(i=>X(i)+','+Y(d.set[i]/10)).join(' '),fill:'none',stroke:SETC,'stroke-width':1.5,'stroke-dasharray':'5 4'}));
  }
  let seg=[];const flush=()=>{if(seg.length>1)svg.append(sv('polyline',{points:seg.join(' '),fill:'none',stroke:TEMP,'stroke-width':2,'stroke-linejoin':'round'}));seg=[]};
  d.t.forEach((v,i)=>{if(v==null)flush();else seg.push(X(i)+','+Y(v/10))});flush();
  const cy=T+ph+6,bw=pw/n;
  svg.append(sv('rect',{x:L,y:cy,width:pw,height:CS,fill:'#1a232d',rx:2}));
  d.on.forEach((v,i)=>{if(v>0)svg.append(sv('rect',{x:L+i*bw,y:cy,width:Math.max(1,bw),height:CS,fill:call,'fill-opacity':Math.max(.3,v/tlData.step)}))});
  for(const f of [0,.5,1]){const i=Math.round(f*(n-1)),t=sv('text',{x:X(i),y:H-5,'text-anchor':f===0?'start':f===1?'end':'middle','font-size':12,fill:INK2});t.textContent=hm(tlTime(i,n));svg.append(t)}
  const cross=sv('line',{y1:T,y2:cy+CS,stroke:INK2,'stroke-width':1,visibility:'hidden'});svg.append(cross);
  const hit=sv('rect',{x:L,y:T,width:pw,height:ph+CS+6,fill:'transparent'});
  const at=e=>{const r=svg.getBoundingClientRect(),x=(e.clientX-r.left)*W/r.width,i=Math.max(0,Math.min(n-1,Math.round((x-L)/pw*(n-1))));
    cross.setAttribute('x1',X(i));cross.setAttribute('x2',X(i));cross.setAttribute('visibility','visible');
    showTip(e,hm(tlTime(i,n))+'\nTemperature: '+(d.t[i]==null?'no reading':(d.t[i]/10).toFixed(1)+' °C')+(d.set[i]==null?'\nZone off':'\nTarget: '+(d.set[i]/10).toFixed(1)+' °C (band '+(d.set[i]/10-half).toFixed(1)+' to '+(d.set[i]/10+half).toFixed(1)+')')+'\nCalling: '+Math.round(d.on[i]/tlData.step*100)+' %')};
  hit.onpointerenter=hit.onpointermove=hit.onclick=at;hit.onpointerleave=()=>{cross.setAttribute('visibility','hidden');hideTip()};
  svg.append(hit);box.append(svg);return box;
}
// Calling ratio: how much of each 15 min, 30 min or hour each zone called
function tlRatio(){
  const zs=tlData.z.map((z,i)=>[z,i]).filter(([z])=>z.enabled&&z.t.length);if(!zs.length)return null;
  const step=tlData.step,per=tlHours<=2?900:tlHours<=6?1800:3600,k=per/step,sl=zs.map(([z])=>tlSlice(z)),n=sl[0].on.length,nb=Math.ceil(n/k);
  const bins=[];
  for(let b=0;b<nb;b++){const i1=n-(nb-1-b)*k,i0=Math.max(0,i1-k);bins.push({i1,vals:sl.map(s=>{let on=0,c=0;for(let i=i0;i<i1;i++){on+=s.on[i];c++}return c?on/(c*step):0})})}
  const box=el('div','','chart');box.append(el('h3','Calling ratio (share of each '+(per<3600?per/60+' min':'hour')+' spent calling)'));
  const leg=el('div','','legend');
  zs.forEach(([z,zi],j)=>{const s=el('span'),w=el('span','','sw');w.style.background=ZCOL[zi];const tot=sl[j].on.reduce((a,v)=>a+v,0)/(sl[j].on.length*step);s.append(w,document.createTextNode(z.name+': '+Math.round(tot*100)+' %'));leg.append(s)});
  box.append(leg);
  const W=600,H=170,L=44,R=6,T=8,B=22,pw=W-L-R,ph=H-T-B;
  const svg=sv('svg',{viewBox:`0 0 ${W} ${H}`,role:'img','aria-label':'Calling ratio by zone'});
  for(const f of [0,.5,1]){const y=T+ph*(1-f);svg.append(sv('line',{x1:L,x2:W-R,y1:y,y2:y,stroke:f?GRID:AXIS,'stroke-width':1}));if(f){const t=sv('text',{x:L-6,y:y+4,'text-anchor':'end','font-size':12,fill:INK2});t.textContent=f*100+' %';svg.append(t)}}
  const bw=pw/nb,kk=zs.length,gap=2,inner=bw*.78,w=Math.max(1,(inner-gap*(kk-1))/kk);
  bins.forEach((bin,i)=>{
    const x0=L+i*bw+(bw-inner)/2;
    bin.vals.forEach((v,j)=>{if(!v)return;const h=Math.max(1,ph*v),x=x0+j*(w+gap),y=T+ph-h,r=Math.min(4,w/2,h);
      svg.append(sv('path',{d:`M${x},${T+ph}V${y+r}Q${x},${y} ${x+r},${y}H${x+w-r}Q${x+w},${y} ${x+w},${y+r}V${T+ph}Z`,fill:ZCOL[zs[j][1]]}))});
    const end=tlTime(bin.i1-1,n);
    if(i===0||i===nb-1||i===Math.floor(nb/2)){const t=sv('text',{x:L+i*bw+bw/2,y:H-6,'text-anchor':'middle','font-size':12,fill:INK2});t.textContent=hm(end);svg.append(t)}
    const hit=sv('rect',{x:L+i*bw,y:T,width:bw,height:ph,fill:'transparent'});
    const tip='To '+hm(end)+'\n'+zs.map(([z],j)=>z.name+': '+Math.round(bin.vals[j]*100)+' %').join('\n');
    hit.onpointerenter=hit.onpointermove=hit.onclick=e=>showTip(e,tip);hit.onpointerleave=hideTip;svg.append(hit);
  });
  box.append(svg);return box;
}
// Hysteresis helper: cycles, run lengths and swing, and a suggestion
const TL_AIM=[{name:'wood stove',on:15,cph:2},{name:'heat pump',on:10,cph:3},{name:'fan',on:5,cph:4}];
function tlStats(z){
  const d=tlSlice(z),step=tlData.step,n=d.on.length,runs=[];
  for(let i=0;i<n;i++){const s=d.on[i]>=step/2;if(runs.length&&runs[runs.length-1][0]===s)runs[runs.length-1][1]++;else runs.push([s,1])}
  const whole=runs.slice(1,-1),on=whole.filter(r=>r[0]).map(r=>r[1]*step/60),off=whole.filter(r=>!r[0]).map(r=>r[1]*step/60);
  const errs=[],temps=[];for(let i=0;i<n;i++)if(d.t[i]!=null&&d.set[i]!=null){errs.push((d.t[i]-d.set[i])/10*(z.mode===2?-1:1));temps.push(d.t[i]/10)}
  temps.sort((a,b)=>a-b);const pct=p=>temps[Math.min(temps.length-1,Math.floor(p*temps.length))];
  const hours=n*step/3600,starts=runs.filter((r,i)=>r[0]&&i>0).length,avg=a=>a.length?a.reduce((x,y)=>x+y,0)/a.length:0;
  return{hours,starts,cph:starts/hours,on:avg(on),off:avg(off),onN:on.length,ratio:d.on.reduce((a,v)=>a+v,0)/(n*step),
    swing:temps.length>4?pct(.95)-pct(.05):0,over:errs.length?Math.max(...errs)-z.hyst/2:0,under:errs.length?-z.hyst/2-Math.min(...errs):0,n:errs.length}
}
function tlHelp(){
  const box=document.getElementById('tlHelp');box.replaceChildren();
  tlData.z.forEach((z,i)=>{
    if(!z.enabled)return;
    const card=el('div','','help'),aim=TL_AIM[z.type]||TL_AIM[1],st=tlStats(z),r1=v=>(+v.toFixed(1)).toString();
    card.append(el('h4',z.name+': hysteresis '+r1(z.hyst)+' °C (band ±'+(+(z.hyst/2).toFixed(2))+')'));
    const max=z.type===0?Math.min(2.5,Math.floor(2*(z.drop-.25)*10)/10):2.5,min=.5;
    const off=z.type===2?z.mode!==1:z.mode===0;
    if(off){card.append(el('p','Off, or not on Auto: nothing to judge.'));box.append(card);return}
    card.append(el('p','Over '+r1(st.hours)+' h: '+st.starts+' starts ('+r1(st.cph)+' an hour), calling '+Math.round(st.ratio*100)+' % of the time'+(st.onN?', runs of about '+Math.round(st.on)+' min with '+Math.round(st.off)+' min off between':'')+'.'));
    if(st.n>4)card.append(el('p','Temperature swing about '+r1(st.swing)+' °C. '+(st.over>.05?'Went '+r1(st.over)+' °C past the top of the band. ':'')+(st.under>.05?'Fell '+r1(st.under)+' °C below the bottom of the band.':'')));
    let say='',to=null;
    if(st.onN<2&&st.starts<3)say='Not enough on and off cycles yet to judge. Check again after a few hours of '+(z.mode===2?'cooling':'heating')+', or pick 24 hours.';
    else if(st.on<aim.on||st.cph>aim.cph){
      to=Math.min(max,Math.round((z.hyst+.5)*10)/10);
      say='Short cycling for a '+aim.name+' (aim for runs of '+aim.on+' min or more, '+aim.cph+' starts an hour or fewer). '+(to>z.hyst?'Try a wider band: '+r1(to)+' °C.':'It is already as wide as allowed'+(z.type===0?' with the emergency shutdown drop of '+r1(z.drop)+' °C':'')+'.');
    }else if((st.over>.7||st.under>.7)&&z.hyst>min&&st.on>=aim.on*1.5&&st.cph<=aim.cph*.75){
      to=Math.max(min,Math.round((z.hyst-.5)*10)/10);
      say='Runs are long and the room overshoots the band, as heavy or slow heat does. A narrower band stops it sooner: try '+r1(to)+' °C. If it still overshoots, lower the target instead.';
    }else say='Looks good: runs are long enough and the swing stays near the band. No change needed.';
    card.append(el('p',say));
    if(to!==null&&to!==z.hyst){const b=el('button','Use '+r1(to)+' °C');b.onclick=async()=>{await send(i,'hyst',to);loadTemps()};card.append(b)}
    box.append(card);
  });
}
function showTemps(){
  if(!tlData)return;
  for(const b of document.querySelectorAll('#tlRange button'))b.setAttribute('aria-pressed',+b.dataset.h===tlHours);
  const have=tlData.z.some(z=>z.t.length>1);
  document.getElementById('tlNote').textContent=have?'A reading every 2 minutes, kept for 24 hours. A restart starts it again.':'Collecting: the first points appear after about 4 minutes.';
  const box=document.getElementById('tlCharts');box.replaceChildren(...(have?tlData.z.filter(z=>z.enabled).map(tlChart).filter(Boolean):[]));
  const ra=document.getElementById('tlRatio');ra.replaceChildren(...(have?[tlRatio()].filter(Boolean):[]));
  tlHelp();
}
for(const b of document.querySelectorAll('#tlRange button'))b.onclick=()=>{tlHours=+b.dataset.h;showTemps()};
async function loadTemps(){try{tlData=await request('/api/temps');showTemps()}catch(e){}}
async function tlLoop(){await loadTemps();setTimeout(tlLoop,120000)}
poll();rtLoop();tlLoop();</script></body></html>)HTML";
