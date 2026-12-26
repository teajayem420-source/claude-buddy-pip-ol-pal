// Gadget radar: the 180 degrees ahead of you, with you at the bottom.
// Signal strength gives a rough distance. One antenna can't tell direction, but your body blocks what's behind you: turn
// from your left to your right with the watch out in front, and each gadget is loudest when you face it.
#pragma once
float metres(float rssi, bool ble) { return powf(10, ((ble ? -59.0f : -42.0f) - rssi) / 27.0f); }   // typical strength at 1 m, indoors
String metresText(float d) {                     // always a range: walls and pockets easily double or halve it
  auto f = [](float v) { return v < 10 ? String(max(1, (int)lroundf(v))) : String((int)lroundf(v / 5) * 5); };
  return d < 1 ? String("within 2 m") : d > 60 ? String("over 30 m") : f(d * .5f) + "-" + f(d * 2) + " m";
}
float turnTo(float d) { d = fmodf(d, 360); return d > 180 ? d - 360 : d < -180 ? d + 360 : d; }   // -180 to 180, right is plus
struct Blip {
  uint8_t mac[6]; DetectionType type; float level, sum[12], dir; int n[12]; uint32_t last; bool ble, known; char what[28];
  void clearTurn() { for (int i = 0; i < 12; i++) { sum[i] = 0; n[i] = 0; } known = false; }
  void reset() { clearTurn(); level = dir = 0; last = 0; ble = true; what[0] = 0; }
  void hear(float rssi) { level = last ? level * .8f + rssi * .2f : rssi; last = millis() | 1; }
  void add(float rssi, float deg) { if (fabsf(deg) > 95) return; int s = max(0, min(11, (int)floorf((deg + 90) / 15))); sum[s] += rssi; n[s]++; }   // deg: from where you first faced
  // Fit "loudness = middle + swing towards one direction". Only believed when both sides were heard and it beats plain noise.
  bool solve() {
    float A[3][4] = {}, all = 0; int cover = 0, first = -1, end = 0, N = 0; known = false;
    for (int i = 0; i < 12; i++) if (n[i]) {
      cover++; if (first < 0) first = i; end = i; N += n[i]; all += sum[i]; float a = (i * 15 - 82.5f) * PI / 180, r[4] = {1, cosf(a), sinf(a), sum[i] / n[i]};
      for (int j = 0; j < 3; j++) for (int k = 0; k < 4; k++) A[j][k] += n[i] * r[j] * r[k];
    }
    if (cover < 6 || first > 3 || end < 8) return false;
    A[1][1] += 1; A[2][2] += 1;
    for (int j = 0; j < 3; j++) { if (fabsf(A[j][j]) < 1e-4f) return false; for (int i = 0; i < 3; i++) if (i != j) { float m = A[i][j] / A[j][j]; for (int k = j; k < 4; k++) A[i][k] -= m * A[j][k]; } }
    float mid = A[0][3] / A[0][0], c = A[1][3] / A[1][1], s = A[2][3] / A[2][2], mean = all / N, flat = 0, err = 0;
    for (int i = 0; i < 12; i++) if (n[i]) { float a = (i * 15 - 82.5f) * PI / 180, v = sum[i] / n[i], e = v - mid - c * cosf(a) - s * sinf(a); flat += n[i] * (v - mean) * (v - mean); err += n[i] * e * e; }
    dir = atan2f(s, c) * 180 / PI;
    return known = hypotf(c, s) >= 2.5f && (flat - err) / max(err, .5f) * (cover - 3) / 2 >= 4;
  }
};
bool radarOpen = false;
struct { bool on = false, turning = false; uint8_t mac[6] = {}; DetectionType type = DetectionType::UNKNOWN; } tk;   // the gadget the low power face follows
bool tracked(const uint8_t *mac, DetectionType t) { return tk.on && tk.type == t && !memcmp(tk.mac, mac, 6); }
void faceGo(); void houseView(); void houseStop();
struct { std::vector<Blip> blips; uint32_t dwell[12] = {}, lastStep = 0, doneAt = 0; float front = 0; bool sweeping = false, house = false; int depth = 0; } rd;   // house: showing the map in houseview.h
float fakeTurn = 0;                              // test builds only
float turned() { return facing - rd.front + fakeTurn; }
Blip *blipFor(const uint8_t *mac, DetectionType t) { for (auto &x : rd.blips) if (x.type == t && !memcmp(x.mac, mac, 6)) return &x; return nullptr; }
void radarHit(const uint8_t *mac, DetectionType t, int8_t rssi) {   // called from Detect::loop(), on the same task as the screen
  if (!radarOpen && !tracked(mac, t)) return;
  Blip *b = blipFor(mac, t);
  if (!b) {
    if (rd.blips.size() >= 12) rd.blips.erase(std::min_element(rd.blips.begin(), rd.blips.end(), [](const Blip &x, const Blip &y) { bool tx = tracked(x.mac, x.type), ty = tracked(y.mac, y.type); return tx != ty ? ty : x.last < y.last; }));
    rd.blips.push_back(Blip()); b = &rd.blips.back(); b->reset(); memcpy(b->mac, mac, 6); b->type = t;
  }
  b->hear(rssi); if (rd.sweeping) b->add(rssi, turned());
}
bool radarShowing() { return radarOpen && (int)pages.size() >= rd.depth; }
void startTurn() { for (auto &b : rd.blips) b.clearTurn(); for (auto &d : rd.dwell) d = 0; rd.front = facing; rd.sweeping = true; rd.doneAt = 0; rd.lastStep = millis(); }
void endTurn() {
  rd.sweeping = false; rd.doneAt = millis() | 1; int ahead = 0, behind = 0;
  for (auto &b : rd.blips) if (b.solve()) { if (fabsf(b.dir) <= 90) ahead++; else behind++; }
  react(ahead ? BIG : CURIOUS, ahead ? String(ahead) + " ahead of you!" : behind ? String("Nothing ahead, only behind you.") : String("I couldn't tell which way."), 5);
}
bool aimed(const Blip &b) { return b.known && rd.doneAt && millis() - rd.doneAt < 120000; }   // you've probably walked off by then
void listenSync() {                              // the motion sensor and quick signal reports run only while something needs them
  bool hear = radarOpen || (saving && tk.on), turn = radarOpen || (saving && tk.on && (tk.turning || rd.sweeping || (rd.doneAt && millis() - rd.doneAt < 120000)));
  static bool hearing = false; if (hear != hearing) { hearing = hear; Detect::radar(hear ? radarHit : nullptr); }
  static bool map = false; bool m = radarOpen && rd.house; if (map && !m) houseStop(); map = m;
  if (turn != motionOn) { motionOn = turn; if (!turn) { rd.doneAt = 0; rd.sweeping = false; } }   // with the sensor off he can't know which way you've turned
}
void closeRadar() { radarOpen = false; listenSync(); }
int turnStep() {                                 // notes which way you're facing during a sweep: how many of the 12 slices are done
  uint32_t now = millis(); float t = turned(); int done = 0;
  if (rd.sweeping && fabsf(t) <= 95) rd.dwell[max(0, min(11, (int)floorf((t + 90) / 15)))] += min((uint32_t)500, now - rd.lastStep);
  rd.lastStep = now; for (auto d : rd.dwell) done += d >= 1000; if (rd.sweeping && done == 12) endTurn();
  return done;
}
void trackThis(const uint8_t *mac, DetectionType t) { memcpy(tk.mac, mac, 6); tk.type = t; tk.on = true; tk.turning = false; }

