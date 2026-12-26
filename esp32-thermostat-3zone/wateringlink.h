// The watering timer, on Pip's screen. Once a minute the thermostat asks the timer for:
//  - its one line of news, with its Pip key (GET /pip-link, X-Pip-Key), as desktop Pip does;
//  - its readings, with its widget key (GET /api/state, X-Widget-Key): air temperature,
//    humidity, pressure and gas, light and UV, each zone's soil moisture, and whether its
//    fan, heater and lights are on.
// Both keys are read only on the timer: they cannot change anything there. An admin enters
// the address and keys on the page; the keys stay on the board and are never sent back.
// Home network addresses only.
#pragma once

String wtAddr = "watering.local", wtKey, wtWkey;   // empty key = that part is off
const int WT_NONE = 0, WT_OK = 1, WT_DENIED = 2, WT_AWAY = 3, WT_PAUSED = 4;
int wtStatus = WT_NONE;
char wtSay[64] = "";
uint32_t wtAt = 0;            // millis() of the last news, 0 = none yet

// The timer's readings. Each value is -1 (or ok false) when the timer has none.
struct WtEnv {
  int status = WT_NONE;
  uint32_t at = 0;            // millis() of the last readings, 0 = none yet
  bool airOk = false;
  float temp = 0, hum = 0, press = 0, gas = -1, uv = -1;
  long lux = -1;
  bool fanOn = false, heatOn = false, lightOn = false;
  int zones = 0;
  char name[4][17];
  int pct[4];
  bool open[4], thirsty[4];
};
WtEnv wtEnv;

bool wtValidAddr(const String &a) {
  if (a.length() < 1 || a.length() > 64) return false;
  for (char c : a) if (!isalnum((unsigned char)c) && c != '.' && c != '-' && c != ':') return false;
  return true;
}
bool wtValidKey(const String &k) {
  if (k.length() < 16 || k.length() > 128) return false;
  for (char c : k) if (!isalnum((unsigned char)c) && c != '_' && c != '-') return false;
  return true;
}
bool homeAddress(IPAddress ip) {
  return ip[0] == 10 || (ip[0] == 192 && ip[1] == 168) || (ip[0] == 172 && ip[1] >= 16 && ip[1] <= 31);
}

// "watering.local", "watering", "192.168.1.50" or with ":port"
bool wtFind(const String &addr, IPAddress &ip, uint16_t &port) {
  String host = addr;
  port = 80;
  int colon = host.indexOf(':');
  if (colon >= 0) { port = host.substring(colon + 1).toInt(); host = host.substring(0, colon); if (!port) return false; }
  if (!ip.fromString(host)) {
    if (host.endsWith(".local")) host = host.substring(0, host.length() - 6);
    if (host.indexOf('.') >= 0) return false;   // only names on the home network
    ip = MDNS.queryHost(host.c_str(), 2000);
  }
  return ip != IPAddress() && homeAddress(ip);
}

void wtSet(int status, const char *say) {
  lockState();
  wtStatus = status;
  strlcpy(wtSay, say, sizeof(wtSay));
  wtAt = millis();
  unlockState();
}

// Plain letters only: the screen's font has no others.
void wtText(const String &body, int at, char *out, size_t size) {
  size_t n = 0;
  for (int i = at; i < (int)body.length() && n < size - 1; i++) {
    char c = body[i];
    if (c == '"') break;
    if (c == '\\' && i + 1 < (int)body.length()) {
      char e = body[++i];
      if (e == 'u') { i += 4; c = '?'; } else c = e == 'n' || e == 't' || e == 'r' ? ' ' : e;
    }
    if ((uint8_t)c < 32 || (uint8_t)c > 126) c = (uint8_t)c >= 0xC0 ? '?' : 0;   // one ? per non-ASCII letter
    if (c) out[n++] = c;
  }
  out[n] = 0;
}

