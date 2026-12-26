// Wi-Fi, the paired link to Pip on the PC (the same phone link, with its 6-digit code), saved files, sound and battery.
#pragma once
const int PC_PORT = 4211;

// ---------- a tiny JSON reader: points into the text, copes with missing things ----------
const char *jws(const char *p) { while (p && (*p == ' ' || *p == '\n' || *p == '\r' || *p == '\t')) p++; return p; }
const char *jskip(const char *p) {               // just past one value
  p = jws(p); if (!p || !*p) return nullptr;
  if (*p == '"') { for (p++; *p && *p != '"'; p++) if (*p == '\\' && p[1]) p++; return *p ? p + 1 : nullptr; }
  if (*p == '{' || *p == '[') {
    int depth = 0;
    while (*p) {
      if (*p == '"') { p = jskip(p); if (!p) return nullptr; continue; }
      if (*p == '{' || *p == '[') depth++;
      if (*p == '}' || *p == ']') { if (!--depth) return p + 1; }
      p++;
    }
    return nullptr;
  }
  while (*p && *p != ',' && *p != '}' && *p != ']') p++;
  return p;
}
const char *jget(const char *o, const char *key) {
  o = jws(o); if (!o || *o != '{') return nullptr;
  size_t n = strlen(key); const char *p = jws(o + 1);
  while (p && *p == '"') {
    bool same = !strncmp(p + 1, key, n) && p[n + 1] == '"';
    p = jws(jskip(p)); if (!p || *p != ':') return nullptr;
    p = jws(p + 1); if (same) return p;
    p = jws(jskip(p)); if (!p || *p != ',') return nullptr;
    p = jws(p + 1);
  }
  return nullptr;
}
const char *jfirst(const char *a) { a = jws(a); if (!a || *a != '[') return nullptr; a = jws(a + 1); return *a == ']' ? nullptr : a; }
const char *jnext(const char *v) { v = jws(jskip(v)); return v && *v == ',' ? jws(v + 1) : nullptr; }
String jstr(const char *p) {
  p = jws(p); if (!p || !strncmp(p, "null", 4)) return "";
  if (*p != '"') { const char *e = jskip(p); String s; while (p < e) s += *p++; s.trim(); return s; }
  String s;
  for (p++; *p && *p != '"'; p++) {
    if (*p != '\\') { s += *p; continue; }
    p++; if (!*p) break;
    if (*p == 'n') s += '\n'; else if (*p == 't' || *p == 'r' || *p == 'b' || *p == 'f') s += ' ';
    else if (*p == 'u') {
      uint32_t u = 0; int k = 0; for (; k < 4 && isxdigit((int)p[1]); k++, p++) u = u * 16 + (isdigit((int)p[1]) ? p[1] - '0' : (p[1] | 32) - 'a' + 10);
      if (u < 0x80) s += (char)u; else if (u < 0x800) { s += (char)(0xC0 | u >> 6); s += (char)(0x80 | (u & 63)); }
      else { s += (char)(0xE0 | u >> 12); s += (char)(0x80 | ((u >> 6) & 63)); s += (char)(0x80 | (u & 63)); }
    } else s += *p;
  }
  return s;
}
double jnum(const char *p) { return p ? atof(jstr(p).c_str()) : 0; }
bool jtrue(const char *p) { p = jws(p); return p && !strncmp(p, "true", 4); }
String jq(const String &s) {                     // text as a JSON string
  String o = "\""; for (size_t i = 0; i < s.length(); i++) { char c = s[i]; if (c == '"' || c == '\\') { o += '\\'; o += c; } else if (c == '\n') o += "\\n"; else if ((uint8_t)c >= 32) o += c; }
  return o + "\"";
}
template <class T, class F> String jlist(const std::vector<T> &v, F f) { String o = "["; for (size_t i = 0; i < v.size(); i++) { if (i) o += ','; o += f(v[i]); } return o + "]"; }