void huntPage(const uint8_t *mac, DetectionType t) {
  Blip *b = blipFor(mac, t); if (!b) { heading("Lost it!"); para("It's too far away now, or it changed its address."); return; }
  static uint32_t at = 0; static float before = 0; static int trend = 0; static uint8_t who[6];
  if (memcmp(who, mac, 6)) { memcpy(who, mac, 6); before = b->level; trend = 0; at = millis(); }
  if (millis() - at > 2500) { trend = b->level > before + 1.5f ? 1 : b->level < before - 1.5f ? -1 : 0; before = b->level; at = millis(); }
  uint32_t ago = (millis() - b->last) / 1000; heading(Detect::typeLabel(t)); if (b->what[0]) para(plain(b->what));
  float f = max(0.0f, min(1.0f, (b->level + 100) / 65)); uint32_t heat = f > .75f ? 0xe8605a : f > .5f ? 0xf2a541 : f > .25f ? 0xf5d547 : 0x4fa3e0;
  if (visible(cy, 40)) { gfx->fillRoundRect(14, cy, 382, 40, 10, C(CARD)); gfx->fillRoundRect(14, cy, max(20, (int)(382 * f)), 40, 10, C(heat)); } cy += 52;
  textC("about " + metresText(metres(b->level, b->ble)), 205, cy, 3, INK); cy += 36;
  textC(ago > 12 ? "Gone quiet..." : trend > 0 ? "WARMER!" : trend < 0 ? "Colder" : "Steady", 205, cy, 3, ago > 12 ? MUTED : trend > 0 ? 0xf2a541 : trend < 0 ? 0x4fa3e0 : MUTED); cy += 38;
  para(String((int)b->level) + " dBm, heard " + String(ago) + " s ago");
  if (aimed(*b)) { float r = turnTo(b->dir - turned()); para(fabsf(r) < 25 ? "Probably straight ahead" : fabsf(r) > 90 ? "Probably behind you" : r > 0 ? "Probably ahead, to the right" : "Probably ahead, to the left", GOLD); }
  if (tracked(mac, t)) { if (btn("Stop tracking")) tk.on = false; } else if (btn("Track on watch face", 1)) { trackThis(mac, t); faceGo(); return; }
  para("Walk slowly and wait a few seconds between steps. Trackers can go quiet for a while, and swap addresses.");
}
void radarPage() {
  if (rd.house) { houseView(); return; }
  for (auto &b : rd.blips) if (!b.what[0]) for (int i = 0; i < Detect::count(); i++) { const Catch &c = Detect::at(i); if (c.type == b.type && !memcmp(c.mac, b.mac, 6)) { b.ble = c.ble; strlcpy(b.what, c.what, sizeof(b.what)); } }
  const int X = 205, Y = 408, R = 186; uint32_t now = millis(); float t = turned(); int done = turnStep();
  auto rad = [](float d) { return (int)(R * logf(1 + min(d, 60.0f)) / logf(61)); };
  auto at = [&](float deg, int r, int &x, int &y) { float a = (deg - 90) * PI / 180; x = X + (int)(r * cosf(a)); y = Y + (int)(r * sinf(a)); };
  gfx->fillCircle(X, Y, R, C(0x0c2a1c)); for (float d : {2.0f, 5.0f, 15.0f, 40.0f}) gfx->drawCircle(X, Y, rad(d), C(0x2f6b4c));
  gfx->fillRect(0, Y + 1, 410, 502 - Y, C(PAGE)); gfx->drawFastHLine(X - R, Y, 2 * R, C(0x2f6b4c)); gfx->drawFastVLine(X, Y - R, R, C(0x1c4631));
  for (float d : {2.0f, 5.0f, 15.0f, 40.0f}) text(String((int)d) + "m", X + 4, Y - rad(d) + 4, 1, 0x7fae95);
  int x, y;
  if (rd.sweeping) for (int i = 0; i < 12; i++) for (int k = 1; k < 15; k += 2) {   // the rim fills in as you turn; the marker is where you face
    at(i * 15 - 90 + k, R + 6, x, y); gfx->fillCircle(x, y, 4, C(rd.dwell[i] >= 1000 ? 0x5cc85c : rd.dwell[i] ? 0xc8a03a : 0x24402f));
  }
  if (rd.sweeping && fabsf(t) <= 95) { at(t, R - 8, x, y); gfx->drawLine(X, Y, x, y, 0xFFFF); gfx->fillCircle(x, y, 6, 0xFFFF); }
  else if (!rd.sweeping) { float a = (now % 4000) / 4000.0f * 180 - 90; at(a, R, x, y); gfx->drawLine(X, Y, x, y, C(0x3fae6f)); }
  int num = 0, ly = 62, behind = 0, shown = 0;
  for (auto &b : rd.blips) {
    num++; if (now - b.last > 90000) continue;
    bool aim = aimed(b) && !rd.sweeping; float rel = aim ? turnTo(b.dir - t) : 0; if (aim && fabsf(rel) > 90) { behind++; continue; }   // only what's ahead
    uint32_t col = now - b.last < 20000 ? Detect::typeColor(b.type) : 0x5a6a64; float m = metres(b.level, b.ble); int r = max(30, min(R - 14, rad(m))), nx, ny;
    if (aim) {                                   // a wide arc on purpose: he knows roughly where, not exactly
      for (float e = -20; e <= 20; e += 1.5f) if (fabsf(rel + e) <= 90) { at(rel + e, r, x, y); gfx->fillCircle(x, y, 3, C(col)); } at(rel, r, nx, ny);
    } else {                                     // direction not known yet: dots all the way across at that distance
      for (int e = -88; e <= 88; e += 8) { at(e, r, x, y); gfx->fillCircle(x, y, 1, C(col)); } at(num * 37 % 140 - 70, r, nx, ny);
    }
    ny = min(ny, Y - 14); gfx->fillCircle(nx, ny, 13, C(col)); textC(String(num), nx, ny - 7, 2, 0x10201a);
    bool hit = tapped(nx - 24, ny - 24, 48, 48);
    if (shown < 5) { text(String(num) + " " + String(Detect::typeLabel(b.type)).substring(0, 15), 24, ly, 2, col); String far = (aim ? "" : "? ") + metresText(m); text(far, 390 - textW(far, 2), ly, 2, INK); hit |= tapped(0, ly - 4, 410, 26); ly += 26; }
    shown++;
    if (hit) { std::array<uint8_t, 6> k; memcpy(k.data(), b.mac, 6); DetectionType ty = b.type; go([k, ty] { huntPage(k.data(), ty); }); return; }
  }
  if (!shown) textC(behind ? "Nothing ahead" : "Listening...", X, 90, 2, MUTED);
  gfx->fillTriangle(X, Y - 14, X - 9, Y, X + 9, Y, 0xFFFF);   // you, facing up
  textC("Ahead of you", X, 24, 2, GOLD); if (!rd.sweeping && btnAt(26, 8, 98, 44, "House")) { rd.house = true; return; } if (btnAt(326, 8, 58, 44, "X")) { back(); return; }
  String note; uint32_t nc = MUTED;
  if (!motionOk) { note = "Motion sensor not found"; nc = WARN; }
  else if (!motionReady) note = "Hold still a moment...";
  else if (rd.sweeping) { note = done < 1 || t > -60 && !rd.dwell[0] ? "Turn to your left first" : "Now slowly to your right"; nc = GOLD; }
  else if (behind) note = String(behind) + " behind you, hidden"; else note = shown ? "Tap one to hunt it" : "";
  textC(note, X, 416, 2, nc);
  if (rd.sweeping) { if (btnAt(70, 440, 270, 50, "Stop (" + String(done * 100 / 12) + "%)")) endTurn(); }
  else if (btnAt(70, 440, 270, 50, "Find directions", 1, motionOk && motionReady)) startTurn();
}
void openRadar() {
  rd.blips.erase(std::remove_if(rd.blips.begin(), rd.blips.end(), [](const Blip &b) { return !tracked(b.mac, b.type); }), rd.blips.end()); for (auto &d : rd.dwell) d = 0; rd.sweeping = false; rd.doneAt = 0; rd.front = facing; rd.house = false; radarOpen = true; listenSync();
  go(radarPage, true); rd.depth = pages.size();
}
