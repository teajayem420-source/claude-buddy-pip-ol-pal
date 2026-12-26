// Touch, pages, buttons and the on-screen keyboard. Pages are plain functions that draw themselves and
// react to taps as they draw, e.g.  if (btn("Roll")) roll();
#pragma once
typedef std::function<void()> Fn;
typedef std::vector<String> Lines;

const uint32_t INK = 0xe6f6ee, MUTED = 0x8fb3a4, CARD = 0x1f3a2f, PAGE = 0x10201a, GREEN = 0x3f9a70, GOLD = 0xf5d547, WARN = 0xf08a7a;
const int VIEW_T = 100, VIEW_B = 442;            // pages scroll between the header and the Back bar

uint32_t rnd(uint32_t n) {                       // fair 0..n-1 from the chip's random number generator
  if (n < 2) return 0;
  uint32_t lim = 0xFFFFFFFFu - 0xFFFFFFFFu % n, r;
  do r = esp_random(); while (r >= lim);
  return r % n;
}
int rollDie(int n) { return 1 + rnd(n); }
bool chance(int pct) { return (int)rnd(100) < pct; }

String plain(const String &s) {                  // the built-in font only has plain letters, so tidy anything fancier
  String o; const uint8_t *p = (const uint8_t *)s.c_str();
  while (*p) {
    if (*p < 0x80) { if (*p >= 32 || *p == '\n') o += (char)*p; p++; continue; }
    uint32_t u = 0; int n = *p >= 0xF0 ? 3 : *p >= 0xE0 ? 2 : 1; u = *p & (0x3F >> n); p++;
    while (n-- && (*p & 0xC0) == 0x80) u = (u << 6) | (*p++ & 0x3F);
    if (u == 0x2019 || u == 0x2018) o += '\''; else if (u == 0x201C || u == 0x201D) o += '"';
    else if (u == 0x2013 || u == 0x2014 || u == 0x2212) o += '-'; else if (u == 0x2026) o += "...";
    else if (u == 0xA2) o += 'c'; else if (u >= 0xE8 && u <= 0xEB) o += 'e'; else if (u >= 0xE0 && u <= 0xE5) o += 'a';
    else if (u >= 0xF2 && u <= 0xF6) o += 'o'; else if (u == 0xC9) o += 'E'; else if (u == 0xE7) o += 'c'; else if (u == 0xF1) o += 'n';
    else if (u >= 0xEC && u <= 0xEF) o += 'i'; else if (u >= 0xF9 && u <= 0xFC) o += 'u';
  }
  o.trim(); return o;
}

// ---------- his reactions ----------
Mood localMood = IDLE; uint32_t localMoodUntil = 0;
String localSay; uint32_t localSayUntil = 0;
bool dirty = true;                               // something changed: draw again now
void say(const String &t, uint32_t secs) { localSay = plain(t); localSayUntil = millis() + secs * 1000; dirty = true; }
void mood(Mood m, uint32_t secs) { localMood = m; localMoodUntil = millis() + secs * 1000; dirty = true; }
void react(Mood m, const String &t, uint32_t secs = 3) { mood(m, secs < 3 ? secs : 3); say(t, secs); }

struct Later { uint32_t at; Fn fn; };
std::vector<Later> laters;
void later(uint32_t ms, Fn fn) { laters.push_back({millis() + ms, fn}); }
void runLaters() {
  for (size_t i = 0; i < laters.size(); i++)
    if ((int32_t)(millis() - laters[i].at) >= 0) { Fn f = laters[i].fn; laters.erase(laters.begin() + i); i--; f(); dirty = true; }
}