time_t isoTime(const String &s) {                // "2026-12-25T13:45:00.12Z", or with an offset, or none (this time zone)
  int y, mo, d, h, mi, se; if (sscanf(s.c_str(), "%d-%d-%dT%d:%d:%d", &y, &mo, &d, &h, &mi, &se) != 6) return 0;
  int at = s.indexOf('Z', 19), plus = s.indexOf('+', 19), minus = s.indexOf('-', 19);
  if (at < 0 && plus < 0 && minus < 0) { struct tm t = {}; t.tm_year = y - 1900; t.tm_mon = mo - 1; t.tm_mday = d; t.tm_hour = h; t.tm_min = mi; t.tm_sec = se; t.tm_isdst = -1; return mktime(&t); }
  int yy = mo <= 2 ? y - 1 : y, era = yy / 400, yoe = yy - era * 400, doy = (153 * (mo + (mo > 2 ? -3 : 9)) + 2) / 5 + d - 1, doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
  time_t t = (time_t)(era * 146097 + doe - 719468) * 86400 + h * 3600 + mi * 60 + se;
  int k = plus > 0 ? plus : minus; if (at < 0 && k > 0) { int off = s.substring(k + 1, k + 3).toInt() * 3600 + s.substring(k + 4, k + 6).toInt() * 60; t += plus > 0 ? -off : off; }
  return t;
}
String agoText(const String &iso) {
  time_t t = isoTime(iso), n = time(nullptr); if (!t || n < 1700000000) return "";
  long s = max(0L, (long)(n - t));
  return s < 60 ? String(s) + " s ago" : s < 3600 ? String(s / 60) + " min ago" : s < 172800 ? String(s / 3600) + " h ago" : String(s / 86400) + " days ago";
}

// ---------- settings ----------
struct Settings { String skin, outfit, bg = "auto", players = "Me", pcKey, pcIp, ssid, pass; bool mute = false, alerts = true, dance = true, dim = true, pipPlays = true; int bright = 180; } cfg;
void loadSettings() {
  cfg.skin = prefs.getString("skin", ""); cfg.outfit = prefs.getString("outfit", ""); cfg.bg = prefs.getString("bg", "auto");
  cfg.players = prefs.getString("players", "Me"); cfg.pcKey = prefs.getString("pckey", ""); cfg.pcIp = prefs.getString("pcip", "");
  cfg.ssid = prefs.getString("ssid", PIP_WIFI_SSID); cfg.pass = prefs.getString("pass", PIP_WIFI_PASSWORD);
  cfg.mute = prefs.getBool("mute", false); cfg.alerts = prefs.getBool("alerts", true); cfg.dance = prefs.getBool("dance", true);
  cfg.dim = prefs.getBool("dim", true); cfg.pipPlays = prefs.getBool("pipplays", true); cfg.bright = prefs.getInt("bright", 180);
}

