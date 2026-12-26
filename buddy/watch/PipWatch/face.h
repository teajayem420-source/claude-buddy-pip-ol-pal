// The low power watch face, after the pause-screen watch in GoldenEye 64: a red arc on the left for the battery,
// a blue one on the right for the tracked gadget's signal, and an arrow towards it. Mostly black, because on this
// screen black pixels are switched off. While it shows, Wi-Fi is off, the chip runs slower and Pip listens less often.
#pragma once
void gadgetsPage(); void joinWifi();
String faceNote; uint32_t faceNoteUntil = 0;
void faceSay(const String &s) { faceNote = s; faceNoteUntil = millis() + 5000; dirty = true; }

void trackCatch(const Catch &c) {                // follow one from the gadget list
  Blip *b = blipFor(c.mac, c.type);
  if (!b) { if (rd.blips.size() >= 12) rd.blips.erase(rd.blips.begin()); rd.blips.push_back(Blip()); b = &rd.blips.back(); b->reset(); memcpy(b->mac, c.mac, 6); b->type = c.type; b->level = c.rssi; b->last = c.last | 1; }
  b->ble = c.ble; strlcpy(b->what, c.what, sizeof(b->what)); trackThis(c.mac, c.type);
}
void faceGo() {
  if (radarShowing()) while ((int)pages.size() >= rd.depth) pages.pop_back();   // the radar closes; its directions stay good
  radarOpen = false; faceNoteUntil = 0; saving = true; dirty = true;
}
void faceLeave() { saving = false; tk.turning = false; lastTouch = millis(); dirty = true; }

// radio, chip speed and brightness, changed only when they need to be
void facePower(bool alert) {
  static int radio = 0, mhz = 240, light = -1; static bool wifi = true;
  Blip *b = tk.on ? blipFor(tk.mac, tk.type) : nullptr;
  int r = !saving ? 0 : tk.on ? 1 : 2; bool w = !saving || (b && !b->ble);   // a Wi-Fi gadget can only be followed with Wi-Fi on
  if (r != radio || w != wifi) {
    Detect::quiet(r, w);
    if (w && !wifi) { if (cfg.ssid.length()) joinWifi(); Detect::setScanMode(scanMode); nextState = 0; }
    radio = r; wifi = w;
  }
  int m = !saving || alert ? 240 : motionOn ? 160 : 80;
  if (m != mhz) { setCpuFrequencyMhz(m); mhz = m; }
  int l = alert ? cfg.bright : saving ? min(cfg.bright, 90) : asleep ? 12 : cfg.bright;
  if (l != light) { ((Arduino_CO5300 *)panel)->setBrightness(l); light = l; }
}
uint32_t faceEvery() { return motionOn ? 250 : 1000; }
void faceStep() {                                // called every loop while the face shows
  if (tk.turning && !motionOk) { tk.turning = false; faceSay("No motion sensor"); }
  if (tk.turning && motionReady) { tk.turning = false; startTurn(); dirty = true; }
  if (rd.sweeping) { turnStep(); if (!rd.sweeping) { Blip *b = blipFor(tk.mac, tk.type); if (!b || !b->known) faceSay("Couldn't tell"); } }
}