// ---------- which way you've turned: the watch's motion sensor (QMI8658), read only while the radar is open ----------
std::atomic<bool> motionOn{false}, motionOk{true}, motionReady{false};
std::atomic<float> facing{0};                    // degrees turned clockwise since the radar opened
void motionStep() {
  static bool on = false; static uint32_t last = 0; static float bias = 0, sum = 0, lo = 0, hi = 0; static int n = 0;
  auto put = [](uint8_t r, uint8_t v) { Wire.beginTransmission(0x6B); Wire.write(r); Wire.write(v); return Wire.endTransmission() == 0; };
  if (!motionOn) { if (on) { put(0x08, 0); on = false; } motionReady = false; return; }
  if (!on) {                                     // +-4 g and +-512 degrees a second, about 230 readings a second
    motionReady = false; motionOk = put(0x02, 0x40) && put(0x03, 0x15) && put(0x04, 0x55) && put(0x08, 0x03); on = true; n = -20; bias = sum = 0; last = micros(); return;
  }
  Wire.beginTransmission(0x6B); Wire.write(0x35); if (Wire.endTransmission(false) != 0 || Wire.requestFrom(0x6B, 12) != 12) return;
  int16_t v[6]; for (auto &k : v) { uint8_t a = Wire.read(), b = Wire.read(); k = (int16_t)(a | (b << 8)); }
  uint32_t now = micros(); float dt = min(.2f, (now - last) / 1e6f); last = now;
  float g = sqrtf((float)v[0] * v[0] + (float)v[1] * v[1] + (float)v[2] * v[2]); if (g < 1000) return;
  float rate = (v[0] * (float)v[3] + v[1] * (float)v[4] + v[2] * (float)v[5]) / g / 64.0f;   // turning around "up", however the watch is tilted
  if (!motionReady) {                            // about a second held still tells us the sensor's own drift
    if (n++ < 0) { sum = 0; return; } if (n == 1) lo = hi = rate; lo = min(lo, rate); hi = max(hi, rate); sum += rate;
    if (hi - lo > 6) { n = 0; sum = 0; } else if (n >= 60) { bias = sum / n; motionReady = true; } return;
  }
  if (fabsf(rate - bias) > .5f) facing = facing - (rate - bias) * dt;
}

// ---------- touch: its own task, so quick taps are never missed while a frame is being drawn ----------
struct TapAt { int16_t x, y; };
QueueHandle_t tapQ;
std::atomic<int> dragBy{0}, swipe{0};            // swipe: 1 = right (back), -1 = left
std::atomic<uint32_t> lastTouch{0};
std::atomic<bool> asleep{false}, saving{false};   // saving: the low power face is showing
void touchTask(void *) {
  bool down = false, drag = false, waking = false; int x0 = 0, y0 = 0, lx = 0, ly = 0; uint32_t t0 = 0;
  for (;;) {
    vTaskDelay(pdMS_TO_TICKS(saving && !motionOn ? 40 : 12)); motionStep();
    Wire.beginTransmission(0x38); Wire.write(0x02);
    if (Wire.endTransmission(false) != 0 || Wire.requestFrom(0x38, 5) != 5) continue;
    uint8_t b[5]; for (auto &v : b) v = Wire.read();
    int n = b[0] & 15, x = ((b[1] & 15) << 8) | b[2], y = ((b[3] & 15) << 8) | b[4];
    if (n == 1 || n == 2) {
      if (!down) { down = true; drag = false; waking = asleep; x0 = lx = x; y0 = ly = y; t0 = millis(); }
      else {
        if (!drag && (abs(x - x0) > 16 || abs(y - y0) > 16)) { drag = true; ly = y; }
        if (drag && !waking) dragBy += y - ly;
        lx = x; ly = y;
      }
      lastTouch = millis();
    } else if (down) {
      down = false;
      if (waking) continue;                      // the first touch only wakes the screen
      if (!drag) { TapAt t = {(int16_t)x0, (int16_t)y0}; if (millis() - t0 < 1500) xQueueSend(tapQ, &t, 0); }
      else if (abs(lx - x0) > 90 && abs(lx - x0) > 2 * abs(ly - y0)) swipe = lx > x0 ? 1 : -1;
    }
  }
}

// ---------- pages ----------
struct Page { Fn fn; int scroll; bool full; };
std::vector<Page> pages;                         // empty = Pip's home screen
int tapX = -1, tapY = -1, cy = 0;                // this frame's tap, and where the next item goes
bool fixedArea = false;                          // drawing the header or Back bar, not scrolling content
void go(Fn fn, bool full = false) { pages.push_back({fn, 0, full}); dirty = true; }
void back() { if (!pages.empty()) pages.pop_back(); dirty = true; }
void goHome() { pages.clear(); dirty = true; }
void swapTo(Fn fn) { if (!pages.empty()) pages.pop_back(); go(fn); }   // replace this page
void toTop() { if (!pages.empty()) pages.back().scroll = 0; }

