// Home hub on its own ESP32-S3: serves the smart home page and passes its requests to the
// thermostat and the watering timer. Nothing is wired to this board, only USB power.
//
// - People sign in with their thermostat account. Passwords are passed on, never stored here.
// - Only the requests listed in setupPages() get through.
// - Home network only. Do not port-forward it.
#include <WiFi.h>
#include <WebServer.h>
#include <HTTPClient.h>
#include <Preferences.h>
#include "names.h"
#include "web_files.h"

// Drops a connection that has sent nothing for a while, so a browser's spare connections
// do not hold up everyone else (the same fix as on the thermostat).
class QuickServer : public WebServer {
public:
  using WebServer::WebServer;
  void dropIdle(uint32_t ms) {
    if (_currentStatus == HC_WAIT_READ && _currentClient.connected() && !_currentClient.available() &&
        millis() - _statusChange > ms)
      _statusChange = millis() - HTTP_MAX_DATA_WAIT - 1;
  }
};

QuickServer server(80);
Preferences prefs;
String homeName, homePass, setupPass;
bool hotspot = false;
uint32_t restartAt = 0;

struct Board {
  const char *name, *cookie, *header;
  IPAddress ip;
  uint32_t missedAt;
  bool missed;
};
Board thermostat = {"thermostat.local", "sid", "X-Thermostat", IPAddress(), 0, false};
Board watering = {"watering.local", "wt", "X-Watering", IPAddress(), 0, false};

struct Reply { int code; String type, text, cookie; };

// ---------- answers ----------
void safeHeaders() {
  server.sendHeader("Cache-Control", "no-store");
  server.sendHeader("X-Content-Type-Options", "nosniff");
  server.sendHeader("X-Frame-Options", "DENY");
  server.sendHeader("Referrer-Policy", "no-referrer");
  server.sendHeader("Content-Security-Policy", "default-src 'self'; style-src 'self' 'unsafe-inline'; img-src 'self' data:; frame-ancestors 'none'");
}
void say(int code, const String &text, const char *type = "text/plain") { safeHeaders(); server.send(code, type, text); }

// A web site can point its own name at this board. Only its own names and number address count.
bool goodHost() {
  String h = server.hostHeader();
  h.toLowerCase();
  if (h.endsWith(":80")) h.remove(h.length() - 3);
  if (h.endsWith(".")) h.remove(h.length() - 1);
  bool ok = h == WiFi.localIP().toString() || (hotspot && h == WiFi.softAPIP().toString());
  for (const char *n : MY_NAMES) ok |= h == n;
  if (!ok) say(403, "Open this page at http://hub.local/ or its number address");
  return ok;
}
bool fromHotspot() { return hotspot && server.client().localIP() == WiFi.softAPIP(); }
bool mayPost() {   // other web sites cannot add this header, so they cannot send commands
  if (!goodHost()) return false;
  if (server.header("X-Home") == "1") return true;
  say(403, "Forbidden");
  return false;
}

// ---------- the boards ----------
String cookieFor(const Board &b) {   // "sid=..." from the browser, if it looks right
  String all = server.header("Cookie"), key = String(b.cookie) + "=";
  for (int at = all.indexOf(key); at >= 0; at = all.indexOf(key, at + 1)) {
    if (at > 0 && all[at - 1] != ' ' && all[at - 1] != ';') continue;
    String v = all.substring(at + key.length(), at + key.length() + 32);
    bool ok = v.length() == 32;
    for (char c : v) ok &= isxdigit((unsigned char)c) != 0;
    if (ok) return key + v;
  }
  return "";
}