// ---------- asking the PC: done by a separate task, so Pip never freezes while waiting ----------
typedef std::function<void(int, const String &)> Reply;   // HTTP status (or below 0: couldn't reach it), body
struct Ask { String path, body, ip, key; Reply cb; int code = -1; String res; };
QueueHandle_t askQ, replyQ;
bool homeAddress(const IPAddress &a) { return a[0] == 10 || (a[0] == 172 && a[1] >= 16 && a[1] <= 31) || (a[0] == 192 && a[1] == 168); }
// One line of the answer. Resting between looks matters: the library's own readStringUntil spins without a break, and if the PC was
// slow to answer that starved the chip's other jobs until its watchdog restarted the watch.
String readLine(WiFiClient &c, uint32_t by) {
  String s; while ((int32_t)(by - millis()) > 0 && s.length() < 2000) { int ch = c.available() ? c.read() : -1; if (ch == '\n') break; if (ch >= 0) s += (char)ch; else { if (!c.connected() && !c.available()) break; vTaskDelay(pdMS_TO_TICKS(5)); } }
  return s;
}
void httpAsk(Ask &a) {
  IPAddress ip; if (WiFi.status() != WL_CONNECTED || !ip.fromString(a.ip) || !homeAddress(ip)) return;
  WiFiClient c; if (!c.connect(ip, PC_PORT, 2500)) return;
  uint32_t by = millis() + 8000;
  bool post = a.body.length();
  String r = String(post ? "POST " : "GET ") + a.path + " HTTP/1.1\r\nHost: " + a.ip + "\r\nX-Pip-Key: " + a.key + "\r\nConnection: close\r\n";
  if (post) r += "Content-Type: application/json\r\nContent-Length: " + String(a.body.length()) + "\r\n";
  c.print(r + "\r\n" + a.body);
  String line = readLine(c, by); int sp = line.indexOf(' '); if (sp < 0) { c.stop(); return; }
  int code = line.substring(sp + 1).toInt(), len = 0;
  while ((line = readLine(c, by)).length() > 1) { String l = line; l.toLowerCase(); if (l.startsWith("content-length:")) len = l.substring(15).toInt(); }
  if (len < 0 || len > 200000) { c.stop(); return; }
  char *buf = (char *)ps_malloc(len + 1); if (!buf) { c.stop(); return; }
  int got = 0; uint32_t t0 = millis();
  while (got < len && millis() - t0 < 8000) { int n = c.read((uint8_t *)buf + got, len - got); if (n > 0) got += n; else { if (!c.connected() && !c.available()) break; vTaskDelay(pdMS_TO_TICKS(5)); } }
  c.stop(); buf[got] = 0;
  if (got == len) { a.res = buf; a.code = code; }
  free(buf);
}
void lookUp(Ask &a) { IPAddress ip; if (WiFi.status() == WL_CONNECTED && WiFi.hostByName(a.path.c_str() + 4, ip) && homeAddress(ip)) { a.res = ip.toString(); a.code = 200; } }   // "dns:name.local" -> its address at home
void netTask(void *) { for (;;) { Ask *a; if (xQueueReceive(askQ, &a, portMAX_DELAY)) { if (a->path.startsWith("dns:")) lookUp(*a); else httpAsk(*a); xQueueSend(replyQ, &a, portMAX_DELAY); } } }
#ifdef PIP_SELFTEST
void testAsk(Ask *a);
#endif
void askPc(const String &ip, const String &key, const String &path, const String &body, Reply cb) {
  Ask *a = new Ask; a->ip = ip; a->key = key; a->path = path; a->body = body; a->cb = cb;
#ifdef PIP_SELFTEST
  testAsk(a); return;
#endif
  if (xQueueSend(askQ, &a, 0) != pdTRUE) { delete a; if (cb) cb(-2, ""); }
}
uint32_t linkOkAt = 0; bool linkRefused = false;
bool paired() { return cfg.pcKey.length() == 6 && cfg.pcIp.length(); }
bool linked() { return paired() && linkOkAt && millis() - linkOkAt < 20000; }
void api(const String &path, Reply cb = nullptr, const String &body = "") {
  if (!paired()) { if (cb) cb(-3, ""); return; }
  askPc(cfg.pcIp, cfg.pcKey, path, body, [cb](int code, const String &res) {
    if (code == 200) { linkOkAt = millis(); linkRefused = false; }
    if (code == 401) { linkRefused = true; linkOkAt = 0; }
    if (cb) cb(code, res);
  });
}
void runReplies() { Ask *a; while (xQueueReceive(replyQ, &a, 0)) { if (a->cb) a->cb(a->code, a->res); delete a; dirty = true; } }