// GET a path with one header. Returns the HTTP code (0 = no answer); body only when 200.
int wtGet(IPAddress ip, uint16_t port, const char *path, const char *header, const String &key, String &body, int most) {
  HTTPClient http;
  http.setTimeout(4000);
  http.setConnectTimeout(4000);
  body = "";
  if (!http.begin(ip.toString(), port, path)) return 0;
  http.addHeader(header, key);
  int code = http.GET();
  if (code == 200 && http.getSize() <= most) body = http.getString();
  http.end();
  if (code == 200 && (int)body.length() > most) body = "";
  body.replace("\": ", "\":");   // JSON may have a space after each colon
  return code;
}

void wtNews(IPAddress ip, uint16_t port, const String &key) {
  String body;
  int code = wtGet(ip, port, "/pip-link", "X-Pip-Key", key, body, 4096);
  if (code == 401 || code == 403) { wtSet(WT_DENIED, ""); return; }
  if (code != 200 || body.indexOf("\"pip\":1") < 0) { wtSet(WT_AWAY, ""); return; }
  if (body.indexOf("\"on\":true") < 0) { wtSet(WT_PAUSED, ""); return; }
  char say[64] = "";
  int at = body.indexOf("\"say\":\"");
  if (at >= 0) wtText(body, at + 7, say, sizeof(say));
  wtSet(WT_OK, say);
}

// A number or true/false after "key": at or after `from`. Missing: the default.
float wtNum(const String &b, const char *key, int from, int to, float none) {
  String k = String("\"") + key + "\":";
  int at = b.indexOf(k, from);
  if (at < 0 || (to >= 0 && at > to)) return none;
  return b.substring(at + k.length(), at + k.length() + 16).toFloat();
}
bool wtBool(const String &b, const char *key, int from, int to) {
  String k = String("\"") + key + "\":true";
  int at = b.indexOf(k, from);
  return at >= 0 && (to < 0 || at < to);
}

void wtReadings(IPAddress ip, uint16_t port, const String &key) {
  String b;
  int code = wtGet(ip, port, "/api/state", "X-Widget-Key", key, b, 20000);
  WtEnv e;
  e.at = millis();
  if (code == 401 || code == 403) e.status = WT_DENIED;
  else if (code != 200 || b.indexOf("\"zones\":[") < 0) e.status = WT_AWAY;
  else {
    e.status = WT_OK;
    e.lux = (long)wtNum(b, "lux", 0, -1, -1);
    e.uv = wtNum(b, "uv", 0, -1, -1);
    int cl = b.indexOf("\"climate\":"), zs = b.indexOf("\"zones\":[");
    if (cl >= 0) {
      e.airOk = wtBool(b, "ok", cl, zs);
      e.temp = wtNum(b, "temp", cl, zs, 0);
      e.hum = wtNum(b, "hum", cl, zs, 0);
      e.press = wtNum(b, "press", cl, zs, 0);
      e.gas = wtNum(b, "gas", cl, zs, -1);
      e.fanOn = wtBool(b, "fanOn", cl, zs);
      e.heatOn = wtBool(b, "heatOn", cl, zs);
      e.lightOn = wtBool(b, "lightOn", cl, zs);
    }
    int at = zs;
    while (e.zones < 4) {
      at = b.indexOf("{\"name\":\"", at);
      if (at < 0) break;
      int next = b.indexOf("{\"name\":\"", at + 9);
      int z = e.zones++;
      wtText(b, at + 9, e.name[z], sizeof(e.name[z]));
      e.pct[z] = (int)wtNum(b, "pct", at, next, -1);
      e.open[z] = wtBool(b, "open", at, next);
      e.thirsty[z] = wtBool(b, "thirsty", at, next);
      at += 9;
    }
  }
  if (e.status != WT_OK) {   // keep the last readings, with the new status
    lockState();
    wtEnv.status = e.status;
    unlockState();
    return;
  }
  lockState();
  wtEnv = e;
  unlockState();
}

