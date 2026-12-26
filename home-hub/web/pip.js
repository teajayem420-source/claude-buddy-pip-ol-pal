// Pip, drawn with the same pixel art as the desktop, phone and thermostat versions, in a
// wider scene. Outfits come from buddy\pip-festive.json, so they match Pip everywhere.
const Pip = (() => {
  const P = 8, GW = 48, GH = 26, SIDE = 8, OX = 5 + SIDE, OY = 4, HZ = 23;
  const DK = '#2b5d46', CALM = ['#6cc79a', '#4fa87e', '#93dcb7'], STORMY = ['#5e7f78', '#435e58', '#7a9a92'];
  const SC = {
    day: [['#9fd8f5', '#b8e3f8', '#d2eef9'], ['#7cc46b', '#5aa64f', '#4a8f42']],
    sunny: [['#7fcbf5', '#a6dcf8', '#ffe8a3'], ['#86cf6f', '#5aa64f', '#4a8f42']],
    night: [['#1d2747', '#26315a', '#313d6b'], ['#2f5a43', '#24402f', '#1c3326']],
    rain: [['#76838f', '#8a96a1', '#9fa9b3'], ['#6c8a74', '#5f7d68', '#4e6a57']],
    storm: [['#343b4e', '#3f475b', '#4b5468'], ['#4a5f52', '#3d5246', '#30443a']],
    snow: [['#b8c4d6', '#cdd6e3', '#e2e8f0'], ['#f4f8fb', '#e2e8ef', '#c8d2dc']],
    cloudy: [['#a8b8c8', '#b8c6d4', '#c8d4de'], ['#7cb46b', '#5a9a4f', '#4a8442']],
    sunset: [['#5a3a7a', '#c8607a', '#f2a060'], ['#4a6a4a', '#3a5a3a', '#2a4a2a']],
    fog: [['#c8ccd0', '#d4d8dc', '#e0e3e6'], ['#9aa8a0', '#8a988f', '#7a887f']],
    rainbow: [['#a9dcf2', '#c6e8f5', '#e3f3f8'], ['#7cc46b', '#5aa64f', '#4a8f42']],
    beach: [['#7fcbf5', '#a6dcf8', '#cdeefa'], ['#f2dca0', '#e8cc88', '#d8b870']],
    space: [['#0b0d1a', '#111530', '#181c3a'], ['#5a5a6a', '#45455a', '#33334a']],
    stage: [['#1e1538', '#2a1d4a', '#3a2560'], ['#8a6a4a', '#5e4632', '#4a3626']],   // rocking out to Spotify
  };
  // Rocking out, as desktop Pip does: headphones, notes, an equalizer and stage lights.
  const BAND = []; for (let a = 0; a <= Math.PI; a += .02) { const x = Math.round(10.5 + 10.5 * Math.cos(a)), y = Math.round(8 - 6.5 * Math.sin(a)); if (!BAND.some(b => b[0] === x && b[1] === y)) BAND.push([x, y]); }
  const CUP = ['sMM', 'sMh', 'sMM', 'sMM'], NOTE = ['.##', '.#.', '##.', '##.'], NOTE2 = ['.####', '.#..#', '##.##', '##.##'];
  const LIGHTS = ['#ff7ad9', '#7ae0ff', '#ffe27a', '#9dff7a'], EQ_X = [4, 6, 41, 43];
  const bar = (b, i) => 4 + ((b * 7 + i * 5 + (b * i) % 3 * 3) % 9 + 9) % 9;   // 4 to 12 cells high
  const circ = [[11, 9, 6.2], [5.5, 11, 4.3], [16.5, 11, 4.3], [14, 6, 4.2], [8, 6.5, 3.6]];
  const inM = (x, y) => y >= 0 && y <= 14 && x >= 0 && x < 22 && circ.some(([cx, cy, r]) => (x + .5 - cx) ** 2 + (y + .5 - cy) ** 2 <= r * r);
  const E = { n: [7,9,8,9,7,10,8,10,13,9,14,9,13,10,14,10], blink: [7,10,8,10,13,10,14,10], happy: [7,9,8,9,6,10,9,10,13,9,14,9,12,10,15,10], xx: [7,8,8,9,7,10,14,8,13,9,14,10] };
  const MO = { flat: [10,12,11,12,12,12], smile: [9,11,13,11,10,12,11,12,12,12], open: [10,12,11,12,12,12,10,13,12,13], tiny: [11,12] };
  const FEET = [7,15,8,15,13,15,14,15];
  const STARS = [3,5,9,3,14,1,19,4,28,2,33,7,38,2,44,6,6,10,41,12,36,16,2,15,31,14];
  const TW = [3,3,9,1,33,2,41,8,2,12,38,15,24,0,6,6,44,20,1,19,15,0,36,2];
  const PEAKS = [[7, 11, 1], [26, 6, 1], [42, 9, 1], [16, 14, 0], [35, 13, 0]];
  const Q = ['.##.', '#..#', '..#.', '.#..', '....', '.#..'], Z = ['###', '.#.', '###'];

  let events = [], skins = [], look = { skin: '', outfit: '', background: 'auto' };
  fetch('/pip-festive.json').then(r => r.json()).then(d => { events = d.events || []; skins = d.skins || []; }).catch(() => {});

  // Desktop Pip's colour. One body cell: shade 0 body, 1 edge, 2 highlight.
  const mix = (a, b, t) => [0, 2, 4].map(i => Math.round(parseInt(a.slice(i, i + 2), 16) * (1 - t) + parseInt(b.slice(i, i + 2), 16) * t).toString(16).padStart(2, '0')).join('');
  function skinCell(sk, alarm, shade, y) {
    let c;
    if (sk.stripes) { const base = sk.stripes[Math.min(5, Math.max(0, Math.floor((y - 1) * 6 / 14)))]; c = shade === 1 ? mix(base, '000000', .22) : shade === 2 ? mix(base, 'ffffff', .45) : base; }
    else c = shade === 0 && sk.under && y >= 12 ? sk.under : sk.body[shade];
    return '#' + (alarm ? mix(c, '4a5a60', .55) : c);
  }

  function easter(y) {
    const a = y % 19, b = Math.floor(y / 100), c = y % 100, d = Math.floor(b / 4), e = b % 4, f = Math.floor((b + 8) / 25), g = Math.floor((b - f + 1) / 3);
    const h = (19 * a + b - d - g + 15) % 30, i = Math.floor(c / 4), k = c % 4, l = (32 + 2 * e + 2 * i - h - k) % 7, m = Math.floor((a + 11 * h + 22 * l) / 451);
    return new Date(y, Math.floor((h + l - 7 * m + 114) / 31) - 1, ((h + l - 7 * m + 114) % 31) + 1);
  }
  function festive(now = new Date()) {
    const today = new Date(now.getFullYear(), now.getMonth(), now.getDate());
    const hits = events.filter(ev => {
      const w = ev.when, starts = [];
      for (const y of [today.getFullYear() - 1, today.getFullYear()]) {
        if (w.every) { const [m, d] = w.every.split('-').map(Number); starts.push(new Date(y, m - 1, d)); }
        if (w.easter !== undefined) { const e = easter(y); e.setDate(e.getDate() + w.easter); starts.push(e); }
      }
      (w.dates || []).forEach(s => { const [y, m, d] = s.split('-').map(Number); starts.push(new Date(y, m - 1, d)); });
      return starts.some(s => { const end = new Date(s); end.setDate(end.getDate() + Math.max(1, w.days || 1)); return today >= s && today < end; });
    });
    return hits.length ? hits[now.getMinutes() % hits.length] : null;
  }

  // mood: calm, happy, warm, sleepy, puzzled, jam (dancing) or alarm
  function draw(canvas, scene, mood, f) {
    // Desktop Pip's chosen background, except when there is trouble. "live" needs the weather
    // there, which the hub does not have, so it keeps the house scenes, like "auto".
    const jam = mood === 'jam', beat = Math.floor(f / 3), since = f % 3;   // about 3 frames a beat
    if (jam) scene = 'stage';
    if (mood !== 'alarm' && Object.hasOwn(SC, look.background) && look.background !== 'stage') scene = look.background;
    if (canvas.width !== GW * P) { canvas.width = GW * P; canvas.height = GH * P; }
    const ctx = canvas.getContext('2d');
    const cells = (x, y, w, h, c) => { ctx.fillStyle = c; ctx.fillRect(x * P, y * P, w * P, h * P); };
    const px = (x, y, c) => cells(x, y, 1, 1, c);
    const shape = (a, ox, oy, c) => { for (let i = 0; i < a.length; i += 2) px(a[i] + ox, a[i + 1] + oy, c); };
    const glyph = (rows, ox, oy, c) => rows.forEach((r, j) => [...r].forEach((ch, i) => { if (ch === '#') px(ox + i, oy + j, c); }));
    const [sky, gr] = SC[scene], dark = ['night', 'storm', 'space', 'stage'].includes(scene), alarm = mood === 'alarm';
    const ev = festive() || events.find(e => e.id === look.outfit);   // a real holiday wins over the picked outfit
    const skin = skins.find(s => s.id === look.skin), face = skin ? '#' + skin.face : DK;

    for (let i = 0; i < 3; i++) cells(0, i * 8, GW, 8, sky[i]);
    if (scene === 'night') {
      for (let i = 0; i < STARS.length; i += 2) if ((f + i) % 5) px(STARS[i], STARS[i + 1], '#fff6c8');
      cells(42, 2, 2, 1, '#f3efd0'); cells(41, 3, 1, 2, '#f3efd0'); cells(42, 5, 2, 1, '#f3efd0');
    }
    if (scene === 'sunny') {
      cells(41, 3, 3, 3, '#f5c842');
      (f % 2 ? [[40, 2], [44, 2], [40, 6], [44, 6]] : [[42, 1], [39, 4], [45, 4], [42, 7]]).forEach(([x, y]) => px(x, y, '#f2a541'));
    }
    if (scene === 'sunset') { cells(3, 14, 7, 1, '#f5c842'); cells(2, 15, 9, 1, '#f5b83a'); }
    if (scene === 'space') {
      for (let i = 0; i < STARS.length; i += 2) if ((f + i) % 4) px(STARS[i], STARS[i + 1], '#ffffff');
      cells(40, 2, 4, 3, '#b38ce8'); cells(41, 1, 2, 5, '#b38ce8'); cells(38, 3, 8, 1, '#f2d0a0');
    }
    if (scene === 'rainbow') {
      const RB = ['#e8605a', '#f2a541', '#f5d547', '#66bb6a', '#4fa3e0', '#8f6bd6'], cx = OX + 11, cy = OY + 15;
      for (let y = 0; y < cy; y++) for (let x = 0; x < GW; x++) { const b = Math.floor(20 - Math.hypot(x + .5 - cx, y + .5 - cy)); if (b >= 0 && b < 6) px(x, y, RB[b]); }
    }
    if (scene === 'stage') for (let y = 0; y < HZ; y += 2) {   // two dotted spotlight beams
      const x = Math.floor(1 + y * .55);
      px(x, y, LIGHTS[beat % 4]); px(GW - 1 - x, y + 1, LIGHTS[(beat + 2) % 4]);
    }
    if (!['beach', 'space', 'stage'].includes(scene)) for (const layer of [1, 0]) for (let x = 0; x < GW; x++) {   // snowy mountains
      let top = HZ, peak = null;
      for (const p of PEAKS) if (p[2] === layer) { const t = p[1] + Math.abs(x - p[0]); if (t < top) { top = t; peak = p; } }
      if (!peak) continue;
      cells(x, top, 1, HZ - top, layer ? (dark ? '#3a4260' : '#a3b4cf') : (dark ? '#2e3550' : '#8396b6'));
      const cap = peak[1] + 4 + (x * 7 % 3);
      if (top < cap) cells(x, top, 1, cap - top, x < peak[0] ? (dark ? '#c8d0e0' : '#ffffff') : (dark ? '#a0aac0' : '#dde6f2'));
    }
    const cloudlet = (x, y, c) => { cells(x + 1, y, 3, 1, c); cells(x, y + 1, 5, 1, c); };
    if (!dark && !['snow', 'stage'].includes(scene)) for (let k = 0; k < (['rain', 'cloudy'].includes(scene) ? 4 : 2); k++)
      cloudlet((Math.floor(f / (4 + k * 2)) + 3 + k * 19) % 56 - 6, 1 + k * 3, ['rain', 'cloudy'].includes(scene) ? '#e4e9ee' : '#f4fbff');
    if (scene === 'fog') for (let i = 0; i < 6; i++) cells((Math.floor(f / 5) + i * 9) % 54 - 6, 8 + i * 2, 8, 1, '#eef0f2');
    if (scene === 'beach') { cells(0, HZ - 3, GW, 3, '#4fa3e0'); for (let i = 0; i < 8; i++) px((f + i * 6) % GW, HZ - 3 + i % 3, '#cdeefa'); }
    cells(0, HZ, GW, 1, gr[0]); cells(0, HZ + 1, GW, GH - HZ - 1, gr[1]);
    [2, 9, 17, 25, 33, 41].forEach(x => { px(x, HZ - 1, gr[0]); px(x + 1, HZ + 2, gr[2]); });
    if (scene === 'rain' || scene === 'storm') for (let i = 0, x = 1; x < GW; i++, x += 4) cells(x, (f * 3 + i * 7) % (HZ - 1), 1, 2, '#b5c0ca');
    if (scene === 'snow') for (let i = 0; i < 16; i++) px((1 + i * 3 + Math.floor(f / 4) % 2) % GW, (f + i * 5) % HZ, '#ffffff');
    if (ev && ev.effect && !alarm) {
      const cols = ev.effect.colors;
      if (ev.effect.type === 'fall') for (let i = 0; i < 16; i++) px(1 + i * 3, (f * 2 + i * 7) % HZ, '#' + cols[(i + Math.floor(f / 3)) % cols.length]);
      if (ev.effect.type === 'twinkle') for (let i = 0; i < TW.length; i += 2) if ((f + i / 2) % 3) px(TW[i], TW[i + 1], '#' + cols[(i / 2) % cols.length]);
    }

    if (jam) EQ_X.forEach((x, i) => {   // green, then yellow, then red as a bar grows; a white peak falls slowly
      const h = Math.max(1, bar(beat, i) - since * 2);
      let cap = 0; for (let k = 0; k < 5; k++) cap = Math.max(cap, bar(beat - k, i) - Math.floor((k * 3 + since) / 2));
      cells(x, HZ - Math.min(h, 6), 1, Math.min(h, 6), '#66bb6a');
      if (h > 6) cells(x, HZ - Math.min(h, 10), 1, Math.min(h, 10) - 6, '#f5d547');
      if (h > 10) cells(x, HZ - h, 1, h - 10, '#e8605a');
      if (cap > h) px(x, HZ - 1 - cap, '#ffffff');
    });
    const plain = alarm ? STORMY : CALM;
    const fx = OX + (alarm && f % 3 === 0 ? 1 : jam ? (beat % 2 ? 1 : -1) : 0),   // dancing: sway each beat, hop on it
      fy = OY + (alarm ? f % 2 : jam ? since - 1 : mood === 'happy' ? (f % 2 ? -1 : 1) : f % 4 < 2 ? 0 : 1);
    for (let y = 0; y < 15; y++) for (let x = 0; x < 22; x++) if (inM(x, y)) {
      const edge = !inM(x - 1, y) || !inM(x + 1, y) || !inM(x, y - 1) || !inM(x, y + 1);
      const shade = edge ? 1 : (!inM(x, y - 2) || !inM(x - 2, y)) && x < 12 && y < 10 ? 2 : 0;
      px(x + fx, y + fy, skin ? skinCell(skin, alarm, shade, y) : plain[shade]);
    }
    const [eye, mouth] = { calm: [f % 9 === 0 ? E.blink : E.n, MO.smile], happy: [E.happy, MO.open], warm: [E.happy, MO.smile],
      sleepy: [E.blink, MO.tiny], puzzled: [E.n, MO.tiny], alarm: [E.xx, MO.open], jam: [E.happy, since <= 1 ? MO.open : MO.smile] }[mood];
    shape(eye, fx, fy, face); shape(mouth, fx, fy, face); shape(FEET, fx, fy, face);
    if (mood === 'warm' || mood === 'happy' || (jam && since <= 1)) { px(5 + fx, 11 + fy, '#e87c8a'); px(16 + fx, 11 + fy, '#e87c8a'); }
    if (jam) {
      BAND.forEach(([x, y]) => px(x + fx, y + fy, y <= 2 ? '#e4e8f0' : '#a0a6b4'));
      const cup = { s: '#b23a44', M: since <= 1 ? '#ff6b75' : '#e8505a', h: '#ffc2c7' };
      CUP.forEach((row, j) => [...row].forEach((ch, i) => { px(fx - 1 + i, fy + 8 + j, cup[ch]); px(fx + 22 - i, fy + 8 + j, cup[ch]); }));
      let k = f % 10;   // notes floating up from his ears
      if (k < 7) glyph(NOTE, OX - 4, OY + 5 - k, LIGHTS[(beat + 1) % 4]);
      k = (f + 5) % 10;
      if (k < 7) glyph(NOTE2, OX + 22, OY + 4 - k, LIGHTS[(beat + 3) % 4]);
    }
    if (ev) for (const a of ev.art || []) a.rows.forEach((row, j) => [...row].forEach((ch, i) => {
      if (a.colors[ch]) px(a.x + i + (a.at === 'pip' ? fx : SIDE), a.y + j + (a.at === 'pip' ? fy : 0), '#' + a.colors[ch]);
    }));
    if (mood === 'puzzled') glyph(Q, fx - 3, fy - 2 + f % 2, dark ? '#c0cad8' : '#2b5d46');
    if (mood === 'sleepy') { const k = f % 6; glyph(Z, fx + 20, fy + 2 - k, dark ? '#c0cad8' : '#5d708c'); }
    if (alarm && f % 3 !== 2) [[0,0],[-1,1],[-2,2],[-1,2],[0,2],[-1,3],[-2,4],[-3,5]].forEach(([x, y]) => px((f % 2 ? 40 : 8) + x, 3 + y, '#f5c842'));
  }
  return { draw, festive, wear: l => { look = l; } };
})();