bool tapped(int x, int y, int w, int h) {
  if (tapX < x || tapX >= x + w || tapY < y || tapY >= y + h) return false;
  if (!fixedArea && (tapY < VIEW_T || tapY >= VIEW_B)) return false;
  tapX = -1; dirty = true; return true;
}
bool visible(int y, int h) { return fixedArea || (y + h > VIEW_T && y < VIEW_B); }
void text(const String &s, int x, int y, int size, uint32_t col) {
  if (!visible(y, 8 * size)) return;
  gfx->setTextWrap(false); gfx->setTextSize(size); gfx->setTextColor(C(col)); gfx->setCursor(x, y); gfx->print(s);
}
int textW(const String &s, int size) { return s.length() * 6 * size; }
void textC(const String &s, int cx, int y, int size, uint32_t col) { text(s, cx - textW(s, size) / 2, y, size, col); }
Lines wrap(const String &s, int cols) {
  Lines out; String cur; int i = 0, n = s.length();
  while (i <= n) {
    int j = i; while (j < n && s[j] != ' ' && s[j] != '\n') j++;
    String w = s.substring(i, j);
    while ((int)w.length() > cols) { if (cur.length()) { out.push_back(cur); cur = ""; } out.push_back(w.substring(0, cols)); w = w.substring(cols); }
    if (cur.length() && (int)(cur.length() + 1 + w.length()) > cols) { out.push_back(cur); cur = w; }
    else if (w.length()) cur = cur.length() ? cur + " " + w : w;
    if (j >= n || s[j] == '\n') { out.push_back(cur); cur = ""; }
    i = j + 1;
  }
  while (!out.empty() && !out.back().length()) out.pop_back();
  return out;
}
void heading(const String &s) {
  int size = s.length() <= 20 ? 3 : 2;
  for (auto &l : wrap(s, size == 3 ? 20 : 31)) { text(l, 18, cy, size, INK); cy += 9 * size; }
  cy += 8;
}
void para(const String &s, uint32_t col = MUTED, int size = 2) {
  for (auto &l : wrap(s, 374 / (6 * size))) { text(l, 18, cy, size, col); cy += 10 * size; }
  cy += 8;
}
// kind: 0 normal, 1 main button, 2 chosen
bool btnAt(int x, int y, int w, int h, const String &label, int kind = 0, bool on = true) {
  if (visible(y, h)) {
    uint32_t bg = !on ? 0x18281f : kind == 1 ? GREEN : kind == 2 ? 0x8a6a1a : 0x2b4a3d, fg = on ? 0xffffff : 0x587066;
    gfx->fillRoundRect(x, y, w, h, 10, C(bg));
    int size = 2; Lines ls = wrap(label, max(1, (w - 8) / 12));
    if ((int)ls.size() * 18 > h) { size = 1; ls = wrap(label, max(1, (w - 6) / 6)); }
    int lh = 9 * size, ty = y + (h - (int)ls.size() * lh) / 2 + size / 2;
    for (auto &l : ls) { textC(l, x + w / 2, ty, size, fg); ty += lh; }
  }
  return on && tapped(x, y, w, h);
}
bool btn(const String &label, int kind = 0, bool on = true) { bool t = btnAt(14, cy, 382, 50, label, kind, on); cy += 58; return t; }
// a row of equal buttons: gives the one tapped, or -1. main: which one is green. offMask: bits of greyed-out ones
int btnRow(std::initializer_list<String> labels, int main = -1, uint32_t offMask = 0, int h = 50) {
  int n = labels.size(), w = (382 - (n - 1) * 8) / n, i = 0, hit = -1;
  for (auto &l : labels) { if (btnAt(14 + i * (w + 8), cy, w, h, l, i == main ? 1 : 0, !(offMask & (1u << i)))) hit = i; i++; }
  cy += h + 8; return hit;
}
// a card with a title and smaller text under it. mark: -1 none, 0/1 unticked/ticked
bool card(const String &title, const String &sub = "", int mark = -1, uint32_t stripe = 0, uint32_t titleCol = INK) {
  int x = stripe ? 34 : 26, cols = (384 - x - (mark >= 0 ? 34 : 0)) / 12;
  Lines a = wrap(title, cols), b = sub.length() ? wrap(sub, cols) : Lines();
  int h = 16 + (a.size() + b.size()) * 20, y = cy; cy += h + 7;
  if (visible(y, h)) {
    gfx->fillRoundRect(14, y, 382, h, 9, C(CARD));
    if (stripe) gfx->fillRect(22, y + 9, 5, h - 18, C(stripe));
    int ty = y + 10;
    for (auto &l : a) { text(l, x, ty, 2, titleCol); ty += 20; }
    for (auto &l : b) { text(l, x, ty, 2, MUTED); ty += 20; }
    if (mark >= 0) { gfx->drawCircle(374, y + h / 2, 11, C(MUTED)); if (mark) gfx->fillCircle(374, y + h / 2, 7, C(GOLD)); }
  }
  return tapped(14, y, 382, h);
}
bool toggle(const String &label, bool on, const String &sub = "") { return card(label, sub, on ? 1 : 0); }

