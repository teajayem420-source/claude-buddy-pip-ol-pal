const $ = id => document.getElementById(id);
const esc = s => String(s).replace(/[&<>"]/g, c => ({ '&': '&amp;', '<': '&lt;', '>': '&gt;', '"': '&quot;' }[c]));
const STOVE = 0, PUMP = 1, FAN = 2;

// data = the last good answer, at = when. link: wait, ok, login or offline.
const T = { title: 'Thermostat', page: 'http://thermostat.local/', get: '/thermostat/status', data: null, at: 0, link: 'wait', err: '' };
const W = { title: 'Watering', page: 'http://watering.local/', get: '/watering/state', data: null, at: 0, link: 'wait', err: '' };
const boards = { t: T, w: W };

// ---------- talking to the boards ----------
async function load(b) {
  if (b.busy) return;
  b.busy = true;
  const turn = b.turn = (b.turn || 0) + 1;
  try {
    const r = await fetch(b.get, { signal: AbortSignal.timeout(25000) });
    if (b.turn !== turn) return;   // a command was sent meanwhile, so this answer is old
    if (r.ok) { b.data = await r.json(); b.at = Date.now(); b.link = 'ok'; b.err = ''; }
    else if (r.status === 401 || r.status === 403) { b.link = 'login'; b.data = null; if (r.status === 403) b.err = 'first'; }
    else b.link = 'offline';
  } catch { if (b.turn === turn) b.link = 'offline'; }
  finally { b.busy = false; render(); if (b === T) loadExtras(); }
}
async function post(b, path, fields) {
  b.turn = (b.turn || 0) + 1;
  let r;
  try { r = await fetch(path, { method: 'POST', headers: { 'X-Home': '1', 'Content-Type': 'application/x-www-form-urlencoded' }, body: new URLSearchParams(fields).toString(), signal: AbortSignal.timeout(25000) }); }
  catch { throw new Error('The hub did not answer. Nothing may have changed.'); }
  const text = await r.text();
  if (r.status === 401 && !path.endsWith('/login')) { b.link = 'login'; b.data = null; }
  if (r.status === 502) { b.link = 'offline'; throw new Error(b.title + ' did not answer. Check it before trying again.'); }
  if (!r.ok) throw new Error(text || 'That did not work');
  return text;
}
async function command(b, path, fields) {
  try {
    const text = await post(b, path, fields);
    if (b === T && text.startsWith('{"zones"')) { T.data = JSON.parse(text); T.at = Date.now(); T.link = 'ok'; }
  } catch (e) { toast(e.message); }
  b.busy = false;
  await load(b);
}

// ---------- the person signed in to the thermostat ----------
// Their layout is kept on the hub, so it is the same on every device they sign in on.
let person = null, people = null, runs = null, extrasAt = 0, layoutTimer = null;
function setPerson() {
  const name = T.link === 'login' ? null : T.data && T.data.me ? T.data.me.name : person;
  if (name === person) return;
  person = name; people = runs = null; extrasAt = 0; shareKey = '';
  clearTimeout(layoutTimer); layoutTimer = null;
  if (person) syncLayout();
}
async function syncLayout() {
  const who = person, version = layoutVersion;
  if (!who || editing || layoutTimer) return;
  let saved;
  try { const r = await fetch('/me/layout', { signal: AbortSignal.timeout(25000) }); if (!r.ok) return; saved = await r.json(); } catch { return; }
  if (who !== person || editing || version !== layoutVersion) return;   // changed here meanwhile
  const owner = readLocal('homeLayoutOwner');
  if (saved) setLayout(saved);
  else if (owner && owner !== who) setLayout({});   // someone else's layout was on this device
  else sendLayout();
  writeLocal('homeLayoutOwner', who);
  writeLocal('homeLayout', JSON.stringify(layout));
  render();
}
async function sendLayout() {
  layoutTimer = null;
  const who = person;
  if (!who) return;
  try {
    const r = await fetch('/me/layout', { method: 'POST', headers: { 'X-Home': '1', 'Content-Type': 'application/json' }, body: JSON.stringify({ order: layout.order, hidden: layout.hidden }), signal: AbortSignal.timeout(25000) });
    if (!r.ok) throw 0;
    writeLocal('homeLayoutOwner', who);
  } catch { if (who === person) { toast('Your layout is not synced yet. Trying again.'); layoutTimer = setTimeout(sendLayout, 15000); } }
}
// The people list (admins only, as on the thermostat) and the run times, once a minute.
async function loadExtras() {
  if (T.link !== 'ok' || !person || Date.now() - extrasAt < 60000) return;
  extrasAt = Date.now();
  const who = person, admin = T.data.me.admin;
  const get = async path => { try { const r = await fetch(path, { signal: AbortSignal.timeout(25000) }); return r.ok ? await r.json() : null; } catch { return null; } };
  const r = await get('/thermostat/runtime'), u = admin ? await get('/thermostat/users') : null;
  if (who !== person) return;
  if (r) runs = r;
  people = admin ? (u ? u.users : people) : null;
  render();
  syncLayout();
  await loadTemps();   // after the others: the board answers one thing at a time
}

// Gadgets nearby: what the thermostat, the watering timer and the PC heard, joined by desktop Pip once a minute.
let gadgets = null, gadgetsAt = 0;
async function loadGadgets() {
  if (document.hidden || T.link !== 'ok' || !person || Date.now() - gadgetsAt < 30000) return;
  gadgetsAt = Date.now();
  const who = person;
  try {
    const r = await fetch('/gadgets', { signal: AbortSignal.timeout(25000) });
    if (r.ok && who === person) { gadgets = await r.json(); render(); }
  } catch { }
}
function gadgetsWidget() {
  if (!gadgets || !person) return null;
  const age = t => Math.max(0, (Date.now() - Date.parse(t)) / 1000);
  const old = !gadgets.checked || age(gadgets.checked) > 300, list = gadgets.nearby || [], now = old ? [] : list.filter(g => g.now), fresh = now.filter(g => !g.known && !g.quiet);
  const row = g => `<li><span>${esc(g.label)}${!g.known && !g.quiet ? ' <b class="bad">new</b>' : ''}<br><small>${esc([g.what, g.via, g.quiet].filter(Boolean).join(', '))}</small></span>` +
    `<b>${esc(g.near)}<br><small>${g.by.map(b => `${g.by.length > 1 ? esc(b.name) + ' ' : ''}${+b.rssi} dBm`).join('<br>')}<br>${ago(age(g.last))}</small></b></li>`;
  return { cls: 'wide', html: top2('Gadgets nearby', old ? 'Not updating' : fresh.length ? `${fresh.length} new` : `${now.length} now`, old || fresh.length ? 'bad' : 'good') +
    (old ? '<p class="note">Desktop Pip collects these. Check that he is running on the PC.</p>' : '') +
    `<p class="note">Listening: ${(gadgets.places || []).map(p => esc(p.name) + (p.ok ? '' : p.status === 'off' ? ' (not listening)' : ' (no answer)')).join(', ') || 'nobody yet'}</p>` +
    (list.length ? '<p class="note">The name on the right is where it sounds strongest. Trackers change their identity, so one can show up more than once.</p><ul class="list">' + list.slice(0, 12).map(row).join('') + '</ul>' : '<p class="note">Nothing heard in the last hour.</p>') +
    (list.length > 12 ? `<p class="note">And ${list.length - 12} more</p>` : '') };
}

// ---------- desktop Pip ----------
// Desktop Pip leads: the hub's Pip copies its colour, outfit and background, dances when it
// dances to Spotify, and repeats what it says. If anyone signed in has turned sharing on, this
// page also passes one line of house news to the hub for desktop Pip to read.
let sharing = false, shareKey = '', told = { text: '', at: 0 }, desk = { jam: false, song: '', say: '' };
async function pipLook() {
  if (document.hidden) return;
  try {
    const r = await fetch('/pip-look', { signal: AbortSignal.timeout(10000) });
    if (!r.ok) return;
    const l = await r.json();
    Pip.wear(l);
    desk = { jam: l.jam === true, song: String(l.song || ''), say: String(l.say || '') };
    if (sharing !== l.sharing) { sharing = l.sharing; if (!sharing) shareKey = ''; render(); }
  } catch { }
}
// Desktop Pip announces every change, so this leaves out numbers, and waits until the page can
// see both boards. A board counts as lost only after 2 minutes without an answer.
function houseLine() {
  for (const b of [T, W]) if (!b.data || (b.link !== 'ok' && Date.now() - b.at < 120000)) return '';
  const list = news(true), first = look => list.find(l => l[1] === look);
  const line = first('alarm') || first('puzzled') || list.find(l => l[0] === 'rain') || first('warm') || list[0];
  return line ? line[2].replace(/ (to|at) -?[\d.]+°/, '').replace(/ \(-?\d+%\)/, '') : '';
}
async function tellPip() {
  if (!sharing || T.link !== 'ok' || document.hidden) return;
  const text = houseLine(), since = Date.now() - told.at;
  if (!text || since < (text === told.text ? 120000 : 15000)) return;
  told = { text, at: Date.now() };
  try { await fetch('/pip-news', { method: 'POST', headers: { 'X-Home': '1', 'Content-Type': 'application/x-www-form-urlencoded' }, body: new URLSearchParams({ say: text }).toString(), signal: AbortSignal.timeout(25000) }); } catch { }
}

// ---------- small pieces ----------
let toastTimer;
function toast(text) { const t = $('toast'); t.textContent = text; t.classList.add('show'); clearTimeout(toastTimer); toastTimer = setTimeout(() => t.classList.remove('show'), 5000); }
const deg = v => v.toFixed(1) + '°';
const minutes = s => s >= 60 ? Math.ceil(s / 60) + ' min' : s + ' s';
const hhmm = m => String(Math.floor(m / 60)).padStart(2, '0') + ':' + String(m % 60).padStart(2, '0');
const top2 = (name, tag, cls) => `<div class="top"><h2>${esc(name)}</h2><span class="tag ${cls || ''}">${esc(tag)}</span></div>`;

// Starting heat needs a second tap, so a stray touch cannot do it.
let sure = null, sureTimer;
function button(act, label, opts = {}) {
  const asking = sure === act;
  return `<button data-act="${esc(act)}"${opts.ask ? ' data-ask="1"' : ''}${opts.pressed !== undefined ? ` aria-pressed="${opts.pressed}"` : ''}${opts.name ? ` aria-label="${esc(opts.name)}"` : ''} class="${asking ? 'sure' : opts.cls || ''}"${opts.open !== undefined ? ` aria-expanded="${opts.open}"` : ''}${opts.off ? ' disabled' : ''}>${asking ? 'Tap again' : esc(label)}</button>`;
}
const choices = (name, act, now, list, off) => `<div class="seg" role="group" aria-label="${esc(name)}">` +
  list.map(([v, label, ask]) => button(act + ':' + v, label, { pressed: v === now, ask: ask && v !== now, off })).join('') + '</div>';

// Targets change on screen at once and are sent when you stop tapping.
const pending = {};
const target = (z, k) => { const p = pending[z + k]; return p ? p.v : T.data.zones[z][k]; };
const stepper = (label, z, k, off) => `<div class="step">${button(`temp:${z}:${k}:-0.5`, '−', { name: label + ' lower', off })}<output>${deg(target(z, k))}</output>${button(`temp:${z}:${k}:0.5`, '+', { name: label + ' higher', off })}</div>`;
const LIMIT = { '0heat': [5, 35], '1heat': [10, 30], '1cool': [16, 32], '2heat': [5, 40] };
function nudge(z, k, by) {
  const id = z + k, [lo, hi] = LIMIT[id], p = pending[id] || (pending[id] = {});
  p.v = Math.min(hi, Math.max(lo, (p.v ?? T.data.zones[z][k]) + by));
  clearTimeout(p.timer);
  p.timer = setTimeout(async () => { const v = p.v; await command(T, '/thermostat/settings', { z, k, v }); if (pending[id] === p && p.v === v) { delete pending[id]; render(); } }, 900);
}

// ---------- everything else the boards send ----------
// Each widget keeps its short face. "More" opens the rest of its readings. A row is [label, value],
// or [heading]. rest() adds whatever a board sends that this page has no words for yet, so new
// firmware shows up by itself.
const opened = new Set();
const yes = v => v ? 'Yes' : 'No', onOff = v => v ? 'On' : 'Off';
const span = s => s >= 3600 ? `${Math.floor(s / 3600)} h ${Math.floor(s % 3600 / 60)} min` : s >= 60 ? `${+(s / 60).toFixed(1)} min` : `${Math.round(s)} s`;
const DAYS = ['Sun', 'Mon', 'Tue', 'Wed', 'Thu', 'Fri', 'Sat'];
const dayList = bits => (bits & 127) === 127 ? 'Every day' : DAYS.filter((_, i) => bits >> i & 1).join(', ') || 'No days';
const hours = (a, b) => a === b ? 'All day' : `${hhmm(a)} to ${hhmm(b)}`;
const shortDate = d => new Date(d).toLocaleDateString([], { month: 'short', day: 'numeric' });
const ymd = n => shortDate(new Date(Math.floor(n / 10000), Math.floor(n / 100) % 100 - 1, n % 100));
const birthday = b => { const [m, d] = b.split('-').map(Number); return shortDate(new Date(2024, m - 1, d)); };   // a leap year, for 29 February
const words = k => { const t = String(k).replace(/([a-z0-9])([A-Z])/g, '$1 $2').replace(/[_-]+/g, ' ').trim().toLowerCase(); return t.charAt(0).toUpperCase() + t.slice(1); };
const plain = v => v === null ? '--' : typeof v === 'boolean' ? yes(v) : typeof v === 'number' ? v.toLocaleString([], { maximumFractionDigits: 2 }) : String(v);
const PRIVATE = /pass|key|token|secret|cookie|pin$/i;   // never put on screen, whatever a board sends

function rest(o, known, prefix = '', depth = 0) {
  const rows = [], have = new Set(known.split(' '));
  if (!o || typeof o !== 'object') return rows;
  for (const [k, v] of Object.entries(o)) {
    if (have.has(k) || PRIVATE.test(k) || v === '') continue;
    const name = prefix ? prefix + ', ' + words(k).toLowerCase() : words(k);
    if (v === null || typeof v !== 'object') rows.push([name, plain(v)]);
    else if (Array.isArray(v) && v.every(x => x === null || typeof x !== 'object')) { if (v.length) rows.push([name, v.slice(0, 12).map(plain).join(', ') + (v.length > 12 ? ` and ${v.length - 12} more` : '')]); }
    else if (depth < 3) rows.push(...(Array.isArray(v) ? v.flatMap((x, i) => rest(x, '', `${name} ${i + 1}`, depth + 1)) : rest(v, '', name, depth + 1)));
  }
  return rows.slice(0, 60);
}

const SENSOR = ['None', 'Wired', '', '', 'Room sensor', 'Wireless 1', 'Wireless 2', 'Wireless 3', 'Wireless 4'];
function heatMore(i) {
  const z = zoneT(i);
  if (!z) return [];
  const rows = [], has = k => z[k] !== undefined;
  if (i === FAN && !z.fault && z.sensor) rows.push(['Temperature', deg(z.temp) + 'C']);
  if (i !== FAN && has('heat') && z.mode === 2) rows.push(['Heat target', deg(z.heat) + 'C']);
  if (i === PUMP && has('cool') && z.mode !== 2) rows.push(['Cool target', deg(z.cool) + 'C']);
  if (has('sensor')) rows.push(['Sensor', SENSOR[z.sensor] || 'Number ' + z.sensor]);
  if (z.offset) rows.push(['Sensor correction', (z.offset > 0 ? '+' : '') + deg(z.offset) + 'C']);
  if (has('hyst')) rows.push(['Hysteresis', deg(z.hyst) + 'C']);
  if (i !== FAN && has('fan')) rows.push(['Fan', z.fan ? 'Running' : 'Stopped']);
  if (i !== FAN && has('knob')) rows.push(['Knob', onOff(z.knob)]);
  if (i === FAN && has('run')) rows.push(['Keeps running after the stove', span(z.run)]);
  if (i === STOVE && has('eshut')) rows.push(['Emergency shutdown'], ['Protection', onOff(z.eshut)], ['Shuts down after a drop of', z.drop + '°C'], ['Once held at temperature for', z.hours + ' h']);
  return rows.concat(rest(z, 'name type enabled temp fault mode fanMode call fan emergency heat cool hyst offset run drop hours sensor knob eshut'));
}

const WATER_BY = ['Repeating cycle', 'Moisture', 'Set times'];
const BLOCK_WHY = ['', 'Not an allowed time', 'Daily allowance used', 'Waiting for the clock'];
function waterMore(i) {
  const z = W.data && W.data.zones[i];
  if (!z) return [];
  const rows = [], has = k => z[k] !== undefined;
  if (has('used')) rows.push(['Watered today', span(z.used)]);
  if (has('mode')) rows.push(['Waters by', WATER_BY[z.mode] || plain(z.mode)]);
  if (has('drip')) rows.push(['Type', z.drip ? 'Drip or soaker hose' : 'Overhead']);
  rows.push(['Automatic', onOff(z.enabled)]);
  if (z.job && z.jobLeft) rows.push(['Water time left', span(z.jobLeft)]);
  if (W.data.drought.on && z.block) rows.push(['Drought rules', BLOCK_WHY[z.block] || plain(z.block)]);
  if (z.mode) {
    rows.push(['Starts at or below', z.start + '%'], ['Stops at', z.stop + '%']);
    if (has('daily')) rows.push(['Daily limit', span(z.daily) + (z.noBudget ? ', reached' : '')]);
  }
  if (has('on')) rows.push(['Waters for', span(z.on)], ['Then waits', span(z.off)]);
  if (z.mode === 2) (z.slots || []).forEach((t, k) => { if (t.used) rows.push([`Time ${k + 1}`], ['Starts', `${hhmm(t.start)}, for ${span(t.dur)}`], ['Days', dayList(t.days)], ['Skips unless dry', yes(t.skip)], ['Extra when dry', yes(t.extra)]); });
  else {
    const win = (z.win || []).filter(w => w.used);
    if (win.length) rows.push(['Windows', win.map(w => hours(w.start, w.end)).join(', ')]);
    if (has('days')) rows.push(['Days', dayList(z.days)]);
  }
  if (has('mv')) rows.push(['Probe'], ['Reading', z.mv + ' mV'], ['Dry point', z.dry ? z.dry + ' mV' : 'Not set'], ['Wet point', z.wet ? z.wet + ' mV' : 'Not set']);
  return rows.concat(rest(z, 'name enabled days on off open tripped manual left mode drip start stop daily dry wet pct mv thirsty soaking noBudget used block job wait jobLeft win slots'));
}

function wateringMore() {
  const d = W.data, q = d.drought, rows = [], has = k => d[k] !== undefined;
  if (d.zones.every(z => z.used !== undefined)) rows.push(['Watered today, all zones', span(d.zones.reduce((a, z) => a + z.used, 0))]);
  if (has('clock')) rows.push(['Its clock', d.clock || 'Not set yet']);
  if (has('eveStart')) rows.push(['Overhead watering'], ['Evening hours', hours(d.eveStart, d.eveEnd) + (d.evening ? ', now' : '')], ['Waits above', d.maxLux.toLocaleString() + ' lux' + (d.useUv ? ` or UV ${d.maxUv10 / 10}` : '')], ['Sun too strong now', yes(d.harsh)]);
  if (has('lightHold')) rows.push(['Light hold', onOff(d.lightHold)]);
  rows.push(['Drought rules'], ['Rules', onOff(q.on)]);
  if (q.on && q.days !== undefined) rows.push(['Days', dayList(q.days) + ['', ', odd dates', ', even dates'][q.parity]], ['Hours', hours(q.start, q.end)], ['Allowance per zone', span(q.cap) + ' a day'], ['Also limits manual watering', yes(q.manual)]);
  return rows.concat(rest(q, 'on manual days parity start end cap'));
}

const RATES = [['Electricity price', v => `$${v} per kWh`], ['Stove blower', v => v + ' kW'], ['Heat pump heating', v => v + ' kW'], ['Heat pump cooling', v => v + ' kW'], ['Fan', v => v + ' kW'],
  ['A load lasts, air open', v => v + ' h'], ['A load lasts, air closed', v => v + ' h'], ['Loads in a cord', v => plain(v)], ['Price of a cord', v => '$' + v]];
function runsMore() {
  if (!runs) return [];
  const rows = [], ch = runs.ch.map((c, i) => [c, i]).filter(([c]) => c.show);
  const clock = s => new Date(s * 1000).toLocaleString([], { month: 'short', day: 'numeric', hour: '2-digit', minute: '2-digit' });
  const now = ch.filter(([c]) => c.on);
  if (now.length) rows.push(['Running now'], ...now.map(([c]) => [c.name, span(c.runSec) + (c.since ? `, since ${clock(c.since)}` : '')]));
  for (const [c] of ch) {   // hours of today it ran in, joined into stretches
    const list = [];
    (c.hours || []).forEach((v, h) => { if (v > 0) { const l = list[list.length - 1]; if (l && l[1] === h) l[1] = h + 1; else list.push([h, h + 1]); } });
    if (list.length) { if (!rows.some(r => r[0] === 'Hours it ran today')) rows.push(['Hours it ran today']); rows.push([c.name, list.map(([a, b]) => `${hhmm(a * 60)} to ${hhmm(b * 60)}`).join(', ')]); }
  }
  const before = runs.days.filter(d => d[0] !== runs.today);
  for (const [c, i] of ch) {
    const past = before.filter(d => d[i + 1] > 0);
    if (past.length) rows.push([c.name + ', earlier days'], ...past.map(d => [ymd(d[0]), span(d[i + 1])]));
  }
  if (runs.runs && runs.runs.length) rows.push(['Latest runs'], ...runs.runs.slice(0, 10).map(([c, at, secs]) => [`${runs.ch[c] ? runs.ch[c].name : 'Counter ' + c}${at ? ', ' + clock(at) : ''}`, span(secs)]));
  if (ch.some(([c]) => c.total)) rows.push(['Since counting began'], ...ch.map(([c]) => [c.name, span(c.total || 0)]));
  const rates = (runs.rates || []).map((v, i) => [v, i]).filter(([v, i]) => v > 0 && RATES[i]);
  if (rates.length) rows.push(['Rates'], ...rates.map(([v, i]) => [RATES[i][0], RATES[i][1](v)]));
  return rows.concat(rest(runs, 'synced now today tz tzChosen ch days runs rates'));
}

const ago = s => s < 120 ? 'just now' : s < 7200 ? Math.round(s / 60) + ' min ago' : Math.round(s / 3600) + ' h ago';
function wirelessRows(h) {
  const rows = [], num = v => typeof v === 'number';
  if (num(h.rh)) rows.push(['Humidity', h.rh.toFixed(0) + '%']);
  if (num(h.hpa)) rows.push(['Pressure', h.hpa.toFixed(0) + ' hPa']);
  if (h.batt >= 0 || h.mv > 0) rows.push(['Battery', [h.batt >= 0 && h.batt + '%', h.mv > 0 && (h.mv / 1000).toFixed(2) + ' V'].filter(Boolean).join(', ')]);
  rows.push(['Signal', h.rssi + ' dBm'], ['Heard', ago(h.age)], ['Kind', h.kind === 2 ? 'Bluetooth' : 'Sensor node'], ['Address', h.mac]);
  return rows.concat(rest(h, 'mac kind c rh hpa batt mv rssi age'));
}
// A sensor goes by the zone that uses it, or by its slot.
function wirelessName(k) {
  const user = T.data.zones.find(z => z.enabled && z.sensor === 5 + k);
  return user ? `${user.name} sensor` : `Wireless ${k + 1}`;
}
const wirelessNow = h => typeof h.c === 'number' ? h.c.toFixed(1) + '°C' : typeof h.rh === 'number' ? h.rh.toFixed(0) + '%' : 'No reading';
function wirelessWidget() {
  const w = T.data && T.data.wireless;
  if (!w) return null;
  const set = w.slots.map((s, k) => [s, k]).filter(([s]) => s.mac), near = w.heard.filter(h => !set.some(([s]) => s.mac === h.mac));
  if (!set.length && !near.length) return null;
  const lost = set.filter(([s]) => !s.ok).length;
  return { cls: 'wide', html: top2('Wireless sensors', lost ? `${lost} not answering` : '', 'bad') + '<ul class="list">' +
    set.map(([s, k]) => `<li><span>${esc(wirelessName(k))}</span><b class="${s.ok ? '' : 'bad'}">${!s.last ? 'Nothing yet' : s.ok ? wirelessNow(s.last) : `Last heard ${ago(s.last.age)}`}</b></li>`).join('') +
    near.map(h => `<li><span>Not set up yet, ${esc(h.mac.slice(-5))}</span><b>${wirelessNow(h)}</b></li>`).join('') + '</ul>' };
}
function wirelessMore() {
  const w = T.data.wireless, set = w.slots.map((s, k) => [s, k]).filter(([s]) => s.mac);
  return [...set.flatMap(([s, k]) => [[wirelessName(k)], ...(s.last ? wirelessRows(s.last) : [['Address', s.mac]])]),
    ...w.heard.filter(h => !set.some(([s]) => s.mac === h.mac)).flatMap(h => [['Not set up yet, ' + h.mac.slice(-5)], ...wirelessRows(h)]),
    ...(w.me ? [['Thermostat'], ['Address', w.me]] : []), ...rest(w, 'heard slots me')];
}

const climateMore = keys => W.data && W.data.climate ? keys(W.data.climate).filter(Boolean) : [];
const MORE = {
  stove: () => heatMore(STOVE), pump: () => heatMore(PUMP), fan: () => heatMore(FAN),
  air: () => T.data && T.data.bme ? [T.data.bme.ok && T.data.bme.kohm > 0 && ['Gas sensor', T.data.bme.kohm.toFixed(0) + ' kΩ']].filter(Boolean).concat(rest(T.data.bme, 'ok c rh hpa kohm iaq iaqText iaqWait')) : [],
  temps: tempsMore, today: runsMore, wsens: wirelessMore,
  people: () => (people || []).filter(p => p.birthday).map(p => [p.name + "'s birthday", birthday(p.birthday)]),
  water: () => W.data ? wateringMore() : [],
  zone0: () => waterMore(0), zone1: () => waterMore(1), zone2: () => waterMore(2), zone3: () => waterMore(3),
  light: () => climateMore(c => [c.lightOff >= 0 && ['Goes off above', c.lightOff.toLocaleString() + ' lux'], c.lightBack >= 0 && ['Comes back below', c.lightBack.toLocaleString() + ' lux'], ['In its hours now', yes(c.inHours)], ['Bright enough now', yes(c.bright)]]),
  // Anything else in the grow space readings.
  gair: () => climateMore(c => rest(c, 'ok temp hum press gas fanMode fanTemp10 fanHum fanOn heatMode heatTemp10 heatOn lightMode lightStart lightEnd lightOff lightBack lightOn inHours bright')),
};
const listHtml = rows => rows.map(([a, b]) => b === undefined ? `<li class="hd">${esc(a)}</li>` : `<li><span>${esc(a)}</span><b>${esc(b)}</b></li>`).join('');
function moreHtml(id, name) {
  const rows = MORE[id] ? MORE[id]() : [];
  if (!rows.length) return '';
  const open = opened.has(id);
  return (open ? `<ul class="list details">${listHtml(rows)}</ul>` : '') + button('more:' + id, open ? 'Less' : 'More', { cls: 'more', open, name: `${open ? 'Less' : 'More'} about ${name}` });
}
// Whole new parts of a board's answer get a widget of their own, until the page learns them.
function newWidget() {
  const t = T.data ? rest(T.data, 'zones bme wireless me') : [], w = W.data ? rest(W.data, 'clock paused lux maxLux uv useUv maxUv10 eveStart eveEnd evening pipLink lightHold harsh drought climate zones') : [];
  if (!t.length && !w.length) return null;
  return { cls: 'wide', html: top2('New readings', '') + '<ul class="list">' + listHtml([...(t.length ? [['Thermostat'], ...t] : []), ...(w.length ? [['Watering'], ...w] : [])]) + '</ul>' };
}

// ---------- the last 24 hours ----------
// The thermostat keeps one point every 2 minutes, in memory only, so the graph starts again when it
// restarts. t and set are tenths of a degree (null = none), on = seconds running in that step.
let temps = null, tempsAt = 0;
async function loadTemps() {
  if (T.link !== 'ok' || !person || document.hidden || layout.hidden.includes('temps') || (temps && temps.who === person && Date.now() - tempsAt < 120000)) return;
  tempsAt = Date.now();
  const who = person;
  try {
    const r = await fetch('/thermostat/temps', { signal: AbortSignal.timeout(25000) });
    if (!r.ok || who !== person) return;
    const d = await r.json();
    temps = { step: d.step, end: Date.now() - d.age * 1000, who, z: d.z.filter(z => z.enabled && z.t.some(v => v !== null)) };
    render();
  } catch { }
}
const clockAt = ms => new Date(ms).toLocaleTimeString([], { hour: 'numeric', minute: '2-digit' });
const pointAt = (z, i) => temps.end - (z.t.length - 1 - i) * temps.step * 1000;
const CH = { w: 340, l: 30, r: 36, top: 8, h: 84, strip: 9 };   // plot sizes; the strip under the plot shows running
const chartX = (z, i) => CH.l + i * (CH.w - CH.l - CH.r) / (z.t.length - 1);

function tempChart(z, n) {
  const last = z.t.length - 1, all = [...z.t, ...z.set].filter(v => v !== null).map(v => v / 10);
  let lo = Math.floor(Math.min(...all) - .3), hi = Math.ceil(Math.max(...all) + .3);
  const step = [1, 2, 5, 10, 20].find(s => (hi - lo) / s <= 4) || 50;
  lo = Math.floor(lo / step) * step; hi = Math.ceil(hi / step) * step;
  const X = i => chartX(z, i).toFixed(1), Y = v => (CH.top + CH.h * (1 - (v - lo) / (hi - lo))).toFixed(1), right = CH.w - CH.r, base = CH.top + CH.h;
  const path = (a, square) => { let d = '', on = false, was = null; a.forEach((v, i) => { if (v === null) { on = false; return; } d += !on ? `M${X(i)} ${Y(v / 10)}` : square ? (v !== was || i === last || a[i + 1] === null ? `H${X(i)}V${Y(v / 10)}` : '') : `L${X(i)} ${Y(v / 10)}`; on = true; was = v; }); return d; };
  let grid = '', bars = '';
  for (let v = lo; v <= hi; v += step) grid += `<line class="grid" x1="${CH.l}" x2="${right}" y1="${Y(v)}" y2="${Y(v)}"/><text x="${CH.l - 5}" y="${+Y(v) + 4}" text-anchor="end">${v}°</text>`;
  for (let i = 0; i <= last; i++) if (z.on[i] > 0) { let j = i; while (j < last && z.on[j + 1] > 0) j++; bars += `<rect class="run" x="${X(i)}" y="${base + 6}" width="${Math.max(1.5, X(j) - X(i)).toFixed(1)}" height="${CH.strip}" rx="1.5"/>`; i = j; }
  let end = last; while (z.t[end] === null) end--;
  const times = [0, Math.round(last / 2), last].map((i, k) => `<text x="${X(i)}" y="${base + CH.strip + 21}" text-anchor="${['start', 'middle', 'end'][k]}">${clockAt(pointAt(z, i))}</text>`).join('');
  const kind = z.type === 2 ? 'fan' : z.mode === 2 ? 'cool' : 'heat', real = z.t.filter(v => v !== null);
  return `<div class="chart ${kind}"><div class="top"><h3>${esc(z.name)}</h3><span class="note" data-read="${n}"></span></div>` +
    `<svg data-chart="${n}" tabindex="0" viewBox="0 0 ${CH.w} ${base + CH.strip + 25}" role="img" aria-label="${esc(z.name)} temperature, ${clockAt(pointAt(z, 0))} to ${clockAt(pointAt(z, last))}: from ${(Math.min(...real) / 10).toFixed(1)} to ${(Math.max(...real) / 10).toFixed(1)} degrees. Use the arrow keys to read it, or open More for a table.">` +
    grid + `<path class="set" d="${path(z.set, true)}"/><path class="line" d="${path(z.t)}"/><circle class="dot" cx="${X(end)}" cy="${Y(z.t[end] / 10)}" r="4"/><text class="now" x="${+X(end) + 7}" y="${+Y(z.t[end] / 10) + 4}">${(z.t[end] / 10).toFixed(1)}°</text>` +
    `<rect class="track" x="${CH.l}" y="${base + 6}" width="${right - CH.l}" height="${CH.strip}" rx="1.5"/>${bars}${times}<line class="cross" y1="${CH.top}" y2="${base + 6 + CH.strip}" visibility="hidden"/></svg></div>`;
}
function tempsWidget() {
  if (!T.data || !temps || temps.who !== person) return null;
  const z = temps.z.filter(x => x.t.length > 1);
  if (!z.length) return null;
  const span24 = z[0].t.length * temps.step, colour = z.some(x => x.type !== 2 && x.mode !== 2) ? 'heat' : 'fan';
  return { cls: 'wide', html: top2(span24 >= 82800 ? 'Last 24 hours' : `Last ${span(span24)}`, '') +
    `<div class="legend"><span><i class="line"></i>Temperature</span><span><i class="set"></i>Target</span><span><i class="run ${colour}"></i>Running</span></div>` + z.map(tempChart).join('') };
}
// The table behind each graph: its range, how long it ran, and the average of every 2 hours.
function tempsMore() {
  if (!temps || temps.who !== person) return [];
  return temps.z.filter(z => z.t.length > 1).flatMap(z => {
    const real = z.t.filter(v => v !== null), mean = a => a.reduce((x, v) => x + v, 0) / a.length / 10, rows = [], per = Math.round(7200 / temps.step);
    rows.push([z.name], ['Lowest', (Math.min(...real) / 10).toFixed(1) + '°C'], ['Highest', (Math.max(...real) / 10).toFixed(1) + '°C'], ['Average', mean(real).toFixed(1) + '°C'], ['Running', span(z.on.reduce((a, v) => a + v, 0))]);
    for (let b = z.t.length; b > 0; b -= per) {
      const a = Math.max(0, b - per), part = z.t.slice(a, b).filter(v => v !== null), set = z.set.slice(a, b).filter(v => v !== null);
      rows.push([`${clockAt(pointAt(z, a))} to ${clockAt(pointAt(z, b - 1))}`, (part.length ? mean(part).toFixed(1) + '°C' : 'No reading') + (set.length ? `, target ${mean(set).toFixed(1)}°` : '')]);
    }
    return rows;
  });
}
// Point at a graph, touch it or use the arrow keys to read one moment.
function readChart(svg, i) {
  const n = +svg.dataset.chart, z = temps && temps.z.filter(x => x.t.length > 1)[n], cross = svg.querySelector('.cross'), out = svg.parentNode.querySelector('[data-read]');
  if (!z) return;
  if (i === null) { cross.setAttribute('visibility', 'hidden'); out.textContent = ''; delete svg.dataset.i; return; }
  i = Math.min(z.t.length - 1, Math.max(0, i)); svg.dataset.i = i;
  for (const k of ['x1', 'x2']) cross.setAttribute(k, chartX(z, i));
  cross.setAttribute('visibility', 'visible');
  out.textContent = `${clockAt(pointAt(z, i))}: ${z.t[i] === null ? 'no reading' : (z.t[i] / 10).toFixed(1) + '°'}${z.set[i] === null ? '' : `, target ${(z.set[i] / 10).toFixed(1)}°`}${z.on[i] > 0 ? ', running' : ''}`;
}
function chartMove(e) {
  const svg = e.target.closest && e.target.closest('[data-chart]');
  document.querySelectorAll('[data-chart][data-i]').forEach(s => { if (s !== svg && s !== document.activeElement) readChart(s, null); });
  if (!svg || !temps) return;
  const z = temps.z.filter(x => x.t.length > 1)[+svg.dataset.chart], r = svg.getBoundingClientRect();
  if (z) readChart(svg, Math.round(((e.clientX - r.left) * CH.w / r.width - CH.l) / (CH.w - CH.l - CH.r) * (z.t.length - 1)));
}
for (const e of ['pointermove', 'pointerdown']) document.addEventListener(e, chartMove, { passive: true });
document.addEventListener('focusout', e => { if (e.target.dataset && e.target.dataset.chart) readChart(e.target, null); });
document.addEventListener('keydown', e => {
  const svg = e.target.closest && e.target.closest('[data-chart]'), by = { ArrowLeft: -5, ArrowRight: 5 }[e.key];
  if (!svg || !by) return;
  e.preventDefault(); readChart(svg, (svg.dataset.i === undefined ? 1e6 : +svg.dataset.i) + by);
});

// ---------- widgets ----------
const zoneT = i => T.data && T.data.zones[i] && T.data.zones[i].enabled ? T.data.zones[i] : null;
const reading = z => z.fault ? '<div class="big">--</div>' : `<div class="big">${z.temp.toFixed(1)}<small>°C</small></div>`;

function heatWidget(i, off) {
  const z = zoneT(i);
  if (!z) return null;
  const cool = z.mode === 2, k = cool ? 'cool' : 'heat';
  const [tag, cls] = z.emergency ? ['Emergency shutdown', 'bad'] : z.mode === 0 ? ['Off'] : z.fault ? ['Sensor problem', 'bad']
    : z.call ? (cool ? ['Cooling', 'cool'] : ['Heating', 'heat']) : ['At temperature', 'good'];
  const modes = [[0, 'Off'], [1, 'Heat', true]];
  if (i === PUMP) modes.push([2, 'Cool', true]);
  return { cls: 'wide' + (z.emergency ? ' bad' : ''), html: top2(z.name, tag, cls) +
    `<div class="split">${reading(z)}${stepper(z.name + ' target', i, k, off)}</div>` +
    (z.emergency ? '<p class="note">The fire may be out. Check the stove, then reset it on the thermostat page.</p>' : '') +
    choices(z.name + ' mode', `mode:${i}`, z.mode, modes, off) };
}
const WATER_WHY = { 1: 'Waiting for sun to ease', 2: 'Waiting: drought rules', 3: 'Waiting: check probe' };
function waterZone(i, off) {
  const z = W.data && W.data.zones[i];
  if (!z) return null;
  const left = z.manual ? z.left : 0;
  const [tag, cls] = z.tripped ? ['Safety stop', 'bad'] : z.open ? [left ? `Watering, ${minutes(left)}` : 'Watering', 'water'] : W.data.paused ? ['Paused']
    : !z.enabled ? ['Automatic off'] : z.job && WATER_WHY[z.wait] ? [WATER_WHY[z.wait]] : z.soaking ? ['Soaking in', 'water'] : z.pct < 0 && z.mode === 1 ? ['Check the probe', 'bad'] : z.thirsty ? ['Thirsty', 'heat'] : ['Ready', 'good'];
  return { cls: z.tripped ? 'bad' : '', html: top2(z.name, '') + (z.pct < 0 ? '<div class="big">--</div><p class="note">No probe reading</p>'
      : `<div class="big">${z.pct}<small>%</small></div><div class="bar" role="img" aria-label="Moisture ${z.pct}%, starts at ${z.start}%, stops at ${z.stop}%"><i style="width:${Math.min(100, z.pct)}%"></i><b style="left:${z.start}%"></b><b style="left:${z.stop}%"></b></div>`) +
    `<span class="tag ${cls || ''}" style="text-align:left">${esc(tag)}</span>` +
    `<div class="row">${z.open || z.manual ? button(`run:${i}:0`, 'Stop', { cls: 'go', name: 'Stop ' + z.name, off }) : button(`run:${i}:5`, '5 min', { name: `Water ${z.name} for 5 minutes`, off }) + button(`run:${i}:10`, '10 min', { name: `Water ${z.name} for 10 minutes`, off })}</div>` };
}
const climate = key => W.data && W.data.climate && W.data.climate[key] !== undefined ? W.data.climate : null;

// id, name, board, build(off) -> null (not fitted) or { cls, html }
const WIDGETS = [
  ['pip', 'Pip', null, () => ({ cls: 'pip', html: '<canvas id="pip" role="img" aria-label="Pip, your desktop buddy"></canvas><p class="say" id="say"></p>' })],
  ['stove', 'Wood stove', 't', off => heatWidget(STOVE, off)],
  ['pump', 'Heat pump', 't', off => heatWidget(PUMP, off)],
  ['fan', 'House fan', 't', off => {
    const z = zoneT(FAN);
    if (!z) return null;
    return { cls: 'wide', html: top2(z.name, z.call ? 'Running' : 'Stopped', z.call ? 'good' : '') +
      (z.mode === 1 ? `<div class="split"><span>Run above</span>${stepper('Fan temperature', FAN, 'heat', off)}</div>${z.fault ? '<p class="note">Sensor problem, so automatic is stopped</p>' : ''}` : '') +
      choices('House fan mode', `mode:${FAN}`, z.mode, [[0, 'Off'], [1, 'Auto'], [2, 'On'], [3, 'With stove']], off) };
  }],
  ['air', 'Room air', 't', () => {
    const b = T.data && T.data.bme;
    if (!b) return null;
    return { html: top2('Room air', '') + (b.ok ? `<div class="big">${b.c.toFixed(1)}<small>°C</small></div><p class="note">${b.rh.toFixed(0)}% humidity, ${b.hpa.toFixed(0)} hPa<br>Air quality: ${b.iaq > 0 ? `${b.iaq}, ${esc(b.iaqText)}` : `ready in ${b.iaqWait} min`}</p>` : '<div class="big">--</div><p class="note">The room sensor is not answering</p>') };
  }],
  ['temps', 'Last 24 hours', 't', tempsWidget],
  ['today', 'Run times today', 't', () => {
    if (!T.data || !runs) return null;
    const day = runs.days.find(d => d[0] === runs.today), time = s => s >= 3600 ? `${Math.floor(s / 3600)} h ${Math.floor(s % 3600 / 60)} min` : `${Math.floor(s / 60)} min`;
    return { cls: 'wide', html: top2('Run times today', '') + (!runs.synced ? '<p class="note">The thermostat is still waiting for the time</p>' : '') +
      '<ul class="list">' + runs.ch.map((c, i) => c.show ? `<li><span>${esc(c.name)}</span><b>${day ? time(day[i + 1]) : '--'}</b></li>` : '').join('') + '</ul>' };
  }],
  ['wsens', 'Wireless sensors', 't', wirelessWidget],
  ['people', 'People', 't', () => T.data && people && { cls: 'wide', html: top2('People', `${people.length} on the thermostat`) + '<ul class="list">' +
    people.map(p => `<li><span>${esc(p.name)}${p.me ? ' (you)' : ''}</span><b class="${p.hasPassword ? '' : 'bad'}">${p.hasPassword ? (p.admin ? 'Admin' : 'Normal') : 'No password yet'}</b></li>`).join('') + '</ul>' +
    (people.some(p => !p.hasPassword) ? '<p class="note">Anyone on your Wi-Fi can sign in under a name with no password. Each person should choose theirs on the thermostat page.</p>' : '') }],
  ['water', 'All watering', 'w', off => W.data && { html: top2('All watering', W.data.paused ? 'Paused' : 'On', W.data.paused ? '' : 'good') +
    `<p class="note">${W.data.drought.on ? 'Drought rules are on.' : W.data.harsh ? 'Harsh sun: overhead zones are waiting.' : W.data.paused ? 'Nothing waters by itself.' : 'Zones follow their own settings.'}</p><div class="row">` +
    (W.data.paused ? button('pause:0', 'Resume', { cls: 'go', off }) : button('pause:1', 'Stop all', { off })) + '</div>' }],
  ...[0, 1, 2, 3].map(i => ['zone' + i, 'Watering zone ' + (i + 1), 'w', off => waterZone(i, off)]),
  ['light', 'Grow light', 'w', off => {
    const c = climate('lightMode');
    return c && { html: top2('Grow light', c.lightOn ? 'On' : 'Off', c.lightOn ? 'good' : '') +
      `<p class="note">${c.lightMode === 1 ? `Auto: ${hhmm(c.lightStart)} to ${hhmm(c.lightEnd)}` + (c.bright ? '. Bright enough now' : '') : 'Auto uses its hours and the sunlight'}${W.data.lux >= 0 ? `<br>${W.data.lux.toLocaleString()} lux now` : ''}</p>` +
      choices('Grow light mode', 'clim:lightMode', c.lightMode, [[0, 'Off'], [1, 'Auto'], [2, 'On']], off) };
  }],
  ['gfan', 'Grow fan', 'w', off => {
    const c = climate('fanMode');
    return c && { html: top2('Grow fan', c.fanOn ? 'Running' : 'Stopped', c.fanOn ? 'good' : '') + `<p class="note">Auto runs at ${deg(c.fanTemp10 / 10)} or ${c.fanHum}% humidity</p>` +
      choices('Grow fan mode', 'clim:fanMode', c.fanMode, [[0, 'Off'], [1, 'Auto'], [2, 'On']], off) };
  }],
  ['gheat', 'Grow heater', 'w', off => {
    const c = climate('heatMode');
    return c && { html: top2('Grow heater', c.heatOn ? 'Heating' : 'Off', c.heatOn ? 'heat' : '') + `<p class="note">Auto heats at ${deg(c.heatTemp10 / 10)} or colder</p>` +
      choices('Grow heater mode', 'clim:heatMode', c.heatMode, [[0, 'Off'], [1, 'Auto', true]], off) };
  }],
  ['gair', 'Grow space weather', 'w', () => {
    const c = climate('ok');
    if (!c) return null;
    const rows = [], t = c.temp, sat = 17.27 * t / (t + 237.3);
    if (c.ok) {
      const g = Math.log(Math.max(c.hum, 1) / 100) + sat;
      rows.push(['Humidity', c.hum.toFixed(0) + '%'], ['Dew point', (237.3 * g / (17.27 - g)).toFixed(1) + '°C'],
        ['Dryness (VPD)', (0.6108 * Math.exp(sat) * (1 - c.hum / 100)).toFixed(2) + ' kPa']);
      if (c.press > 0) rows.push(['Pressure here', c.press.toFixed(0) + ' hPa']);
      if (c.gas >= 0) rows.push(['Gas sensor', c.gas.toFixed(0) + ' kΩ']);   // higher = cleaner. Not an air quality score
    }
    if (W.data.lux >= 0) rows.push(['Light', W.data.lux.toLocaleString() + ' lux']);
    if (W.data.uv >= 0) rows.push(['UV index', W.data.uv.toFixed(1)]);
    return { cls: 'wide', html: top2('Grow space weather', '') + (c.ok ? `<div class="big">${t.toFixed(1)}<small>°C</small></div>` : '<div class="big">--</div><p class="note">The air sensor is not answering</p>') +
      '<ul class="list">' + rows.map(([a, b]) => `<li><span>${a}</span><b>${b}</b></li>`).join('') + '</ul>' };
  }],
  ['gadgets', 'Gadgets nearby', null, gadgetsWidget],
  ['other', 'New readings', null, newWidget],
];
const BY_ID = Object.fromEntries(WIDGETS.map(w => [w[0], w]));

// Shown in place of a board's widgets while it needs a sign-in or has not answered yet.
function boardCard(k) {
  const b = boards[k];
  if (b.link === 'login' && b.err === 'first') return { cls: 'wide', html: top2(b.title, 'Password needed') + `<p class="note">This name has no password yet. Choose one on the thermostat page, then come back and sign in.</p><p><a href="${b.page}" target="_blank" rel="noopener">Open the thermostat page</a></p><div class="row">${button('again:' + k, 'Back to sign in', { cls: 'go' })}</div>` };
  if (b.link === 'login') return { cls: 'wide', html: top2(b.title, 'Signed out') + `<form data-login="${k}">` + (k === 't' ? '<label>Name<input name="name" autocomplete="username" required maxlength="16"></label>' : '') +
    `<label>Password<input name="pass" type="password" autocomplete="current-password" maxlength="64"></label>${b.err ? `<p class="err">${esc(b.err)}</p>` : ''}<button class="go">Sign in</button></form>` };
  if (!b.data) return { cls: 'wide', html: top2(b.title, b.link === 'wait' ? 'Connecting' : 'Offline', b.link === 'wait' ? '' : 'bad') + `<p class="note">${b.link === 'wait' ? 'Looking for it on your Wi-Fi' : 'It is not answering on your Wi-Fi. Check that it has power. This page keeps trying.'}</p>` };
  return null;
}

// ---------- layout, kept on each device ----------
let layout, layoutVersion = 0, editing = false;
function readLocal(k) { try { return localStorage.getItem(k); } catch { return null; } }
function writeLocal(k, v) { try { localStorage.setItem(k, v); } catch { } }
function setLayout(l) {   // widgets it does not know yet go at the end
  const ids = a => [...new Set(Array.isArray(a) ? a.filter(id => BY_ID[id]) : [])];
  layout = { order: [...new Set([...ids(l.order), ...WIDGETS.map(w => w[0])])], hidden: ids(l.hidden) };
}
try { setLayout(JSON.parse(readLocal('homeLayout')) || {}); } catch { setLayout({}); }
function keepLayout() {
  layoutVersion++;
  writeLocal('homeLayout', JSON.stringify(layout));
  if (person) { clearTimeout(layoutTimer); layoutTimer = setTimeout(sendLayout, 1000); }
}

const els = {};
function place(id, w) {
  let el = els[id];
  if (!el) { el = els[id] = document.createElement('section'); el.dataset.id = id; }
  el.className = 'w ' + (w.cls || '');
  if (el.made !== w.html) {
    const act = el.contains(document.activeElement) && document.activeElement.dataset.act;
    el.innerHTML = el.made = w.html;
    if (act) el.querySelector(`[data-act="${CSS.escape(act)}"]`)?.focus();
  }
  return el;
}
function render() {
  setPerson();
  const board = $('board'), want = [], shown = [];
  for (const k of ['t', 'w']) { const c = boardCard(k); if (c) want.push(place('board-' + k, c)); }
  for (const id of layout.order) {
    const [, name, k, build] = BY_ID[id], b = boards[k], stale = b && b.link !== 'ok';
    if (layout.hidden.includes(id)) continue;
    const w = build(stale);
    if (!w) continue;
    let html = w.html + moreHtml(id, name);
    if (stale && b.at) html += `<p class="note">Offline. Last seen ${new Date(b.at).toLocaleTimeString([], { hour: '2-digit', minute: '2-digit' })}</p>`;
    if (editing) html += `<div class="arrange">${button('move:' + id + ':-1', '◀', { name: `Move ${name} earlier` })}${button('hide:' + id, 'Hide', { name: 'Hide ' + name })}${button('move:' + id + ':1', '▶', { name: `Move ${name} later` })}</div>`;
    want.push(place(id, { cls: (w.cls || '') + (stale ? ' off-line' : '') + (html.includes('list details') ? ' open' : ''), html }));
    shown.push(id);
  }
  const pip = want.findIndex(e => e.dataset.id === 'pip');   // Pip stays first unless moved
  if (pip > 0 && layout.order[0] === 'pip') want.unshift(...want.splice(pip, 1));
  for (const el of [...board.children]) if (!want.includes(el)) el.remove();
  want.forEach((el, i) => { if (board.children[i] !== el) board.insertBefore(el, board.children[i] || null); });
  render.shown = shown;

  $('tray').hidden = !editing;
  if (editing) $('tray').innerHTML = `<h2>Hidden widgets</h2><div class="row">${layout.hidden.map(id => button('show:' + id, 'Show ' + BY_ID[id][1].toLowerCase())).join('') || '<p class="note">None</p>'}</div>`;
  $('links').innerHTML = (person ? `<span>Signed in as ${esc(person)}. Your layout syncs to your other devices.</span>` : '') + `<a href="${T.page}" target="_blank" rel="noopener">All thermostat settings</a><a href="${W.page}" target="_blank" rel="noopener">All watering settings</a>` +
    (person && T.data ? button('share:1', sharing ? 'Show Pip key' : 'Share with Pip', { cls: 'quiet' }) : '') +
    (shareKey ? `<div class="w share"><h2>Share with desktop Pip</h2><p class="note">In desktop Pip, choose Friends, then Add a friend, and enter these. The key only reads one line of house news. Pip hears news while someone has this page open.</p>
      <ul class="list"><li><span>Address</span><b>${esc(location.host === 'localhost' ? 'hub.local' : location.host)}</b></li><li><span>Key</span><b>${esc(shareKey)}</b></li></ul>
      <div class="row">${button('share:hide', 'Done', { cls: 'go' })}${button('share:0', 'Stop sharing')}</div></div>` : '') +
    ['t', 'w'].filter(k => boards[k].link === 'ok').map(k => button('out:' + k, `Sign out of ${boards[k].title.toLowerCase()}`, { cls: 'quiet' })).join('');
  drawPip();
}

// ---------- Pip ----------
// Every line is [scene, look, text]. Trouble comes first and stays up.
let frame = 0, cheer = null;
function news(forDesktop) {   // desktop Pip gets house news only
  const hour = new Date().getHours(), calm = hour >= 21 || hour < 6 ? 'night' : 'day', bad = [], out = [];
  if (T.link === 'ok' && T.data) {
    let resting = true;
    for (let i = 0; i < 3; i++) {
      const z = zoneT(i);
      if (!z) continue;
      if (z.mode) resting = false;
      if (z.emergency) bad.push(['storm', 'alarm', `${z.name} is in emergency shutdown!`]);
      else if (i === STOVE && !z.fault && z.temp >= 45) bad.push(['storm', 'alarm', `The ${z.name.toLowerCase()} sensor is very hot!`]);
      else if (z.fault && (i === FAN ? z.mode === 1 : z.mode)) out.push([calm, 'puzzled', `${z.name} sensor needs a look`]);
      else if (i === FAN) { if (z.call) out.push([calm, 'calm', `${z.name} is running`]); }
      else if (z.call) out.push(z.mode === 2 ? ['snow', 'happy', `${z.name} is cooling to ${deg(z.cool)}`] : ['sunny', 'warm', `${z.name} is heating to ${deg(z.heat)}`]);
      else if (z.mode) out.push([calm, 'calm', `${z.name} is comfy at ${deg(z.temp)}`]);
    }
    if (resting) out.push(['night', 'sleepy', 'All the heating is off']);
  }
  if (W.link === 'ok' && W.data) {
    const n = out.length;
    for (const z of W.data.zones) {
      if (z.tripped) bad.push(['storm', 'alarm', `${z.name} was shut by the safety limit!`]);
      else if (z.open) out.push(['rain', 'happy', `${z.name} is getting a drink`]);
      else if (z.thirsty && z.pct >= 0) out.push(['sunny', 'puzzled', `${z.name} is thirsty (${z.pct}%)`]);
    }
    const c = W.data.climate;
    if (c && c.heatOn) out.push(['sunny', 'warm', 'The grow heater is on']);
    if (c && c.lightOn) out.push(['sunny', 'calm', 'The grow light is shining']);
    if (W.data.paused) out.push([calm, 'sleepy', 'Watering is paused']);
    else if (out.length === n) out.push([calm, 'calm', 'All the plants are happy']);
  }
  if (bad.length) return bad;
  for (const b of [T, W]) {
    if (b.link === 'offline') out.push([calm, 'puzzled', `I can't find the ${b.title.toLowerCase()} board`]);
    if (b.link === 'login' && !forDesktop) out.push([calm, 'calm', `Sign in so I can see the ${b.title.toLowerCase()}`]);
  }
  const ev = Pip.festive();
  if (ev && ev.say && !forDesktop) out.push([ev.sky === 'night' ? 'night' : ev.sky === 'sunny' ? 'sunny' : 'day', 'happy', ev.say]);
  return out.length ? out : [[calm, 'calm', 'Looking around the house']];
}
function drawPip() {
  const canvas = $('pip');
  if (!canvas) return;
  const list = news(), trouble = list[0][1] === 'alarm';
  // Desktop Pip's own words join the turns, unless they are house news it heard from here.
  if (desk.say && !trouble && !list.some(l => l[2].startsWith(desk.say))) list.unshift(['day', 'calm', desk.say]);
  let [scene, look, text] = list[Math.floor(Date.now() / 6000) % list.length];
  if (desk.jam && !trouble) { look = 'jam'; if (desk.song) text = '♪ ' + desk.song; }
  if (cheer && Date.now() < cheer.until && !trouble) { look = desk.jam ? 'jam' : 'happy'; text = cheer.text; }
  Pip.draw(canvas, scene, look, frame);
  if ($('say').textContent !== text) $('say').textContent = text;
}
const HELLO = ['Hi! I like it here', 'That tickles!', 'Everything in one place!', 'Boop!', 'I am guarding the thermostat'];

// ---------- taps ----------
const ACT = {
  more: id => { opened.has(id) ? opened.delete(id) : opened.add(id); render(); },
  mode: (z, v) => command(T, '/thermostat/settings', { z, k: 'mode', v }),
  temp: (z, k, by) => { nudge(+z, k, +by); render(); },
  run: (id, minutes) => command(W, '/watering/run', { id, minutes }),
  pause: on => command(W, '/watering/pause', { on }),
  clim: async (key, v) => {   // the board wants every setting at once, so start from its newest ones
    W.turn = (W.turn || 0) + 1; W.busy = false;
    await load(W);
    if (W.link !== 'ok') return toast('Watering did not answer. Nothing was changed.');
    const c = W.data.climate, f = {};
    for (const k of ['fanMode', 'fanTemp10', 'fanHum', 'heatMode', 'heatTemp10', 'lightMode', 'lightStart', 'lightEnd', 'lightOff', 'lightBack']) if (c[k] !== undefined) f[k] = c[k];
    f[key] = v;
    await command(W, '/watering/climate', f);
  },
  share: async on => {
    if (on !== 'hide') {
      try { const r = JSON.parse(await post(T, '/pip-share', { on })); shareKey = r.key; sharing = !!r.key; told = { text: '', at: 0 }; tellPip(); }
      catch (e) { return toast(e.message); }
    } else shareKey = '';
    render();
  },
  again: k => { boards[k].err = ''; render(); },
  out: async k => { try { await post(boards[k], k === 't' ? '/thermostat/logout' : '/watering/forget', {}); } catch (e) { return toast(e.message); } boards[k].link = 'login'; boards[k].data = null; render(); },
  hide: id => { layout.hidden.push(id); keepLayout(); render(); },
  show: id => { layout.hidden = layout.hidden.filter(x => x !== id); keepLayout(); render(); },
  move: (id, by) => {   // swaps with the next widget you can see
    const other = render.shown[render.shown.indexOf(id) + +by];
    if (!other) return;
    const a = layout.order.indexOf(id), b = layout.order.indexOf(other);
    layout.order.splice(a, 1); layout.order.splice(b, 0, id);
    keepLayout(); render();
  },
};
document.addEventListener('click', async e => {
  if (e.target.id === 'pip') { cheer = { text: HELLO[Math.floor(Math.random() * HELLO.length)], until: Date.now() + 2500 }; return drawPip(); }
  const el = e.target.closest('[data-act]');
  if (!el || el.disabled) return;
  const act = el.dataset.act, [name, ...args] = act.split(':');
  if (el.dataset.ask && sure !== act) {
    sure = act; clearTimeout(sureTimer); sureTimer = setTimeout(() => { sure = null; render(); }, 4000);
    return render();
  }
  sure = null;
  if (name !== 'temp') el.disabled = true;
  await ACT[name](...args);
  if (el.isConnected) el.disabled = false;
});
document.addEventListener('submit', async e => {
  const k = e.target.dataset.login, b = boards[k];
  if (!k) return;
  e.preventDefault();
  const f = new FormData(e.target), go = e.target.querySelector('button');
  go.disabled = true;
  try {
    const text = await post(b, k === 't' ? '/thermostat/login' : '/watering/login', k === 't' ? { name: f.get('name'), pass: f.get('pass') } : { password: f.get('pass') });
    b.err = text.includes('"setPassword":true') ? 'first' : '';
    if (!b.err) { b.link = 'wait'; b.busy = false; await load(b); }
  } catch (x) { b.err = x.message; if (b.link === 'offline') b.link = 'login'; go.disabled = false; }
  render();
});
$('edit').onclick = () => { editing = !editing; $('edit').textContent = editing ? 'Done' : 'Edit widgets'; $('edit').setAttribute('aria-pressed', editing); render(); };

function tick() { $('clock').textContent = new Date().toLocaleTimeString([], { hour: '2-digit', minute: '2-digit' }); }
const still = matchMedia('(prefers-reduced-motion: reduce)');
let half = 0;   // frames come twice as fast while Pip dances, as on the desktop
setInterval(() => { if (!still.matches && (desk.jam || ++half % 2)) frame++; drawPip(); }, 160);
setInterval(tick, 5000);

// While Pip dances, the page flips through the widgets beside him, one every 8 seconds. Touching,
// typing or scrolling stops it for a minute, so it never gets in the way of using the page.
let show = { on: false, i: -1, at: 0, quietUntil: 0 };
for (const e of ['pointerdown', 'keydown', 'wheel', 'touchstart']) addEventListener(e, () => { show.quietUntil = Date.now() + 60000; slides(); }, { passive: true });
function slides() {
  const board = $('board'), all = [...board.children];
  const list = all.filter(el => el.dataset.id !== 'pip' && !el.dataset.id.startsWith('board-'));
  const typing = document.activeElement && document.activeElement.matches('input, textarea, select');
  const want = desk.jam && !editing && !document.hidden && !typing && Date.now() > show.quietUntil && list.length > 0 && !!els.pip && all.includes(els.pip);
  if (!want) {
    if (show.on) { show.on = false; board.classList.remove('cycling'); all.forEach(el => delete el.dataset.off); }
    return;
  }
  if (!show.on || Date.now() - show.at >= 8000) { show.i = (show.i + 1) % list.length; show.at = Date.now(); }
  show.on = true; board.classList.add('cycling');
  const now = list[show.i % list.length];
  all.forEach(el => { if (el === els.pip || el === now || !list.includes(el)) delete el.dataset.off; else el.dataset.off = ''; });   // sign-in boxes stay
}
setInterval(slides, 1000);
function refresh() { if (document.hidden) return; for (const b of [T, W]) if (b.link !== 'login') load(b); loadExtras(); loadGadgets(); }
setInterval(refresh, 5000);
document.addEventListener('visibilitychange', refresh);
setInterval(pipLook, 10000);
setInterval(tellPip, 5000);
tick(); render(); refresh(); pipLook();