Reply ask(Board &b, bool post, const char *path, const String &body = "") {
  Reply r = {502, "text/plain", "offline", ""};
  if (WiFi.status() != WL_CONNECTED) return r;
  if (!(uint32_t)b.ip) {
    if (b.missed && millis() - b.missedAt < 15000) return r;
    b.ip = findName(b.name);
    b.missed = !(uint32_t)b.ip;
    b.missedAt = millis();
    if (b.missed) return r;
  }
  WiFiClient client;
  HTTPClient http;
  http.setReuse(false);
  http.setConnectTimeout(2500);
  http.setTimeout(8000);
  if (!http.begin(client, "http://" + b.ip.toString() + path)) return r;
  const char *keep[] = {"Set-Cookie", "Content-Type"};
  http.collectHeaders(keep, 2);
  http.addHeader(b.header, "1");
  String c = cookieFor(b);
  if (c.length()) http.addHeader("Cookie", c);
  if (post) http.addHeader("Content-Type", "application/x-www-form-urlencoded");
  int code = post ? http.POST(body) : http.GET();
  if (code > 0) {
    r.code = code;
    r.text = http.getString();
    r.cookie = http.header("Set-Cookie");
    if (http.header("Content-Type").length()) r.type = http.header("Content-Type");
  } else {   // look it up again next time, after a pause
    b.ip = IPAddress();
    b.missed = true;
    b.missedAt = millis();
  }
  http.end();
  return r;
}

String encoded(const String &s) {
  String out;
  char h[4];
  for (unsigned char c : s) {
    if (isalnum(c) || c == '-' || c == '_' || c == '.') out += (char)c;
    else { snprintf(h, sizeof h, "%%%02X", c); out += h; }
  }
  return out;
}

void answer(const Reply &r) {
  if (r.cookie.length()) server.sendHeader("Set-Cookie", r.cookie);
  say(r.code, r.text, r.type.c_str());
}
void passGet(Board &b, const char *path) { if (goodHost()) answer(ask(b, false, path)); }

// Passes on only the named fields.
void passPost(Board &b, const char *path, std::initializer_list<const char *> fields) {
  if (!mayPost()) return;
  String body;
  for (const char *f : fields) {
    if (!server.hasArg(f)) continue;
    if (server.arg(f).length() > 128) { say(400, "Too long"); return; }
    if (body.length()) body += '&';
    body += String(f) + "=" + encoded(server.arg(f));
  }
  answer(ask(b, true, path, body));
}

// ---------- each person's layout ----------
// Kept by thermostat name. The thermostat says who is asking, so nobody can read or
// change someone else's.
bool idList(const String &s, int &at) {   // ["stove","fan"]
  if (s[at++] != '[') return false;
  if (s[at] == ']') { at++; return true; }
  for (int n = 0; n < 41; n++) {
    if (s[at++] != '"') return false;
    int start = at;
    while (islower((unsigned char)s[at]) || isdigit((unsigned char)s[at])) at++;
    if (at == start || at - start > 12 || s[at++] != '"') return false;
    if (s[at] == ']') { at++; return true; }
    if (s[at++] != ',') return false;
  }
  return false;
}
bool goodLayout(const String &s) {
  const char *a = "{\"order\":", *b = ",\"hidden\":";
  if (s.length() > 1500 || !s.startsWith(a)) return false;
  int at = strlen(a);
  if (!idList(s, at) || !s.substring(at).startsWith(b)) return false;
  at += strlen(b);
  return idList(s, at) && s.substring(at) == "}";
}
void handleLayout(bool save) {
  if (save ? !mayPost() : !goodHost()) return;
  String body = save ? server.arg("plain") : String();
  if (save && !goodLayout(body)) { say(400, "That layout is not valid"); return; }
  Reply r = ask(thermostat, false, "/api/status");
  if (r.code != 200) { say(r.code, r.text); return; }
  const char *mark = "\"me\":{\"name\":\"";
  int at = r.text.lastIndexOf(mark);
  String name = at < 0 ? String() : r.text.substring(at + strlen(mark), r.text.indexOf('"', at + strlen(mark)));
  if (!name.length()) { say(403, "The thermostat did not say who you are"); return; }
  name.toLowerCase();
  uint64_t h = 14695981039346656037ULL;   // storage names are limited to 15 letters
  for (unsigned char c : name) h = (h ^ c) * 1099511628211ULL;
  char key[16];
  snprintf(key, sizeof key, "u%014llx", (unsigned long long)(h & 0xFFFFFFFFFFFFFFULL));
  if (save && prefs.getString(key, "") != body && prefs.putString(key, body) != body.length()) { say(500, "Could not save"); return; }
  say(200, prefs.getString(key, "null"), "application/json");
}