void wtCheck() {
  lockState();
  String addr = wtAddr, key = wtKey, wkey = wtWkey;
  unlockState();
  if (!key.length() && !wkey.length()) return;
  IPAddress ip;
  uint16_t port;
  if (WiFi.status() != WL_CONNECTED || !wtFind(addr, ip, port)) {
    if (key.length()) wtSet(WT_AWAY, "");
    lockState();
    if (wkey.length()) wtEnv.status = WT_AWAY;
    unlockState();
    return;
  }
  if (key.length()) wtNews(ip, port, key);
  if (wkey.length()) wtReadings(ip, port, wkey);
}

void wtTask(void *) {
  for (;;) {
    wtCheck();
    vTaskDelay(pdMS_TO_TICKS(60000));
  }
}

void startWateringLink() {
  wtAddr = prefs.getString("wtaddr", "watering.local");
  wtKey = prefs.getString("wtkey", "");
  wtWkey = prefs.getString("wtwkey", "");
  if (!wtValidAddr(wtAddr)) wtAddr = "watering.local";
  if (!wtValidKey(wtKey)) wtKey = "";
  if (!wtValidKey(wtWkey)) wtWkey = "";
  xTaskCreate(wtTask, "watering", 8192, nullptr, 1, nullptr);
}

void sendWateringLink() {
  static const char *ST[] = {"waiting", "ok", "denied", "away", "paused"};
  lockState();
  String out = "{\"addr\":\"" + wtAddr + "\",\"keySet\":" + (wtKey.length() ? "true" : "false") +
               ",\"status\":\"" + (wtKey.length() ? ST[wtStatus] : "off") + "\",\"age\":" + (wtAt ? String((millis() - wtAt) / 1000) : String(-1)) +
               ",\"wkeySet\":" + (wtWkey.length() ? "true" : "false") + ",\"readings\":\"" + (wtWkey.length() ? ST[wtEnv.status] : "off") + "\"}";
  unlockState();
  server.sendHeader("Cache-Control", "no-store");
  server.send(200, "application/json", out);
}

// Admins. GET: the settings (never the keys). POST addr, key and wkey; an empty key keeps
// the one saved, clear=1 removes both.
void handleWateringLink() {
  if (!authorized(true)) return;
  if (server.method() == HTTP_GET) { sendWateringLink(); return; }
  if (!fromPage()) return;
  String addr = server.arg("addr"), key = server.arg("key"), wkey = server.arg("wkey");
  addr.trim();
  key.trim();
  wkey.trim();
  bool clear = server.arg("clear") == "1";
  if (!clear && !wtValidAddr(addr)) { server.send(400, "text/plain", "Use a name like watering.local or a number address"); return; }
  if (!clear && key.length() && !wtValidKey(key)) { server.send(400, "text/plain", "That doesn't look like a Pip key"); return; }
  if (!clear && wkey.length() && !wtValidKey(wkey)) { server.send(400, "text/plain", "That doesn't look like a widget key"); return; }
  lockState();
  bool ok = true;
  if (clear) {
    wtKey = wtWkey = "";
    ok = (!prefs.isKey("wtkey") || prefs.remove("wtkey")) & (!prefs.isKey("wtwkey") || prefs.remove("wtwkey"));
    wtStatus = WT_NONE; wtSay[0] = 0; wtAt = 0;
    wtEnv = WtEnv();
  } else {
    ok = prefs.putString("wtaddr", addr) == addr.length();
    if (ok) wtAddr = addr;
    if (ok && key.length()) { ok = prefs.putString("wtkey", key) == key.length(); if (ok) { wtKey = key; wtStatus = WT_NONE; wtAt = 0; } }
    if (ok && wkey.length()) { ok = prefs.putString("wtwkey", wkey) == wkey.length(); if (ok) { wtWkey = wkey; wtEnv = WtEnv(); } }
  }
  unlockState();
  if (!ok) { server.send(500, "text/plain", "Could not be saved"); return; }
  sendWateringLink();
}