// ---------- on-screen keyboard ----------
struct Keyboard { String title, value; int most = 40, layer = 0; bool shift = false, mask = false, show = false; std::function<void(String)> done; std::function<String(const String &)> hint; } kb;
void keyboardPage() {
  const char *const rows[4][3] = {{"qwertyuiop", "asdfghjkl", "zxcvbnm"}, {"QWERTYUIOP", "ASDFGHJKL", "ZXCVBNM"},
                                  {"1234567890", "@#$%&-+()/", "*\"':;!?,"}, {"~`|^_={}[]", "\\<>", ""}};
  int layer = kb.layer ? kb.layer + 1 : kb.shift ? 1 : 0;
  Lines tl = wrap(kb.title, 25); int y = 22;
  for (size_t i = 0; i < tl.size() && i < 2; i++) { text(tl[i], 34, y, 2, MUTED); y += 19; }
  if (btnAt(334, 14, 52, 46, "X")) { back(); return; }
  gfx->fillRoundRect(12, 68, 386, 74, 10, C(CARD));
  String shown = kb.value; if (kb.mask && !kb.show) { shown = ""; for (size_t i = 0; i < kb.value.length(); i++) shown += '*'; }
  shown += '_';
  std::vector<String> parts; for (int i = 0; i < (int)shown.length(); i += 30) parts.push_back(shown.substring(i, i + 30));
  int first = max(0, (int)parts.size() - 3);
  for (int i = first; i < (int)parts.size(); i++) text(parts[i], 22, 76 + (i - first) * 21, 2, 0xffffff);
  if (kb.mask) { if (btnAt(120, 148, 170, 38, kb.show ? "Hide" : "Show")) kb.show = !kb.show; }
  else if (kb.hint) { y = 149; for (auto &l : wrap(kb.hint(kb.value), 31)) { if (y > 175) break; text(l, 16, y, 2, GOLD); y += 19; } }
  auto put = [](char c) { if ((int)kb.value.length() < kb.most) kb.value += c; if (kb.shift && !kb.layer) kb.shift = false; };
  for (int r = 0; r < 3; r++) {
    const char *k = rows[layer][r]; int n = strlen(k), ky = 194 + r * 58, x = 10, w = 39;
    if (r == 2) {
      if (btnAt(8, ky, 50, 52, kb.layer ? (kb.layer == 1 ? "~[<" : "@#1") : "Aa", kb.shift && !kb.layer ? 2 : 0)) { if (!kb.layer) kb.shift = !kb.shift; else kb.layer = 3 - kb.layer; return; }
      if (btnAt(352, ky, 50, 52, "Del")) { if (kb.value.length()) kb.value.remove(kb.value.length() - 1); }
      x = 62; w = n ? 286 / n : 39;
    } else x = (410 - n * w) / 2;
    for (int i = 0; i < n; i++) if (btnAt(x + i * w + 1, ky, w - 3, 52, String(k[i]))) put(k[i]);
  }
  if (btnAt(24, 370, 76, 54, kb.layer ? "abc" : "123")) kb.layer = kb.layer ? 0 : 1;
  if (btnAt(106, 370, 42, 54, ",")) put(',');
  if (btnAt(154, 370, 184, 54, "space")) put(' ');
  if (btnAt(344, 370, 42, 54, ".")) put('.');
  if (btnAt(60, 432, 290, 52, "OK", 1)) { auto d = kb.done; String v = kb.value; v.trim(); if (kb.mask) v = kb.value; back(); if (d) d(v); }
}
void ask(const String &title, const String &initial, int most, std::function<void(String)> done, bool mask = false, std::function<String(const String &)> hint = nullptr, bool digits = false) {
  kb.title = title; kb.value = initial; kb.most = most; kb.done = done; kb.mask = mask; kb.hint = hint;
  kb.layer = digits ? 1 : 0; kb.shift = false; kb.show = false; go(keyboardPage, true);
}