// ---------- Wi-Fi setup, only from the hub's own hotspot ----------
const char SETUP_PAGE[] PROGMEM = R"HTML(<!DOCTYPE html><html lang="en"><meta charset="utf-8"><meta name="viewport" content="width=device-width">
<title>Home hub setup</title><link rel="stylesheet" href="/style.css"><main class="w"><h1>Home hub setup</h1>
<form method="post" action="/setup"><label>Home Wi-Fi name (2.4 GHz)<input name="name" maxlength="32" required></label>
<label>Wi-Fi password<input name="pass" type="password" maxlength="63"></label><button class="go">Save and connect</button></form></main></html>)HTML";

void handleSetup() {
  if (!goodHost()) return;
  if (!fromHotspot()) { say(403, "Wi-Fi can only be changed from the hub's own hotspot"); return; }
  String name = server.arg("name"), pass = server.arg("pass");
  if (!name.length() || name.length() > 32 || pass.length() > 63 || (pass.length() && pass.length() < 8)) { say(400, "Check the name and password length"); return; }
  if (prefs.putString("ssid", name) != name.length()) { say(500, "Could not save"); return; }
  if (pass.length()) prefs.putString("pass", pass); else prefs.remove("pass");
  say(200, "Saved. The hub is restarting. Go back to your home Wi-Fi and open http://hub.local/");
  restartAt = millis() + 1500;
}

void setupPages() {
  static const char *headers[] = {"X-Home", "Cookie"};
  server.collectHeaders(headers, 2);
  server.on("/", HTTP_GET, [] { if (!goodHost()) return; safeHeaders(); server.send_P(200, "text/html; charset=utf-8", fromHotspot() ? SETUP_PAGE : INDEX_HTML); });
  server.on("/app.js", HTTP_GET, [] { safeHeaders(); server.send_P(200, "text/javascript; charset=utf-8", APP_JS); });
  server.on("/pip.js", HTTP_GET, [] { safeHeaders(); server.send_P(200, "text/javascript; charset=utf-8", PIP_JS); });
  server.on("/style.css", HTTP_GET, [] { safeHeaders(); server.send_P(200, "text/css; charset=utf-8", STYLE_CSS); });
  server.on("/manifest.json", HTTP_GET, [] { safeHeaders(); server.send_P(200, "application/manifest+json", MANIFEST_JSON); });
  server.on("/pip-festive.json", HTTP_GET, [] { safeHeaders(); server.send_P(200, "application/json; charset=utf-8", FESTIVE_JSON); });
  server.on("/setup", HTTP_POST, handleSetup);

  server.on("/thermostat/status", HTTP_GET, [] { passGet(thermostat, "/api/status"); });
  server.on("/thermostat/users", HTTP_GET, [] { passGet(thermostat, "/api/users"); });   // it only answers admins
  server.on("/thermostat/runtime", HTTP_GET, [] { passGet(thermostat, "/api/runtime"); });
  server.on("/thermostat/login", HTTP_POST, [] { passPost(thermostat, "/login", {"name", "pass"}); });
  server.on("/thermostat/logout", HTTP_POST, [] { passPost(thermostat, "/logout", {}); });
  server.on("/thermostat/settings", HTTP_POST, [] {
    String k = server.arg("k");
    if (k != "mode" && k != "heat" && k != "cool") { say(400, "Not allowed from this page"); return; }
    passPost(thermostat, "/api/settings", {"z", "k", "v"});
  });
  server.on("/watering/state", HTTP_GET, [] { passGet(watering, "/api/state"); });
  server.on("/watering/login", HTTP_POST, [] { passPost(watering, "/api/login", {"password"}); });
  server.on("/watering/run", HTTP_POST, [] { passPost(watering, "/api/run", {"id", "minutes"}); });
  server.on("/watering/pause", HTTP_POST, [] { passPost(watering, "/api/pause", {"on"}); });
  server.on("/watering/climate", HTTP_POST, [] {
    passPost(watering, "/api/climate", {"fanMode", "fanTemp10", "fanHum", "heatMode", "heatTemp10", "lightMode", "lightStart", "lightEnd", "lightOff", "lightBack"});
  });
  server.on("/watering/forget", HTTP_POST, [] {   // the timer's own sign-out signs out every device
    if (!mayPost()) return;
    server.sendHeader("Set-Cookie", "wt=; Path=/; Max-Age=0; HttpOnly; SameSite=Strict");
    say(200, "ok");
  });
  server.on("/me/layout", HTTP_GET, [] { handleLayout(false); });
  server.on("/me/layout", HTTP_POST, [] { handleLayout(true); });
  server.onNotFound([] { say(404, "not found"); });
  server.begin();
}