// angles in degrees clockwise from the top
void faceSeg(float a0, float a1, int r0, int r1, uint32_t col) {
  auto pt = [](float a, int r, int &x, int &y) { a *= PI / 180; x = 205 + (int)lroundf(r * sinf(a)); y = 251 - (int)lroundf(r * cosf(a)); };
  int x[4], y[4]; pt(a0, r0, x[0], y[0]); pt(a0, r1, x[1], y[1]); pt(a1, r1, x[2], y[2]); pt(a1, r0, x[3], y[3]);
  gfx->fillTriangle(x[0], y[0], x[1], y[1], x[2], y[2], C(col)); gfx->fillTriangle(x[0], y[0], x[2], y[2], x[3], y[3], C(col));
}
const int FACE_SEGS = 14;
void faceArc(bool left, int lit, const uint32_t *col, uint32_t off, int blink = -1) {   // fills from the bottom up
  for (int i = 0; i < FACE_SEGS; i++) {
    float a = 143 - i * 8.0f, e = a - 6.2f; bool on = i == blink ? frameNo & 1 : i < lit;
    if (left) { a = 360 - a; e = 360 - e; }
    faceSeg(a, e, 156, 196, on ? col[i * 3 / FACE_SEGS] : off);
  }
}
void faceArrow(float deg, uint32_t col) {
  float a = deg * PI / 180, c = cosf(a), s = sinf(a); const int A[4][2] = {{0, -46}, {30, 32}, {0, 14}, {-30, 32}}; int x[4], y[4];
  for (int i = 0; i < 4; i++) { x[i] = 205 + (int)(A[i][0] * c - A[i][1] * s); y[i] = 274 + (int)(A[i][0] * s + A[i][1] * c); }
  gfx->fillTriangle(x[0], y[0], x[1], y[1], x[2], y[2], C(col)); gfx->fillTriangle(x[0], y[0], x[2], y[2], x[3], y[3], C(col));
}
void faceScreen() {
  const uint32_t RED[3] = {0xc01818, 0xe82a1c, 0xff4a22}, BLUE[3] = {0x1c48d8, 0x2a70ff, 0x54a0ff}, LCD = 0x6cf08c, LCD2 = 0x3c8c54;
  fixedArea = true; gfx->fillScreen(0); uint32_t now = millis();
  int lit = batteryPct < 0 ? 0 : min(FACE_SEGS, (batteryPct * FACE_SEGS + 99) / 100);
  faceArc(true, lit, RED, 0x2c0808, charging && lit < FACE_SEGS ? lit : batteryPct >= 0 && batteryPct <= 15 ? lit - 1 : -1);
  textC(batteryPct < 0 ? String("--%") : String(batteryPct) + "%", 62, 446, 2, RED[2]);

  Blip *b = tk.on ? blipFor(tk.mac, tk.type) : nullptr; uint32_t quiet = b ? (now - b->last) / 1000 : 0; bool live = b && quiet < 20;
  int sig = live ? max(1, min(FACE_SEGS, (int)lroundf((b->level + 100) / 60 * FACE_SEGS))) : 0;
  faceArc(false, sig, BLUE, 0x081038);
  int bx = 318, by = 453; uint16_t bc = C(live ? BLUE[2] : 0x24408c);   // Bluetooth's mark, or a little Wi-Fi fan
  if (!b || b->ble) for (int k = 0; k < 2; k++) {
    gfx->drawLine(bx + k, by - 11, bx + k, by + 11, bc); gfx->drawLine(bx + k, by - 11, bx + 6 + k, by - 5, bc); gfx->drawLine(bx + 6 + k, by - 5, bx - 6 + k, by + 6, bc);
    gfx->drawLine(bx - 6 + k, by - 6, bx + 6 + k, by + 5, bc); gfx->drawLine(bx + 6 + k, by + 5, bx + k, by + 11, bc);
  } else for (int r = 1; r < 20; r += 6) for (int d = -45; d <= 45; d += 4) gfx->fillRect(bx + (int)(r * sinf(d * PI / 180)), by + 8 - (int)(r * cosf(d * PI / 180)), 2, 2, bc);
  text(live ? String((int)lroundf(b->level)) : String("--"), 334, 446, 2, BLUE[2]);

  struct tm t; char s[16] = "--:--"; bool have = getLocalTime(&t, 0); if (have) strftime(s, sizeof(s), "%H:%M", &t); textC(s, 205, 138, 6, LCD);
  if (have) { strftime(s, sizeof(s), "%a %d %b", &t); textC(s, 205, 196, 2, LCD2); }
  if (!b) {
    textC("No gadget tracked", 205, 262, 2, LCD2); textC(String(Detect::nearbyNow(300000)) + " near", 205, 290, 2, LCD);
    btnAt(130, 390, 150, 44, "Pick one"); fixedArea = false; gfx->flush(); return;
  }
  String l1 = String(Detect::typeLabel(b->type)).substring(0, 18), l2;
  if (tk.turning) { l1 = "Hold still..."; textC("?", 205, 254, 5, LCD2); }
  else if (rd.sweeping) {                        // the half ring fills in as you turn from left to right
    int done = 0; for (int i = 0; i < 12; i++) { done += rd.dwell[i] >= 1000; float a = (i * 15 - 82.5f) * PI / 180; gfx->fillCircle(205 + (int)(72 * sinf(a)), 312 - (int)(72 * cosf(a)), 6, C(rd.dwell[i] >= 1000 ? LCD : rd.dwell[i] ? 0xc8a03a : 0x183c24)); }
    float a = max(-95.0f, min(95.0f, turned())) * PI / 180; gfx->drawLine(205, 312, 205 + (int)(56 * sinf(a)), 312 - (int)(56 * cosf(a)), 0xFFFF);
    l1 = !rd.dwell[0] ? "Turn left first" : "Now slowly right"; l2 = String(done * 100 / 12) + "%";
  } else if (aimed(*b)) faceArrow(turnTo(b->dir - turned()), live ? LCD : LCD2);
  else { gfx->drawCircle(205, 274, 38, C(LCD2)); textC("?", 207, 256, 5, LCD2); }
  if (!l2.length()) l2 = quiet >= 20 ? (quiet < 60 ? "quiet " + String(quiet) + "s" : "quiet " + String(quiet / 60) + "m") : metresText(metres(b->level, b->ble));
  if ((int32_t)(faceNoteUntil - now) > 0) l1 = faceNote;
  textC(l1, 205, 332, 2, LCD); textC(l2, 205, 356, 2, LCD2);
  btnAt(130, 390, 150, 44, rd.sweeping || tk.turning ? "Stop" : "Find way");
  fixedArea = false; gfx->flush();
}
void faceTap(int x, int y) {                     // the button finds the direction or picks a gadget; anywhere else wakes Pip
  dirty = true;
  if (x < 110 || x >= 300 || y < 376 || y >= 448) { faceLeave(); return; }
  Blip *b = tk.on ? blipFor(tk.mac, tk.type) : nullptr;
  if (!b) { faceLeave(); pages.clear(); go(gadgetsPage); }
  else if (tk.turning) tk.turning = false;
  else if (rd.sweeping) { endTurn(); if (!b->known) faceSay("Couldn't tell"); }
  else tk.turning = true;
}