// ---------- what Pip on the PC is up to: his mood, saying, look and background ----------
struct Mirror { String mood = "idle", say, festId, skin, outfit, bg, background = "auto"; bool worn = false; } mirror;
Mood moodNamed(const String &s) {
  const struct { const char *n; Mood m; } T[] = {{"blink", BLINK}, {"wink", WINK}, {"curious", CURIOUS}, {"drift", DRIFT}, {"sunny", SUNNY}, {"big", BIG}, {"sleepy", SLEEPY},
    {"rain", RAIN}, {"storm", STORM}, {"rainbow", RAINBOW_MOOD}, {"guard", GUARD}, {"jam", JAM}};
  for (auto &t : T) if (s == t.n) return t.m;
  return IDLE;
}
int sceneNamed(const String &s) { for (int i = 0; i < S_PICKABLE; i++) if (s == BG_IDS[i]) return i; return -1; }
int skinNamed(const String &s) { for (int i = 0; i < (int)(sizeof(SKIN_DEFS) / sizeof(SKIN_DEFS[0])); i++) if (s == SKIN_DEFS[i].id) return i; return -1; }
const int N_OUTFITS = sizeof(OUTFITS) / sizeof(OUTFITS[0]);
int outfitNamed(const String &s) { for (int i = 0; i < N_OUTFITS; i++) if (s == OUTFITS[i].id) return i; return -1; }
bool stateBusy = false; uint32_t nextState = 0;
void pollState() {
  if (!paired() || stateBusy || millis() < nextState) return;
#ifndef PIP_SELFTEST
  if (WiFi.status() != WL_CONNECTED) return;
#endif
  stateBusy = true;
  api("/api/state", [](int code, const String &r) {
    stateBusy = false; nextState = millis() + (code == 200 ? 2500 : 8000);
    if (code != 200) return;
    const char *j = r.c_str(), *f = jget(j, "festive");
    mirror.mood = jstr(jget(j, "mood")); mirror.say = plain(jstr(jget(j, "say"))); mirror.skin = jstr(jget(j, "skin")); mirror.outfit = jstr(jget(j, "outfit"));
    mirror.bg = jstr(jget(j, "bg")); mirror.background = jstr(jget(j, "background")); mirror.festId = jstr(jget(f, "id")); mirror.worn = jtrue(jget(f, "worn"));
    if (mirror.skin != cfg.skin) { cfg.skin = mirror.skin; prefs.putString("skin", cfg.skin); }        // remember his look for when the PC is away
    if (mirror.outfit != cfg.outfit) { cfg.outfit = mirror.outfit; prefs.putString("outfit", cfg.outfit); }
    if (mirror.background != cfg.bg) { cfg.bg = mirror.background; prefs.putString("bg", cfg.bg); }
  });
}
void updateLook() {                              // his colour, outfit and background for this frame
  gSkin = skinNamed(cfg.skin); gFest = nullptr; gWorn = false;
  gBg = linked() ? sceneNamed(mirror.bg) : cfg.bg == "live" ? sceneNamed(mirror.bg) : sceneNamed(cfg.bg);
  struct tm now;
  if (getLocalTime(&now, 0)) {                   // a festive day? (overlapping holidays take turns each minute)
    const FestiveEvent *found[4]; int n = 0;
    for (auto &d : FESTIVE_DAYS) if (n < 4 && d.y == now.tm_year + 1900 && d.m == now.tm_mon + 1 && d.d == now.tm_mday) found[n++] = &FESTIVE[d.ev];
    if (n) gFest = found[now.tm_min % n];
  } else if (linked() && !mirror.worn && outfitNamed(mirror.festId) >= 0) gFest = &FESTIVE[outfitNamed(mirror.festId)];
  if (!gFest && outfitNamed(cfg.outfit) >= 0) { gFest = &FESTIVE[outfitNamed(cfg.outfit)]; gWorn = true; }
}

// ---------- files on the watch: stories, poems and what Pip learned in Q20 ----------
bool disk = false;
void saveStory(const String &kind, const String &body) {
  if (!disk) return;
  if (!FFat.exists("/stories")) FFat.mkdir("/stories");
  struct tm t; char name[48];
  if (getLocalTime(&t, 0)) { char d[24]; strftime(d, sizeof(d), "%Y-%m-%d-%H%M%S", &t); snprintf(name, sizeof(name), "/stories/%s-%s.txt", d, kind.c_str()); }
  else snprintf(name, sizeof(name), "/stories/%s-%lu.txt", kind.c_str(), (unsigned long)(esp_random() % 1000000));
  File f = FFat.open(name, FILE_WRITE); if (f) { f.print(body); f.close(); }
}