// ---------- Wi-Fi ----------
void joinHome() { WiFi.begin(homeName.c_str(), homePass.length() ? homePass.c_str() : nullptr); }

void updateWifi() {
  static bool wasUp = false;
  static uint32_t lostAt = 0, lastTry = 0, lastHello = 0;
  bool up = homeName.length() && WiFi.status() == WL_CONNECTED;
  uint32_t now = millis();
  if (up && !wasUp) {
    if (hotspot) { WiFi.softAPdisconnect(true); WiFi.mode(WIFI_STA); hotspot = false; }
    namesStart();
    lastHello = now;
    Serial.printf("Home hub: http://hub.local/ or http://%s/\n", WiFi.localIP().toString().c_str());
  }
  if (!up && wasUp) { lostAt = now; thermostat.ip = watering.ip = IPAddress(); }
  wasUp = up;
  if (up) {
    if (now - lastHello > 600000) { lastHello = now; namesStart(); }   // rejoin the group now and then
    return;
  }
  if (!hotspot && (!homeName.length() || now - lostAt > 30000)) {
    WiFi.mode(homeName.length() ? WIFI_AP_STA : WIFI_AP);
    hotspot = WiFi.softAP("HomeHub", setupPass.c_str());
    if (hotspot) Serial.printf("Join Wi-Fi \"HomeHub\", password %s, then open http://192.168.4.1/\n", setupPass.c_str());
    else delay(1000);
  }
  // Trying again disturbs the hotspot, so wait while someone is on it.
  if (homeName.length() && now - lastTry > 60000 && (!hotspot || WiFi.softAPgetStationNum() == 0)) {
    lastTry = now;
    WiFi.disconnect();
    delay(200);
    joinHome();
  }
}

void checkSerial() {   // type  reset wifi  over USB to set up again. Layouts are kept.
  static String line;
  while (Serial.available()) {
    char c = Serial.read();
    if (c != '\n' && c != '\r') { if (line.length() < 32) line += c; continue; }
    if (line == "reset wifi") { prefs.remove("ssid"); prefs.remove("pass"); Serial.println("Wi-Fi forgotten, restarting"); restartAt = millis() + 500; }
    line = "";
  }
}

void setup() {
  Serial.begin(115200);
  prefs.begin("homehub", false);
  homeName = prefs.getString("ssid", "");
  homePass = prefs.getString("pass", "");
  WiFi.persistent(false);
  WiFi.setHostname("hub");
  WiFi.mode(homeName.length() ? WIFI_STA : WIFI_AP);
  WiFi.setAutoReconnect(false);
  WiFi.setSleep(false);   // power saving makes some routers drop the name lookups
  setupPass = prefs.getString("setup", "");
  if (setupPass.length() != 12) {   // the radio is on here, so esp_random() is properly random
    const char chars[] = "abcdefghjkmnpqrstuvwxyz23456789";
    setupPass = "";
    for (int i = 0; i < 12; i++) setupPass += chars[esp_random() % (sizeof chars - 1)];
    prefs.putString("setup", setupPass);
  }
  if (homeName.length()) joinHome();
  setupPages();
}

void loop() {
  updateWifi();
  if (WiFi.status() == WL_CONNECTED) namesPoll();
  server.dropIdle(500);
  server.handleClient();
  checkSerial();
  static uint32_t lastNote = 0;
  if (hotspot && millis() - lastNote > 10000) {   // repeated, so it shows whenever Serial Monitor is opened
    lastNote = millis();
    Serial.printf("Setup: join Wi-Fi \"HomeHub\", password %s, then open http://192.168.4.1/\n", setupPass.c_str());
  }
  if (restartAt && (int32_t)(millis() - restartAt) >= 0) ESP.restart();
  delay(2);
}