// ---------- the growl: the same rumble as the desktop, through the watch's ES8311 speaker chip ----------
I2SClass i2s; std::atomic<bool> growling{false}; bool soundOk = false;
bool codec(uint8_t reg, uint8_t v) { Wire.beginTransmission(0x18); Wire.write(reg); Wire.write(v); return Wire.endTransmission() == 0; }
bool soundBegin() {                              // register values from Waveshare's ES8311 example, for 16 kHz with a 4.096 MHz clock
  static bool tried = false; if (tried) return soundOk;
  tried = true; pinMode(46, OUTPUT); digitalWrite(46, LOW);
  i2s.setPins(41, 45, 40, 42, 16);
  if (!i2s.begin(I2S_MODE_STD, 16000, I2S_DATA_BIT_WIDTH_16BIT, I2S_SLOT_MODE_STEREO, I2S_STD_SLOT_BOTH)) return false;
  const uint8_t R[][2] = {{0x00,0x1F},{0x00,0x00},{0x00,0x80},{0x01,0x3F},{0x02,0x00},{0x03,0x10},{0x04,0x10},{0x05,0x00},{0x06,0x03},{0x07,0x00},{0x08,0xFF},
                          {0x09,0x0C},{0x0A,0x0C},{0x0D,0x01},{0x0E,0x02},{0x12,0x00},{0x13,0x10},{0x1C,0x6A},{0x37,0x08},{0x32,0xD0}};
  for (auto &r : R) { if (!codec(r[0], r[1])) return false; if (r[0] == 0) delay(5); }
  return soundOk = true;
}
void growlTask(void *) {
  if (soundBegin()) {
    const int rate = 16000, n = rate * 9 / 10; int16_t *b = (int16_t *)ps_malloc(n * 4);
    if (b) {
      float phase = 0, noise = 0;
      for (int i = 0; i < n; i++) {
        float t = (float)i / rate; phase += (62 + 10 * sinf(2 * PI * 3 * t)) / rate;
        float saw = 2 * (phase - floorf(phase)) - 1; noise = .85f * noise + .15f * ((esp_random() % 20001) / 10000.0f - 1);
        float v = (.7f * saw + .6f * noise) * (.6f + .4f * sinf(2 * PI * 28 * t)) * min(1.0f, t / .12f) * min(1.0f, (.9f - t) / .25f);
        b[i * 2] = b[i * 2 + 1] = (int16_t)(max(-1.0f, min(1.0f, v)) * 24000);
      }
      digitalWrite(46, HIGH); i2s.write((uint8_t *)b, n * 4); vTaskDelay(pdMS_TO_TICKS(60)); digitalWrite(46, LOW);
      free(b);
    }
  }
  growling = false; vTaskDelete(nullptr);
}
void growl(bool force = false) {
  if ((cfg.mute && !force) || growling.exchange(true)) return;
  if (xTaskCreatePinnedToCore(growlTask, "growl", 6144, nullptr, 2, nullptr, 1) != pdPASS) growling = false;
}

// ---------- battery (AXP2101 power chip, only read) ----------
int batteryPct = -1; bool plugged = true, charging = false;
int axp(uint8_t reg) { Wire.beginTransmission(0x34); Wire.write(reg); if (Wire.endTransmission(false) != 0 || Wire.requestFrom(0x34, 1) != 1) return -1; return Wire.read(); }
void pollBattery() {
  static uint32_t next = 0; if (millis() < next) return; next = millis() + 15000;
  int s0 = axp(0x00), s1 = axp(0x01), p = axp(0xA4);
  if (s0 < 0) return;
  plugged = s0 & 0x20; charging = s1 >= 0 && ((s1 >> 5) & 3) == 1; batteryPct = (s0 & 0x08) && p >= 0 && p <= 100 ? p : -1;
}
