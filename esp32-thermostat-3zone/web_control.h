#pragma once
// Included at the end of the sketch's globals and control functions.
#include <WiFi.h>
#include <WebServer.h>
#include <ESPmDNS.h>
void handleWateringLink();   // in wateringlink.h
void screenTest(bool restart);   // in the .ino
#include <SHA2Builder.h>
#include <Update.h>
#include "wifi_config.h"
#include "web_page.h"

// The web server serves one connection at a time. Browsers open spare connections and
// often send nothing on them, and the library waits 5 s on each one, which locks
// everyone else out. This drops a connection that has sent nothing for half a second.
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
String webPassword;  // random per device: the setup network's password

bool sameText(const String &a, const String &b) {
  if (a.length() == 0 || a.length() != b.length()) return false;
  uint8_t diff = 0;
  for (size_t i = 0; i < a.length(); i++) diff |= a[i] ^ b[i];
  return diff == 0;
}

// ---- Users. Each has a name, a role and a password. No password = they choose one
// the first time they sign in. Passwords are stored salted and hashed, never as text.
const int MAX_USERS = 8, MAX_SESSIONS = 12;
const char *const FIRST_USERS[] = {"Dad", "Mom", "Kid1", "Kid2"};
const bool FIRST_ADMIN[] = {true, true, false, false};
const uint32_t SESSION_IDLE_MS = 30UL * 24 * 3600 * 1000;  // signed out after 30 days unused

struct User { String name, salt, hash; bool admin; uint16_t bday; };  // hash "" = no password yet; bday = month * 100 + day, 0 = none
#if __has_include("family.h")
#include "family.h"   // the family's birthdays, kept out of the exported zip
#endif
User users[MAX_USERS];
int userCount = 0;

struct Session { char token[33]; int user; uint32_t used; bool mustSet; };
Session sessions[MAX_SESSIONS];  // in memory: a restart signs everyone out
int currentUser = -1, currentSession = -1;  // for the request being handled

uint32_t loginBlockedUntil = 0;
int loginFails = 0;

String randomHex(int bytes) {
  String s;
  char b[9];
  for (int i = 0; i < bytes; i += 4) { snprintf(b, sizeof(b), "%08lx", (unsigned long)esp_random()); s += b; }
  return s.substring(0, bytes * 2);
}

String hashPassword(const String &salt, const String &pass) {
  uint8_t h[32];
  String start = salt + ":" + pass;
  SHA256Builder sha;
  sha.begin();
  sha.add((const uint8_t *)start.c_str(), start.length());
  sha.calculate();
  sha.getBytes(h);
  for (int i = 0; i < 2000; i++) {  // slows down guessing
    sha.begin();
    sha.add(h, 32);
    sha.calculate();
    sha.getBytes(h);
  }
  String out;
  char b[3];
  for (uint8_t v : h) { snprintf(b, sizeof(b), "%02x", v); out += b; }
  return out;
}

bool validName(const String &n) {
  if (n.length() < 1 || n.length() > 16) return false;
  for (char c : n) if (!isalnum((unsigned char)c) && c != ' ' && c != '-' && c != '_' && c != '.') return false;
  return n[0] != ' ' && n[n.length() - 1] != ' ';
}
bool validPassword(const String &p) { return p.length() >= 8 && p.length() <= 64; }

int findUser(const String &name) {
  for (int i = 0; i < userCount; i++) if (users[i].name.equalsIgnoreCase(name)) return i;
  return -1;
}

void setPassword(User &u, const String &pass) {
  if (pass.length() == 0) { u.salt = ""; u.hash = ""; return; }
  u.salt = randomHex(8);
  u.hash = hashPassword(u.salt, pass);
}

// Call with the state locked (prefs is shared).
bool saveUsers() {
  bool ok = prefs.putUChar("nusers", userCount) == 1;
  for (int i = 0; i < MAX_USERS; i++) {
    String k = String(i);
    if (i < userCount) {
      ok &= prefs.putString(("un" + k).c_str(), users[i].name) == users[i].name.length();
      prefs.putString(("us" + k).c_str(), users[i].salt);
      prefs.putString(("uh" + k).c_str(), users[i].hash);
      ok &= prefs.putBool(("ua" + k).c_str(), users[i].admin) == 1;
      prefs.putUShort(("ub" + k).c_str(), users[i].bday);
    } else {
      for (const char *p : {"un", "us", "uh", "ua", "ub"})
        if (prefs.isKey((p + k).c_str())) prefs.remove((p + k).c_str());
    }
  }
  return ok;
}

uint16_t familyBirthday(const String &name) {
#if __has_include("family.h")
  for (const FamilyBirthday &f : FAMILY_BIRTHDAYS) if (name.equalsIgnoreCase(f.name)) return f.mmdd;
#endif
  return 0;
}

// "MM-DD" or "" (none) -> month * 100 + day, 0 for none, or -1 if it is not a real date
int parseBirthday(String s) {
  s.trim();
  if (!s.length()) return 0;
  if (s.length() != 5 || s[2] != '-' || !isdigit(s[0]) || !isdigit(s[1]) || !isdigit(s[3]) || !isdigit(s[4])) return -1;
  int m = s.substring(0, 2).toInt(), d = s.substring(3).toInt();
  static const uint8_t DAYS[] = {31, 29, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};
  if (m < 1 || m > 12 || d < 1 || d > DAYS[m - 1]) return -1;
  return m * 100 + d;
}
String birthdayText(uint16_t b) {
  if (!b) return "";
  char s[6];
  snprintf(s, sizeof(s), "%02d-%02d", b / 100, b % 100);
  return s;
}

void firstUsers() {
  userCount = 0;
  for (int i = 0; i < 4; i++) users[userCount++] = {FIRST_USERS[i], "", "", FIRST_ADMIN[i], familyBirthday(FIRST_USERS[i])};
}

// Call with the state locked.
void loadUsers() {
  userCount = min((int)prefs.getUChar("nusers", 0), MAX_USERS);
  for (int i = 0; i < userCount; i++) {
    String k = String(i);
    users[i].name = prefs.getString(("un" + k).c_str(), "");
    users[i].salt = prefs.getString(("us" + k).c_str(), "");
    users[i].hash = prefs.getString(("uh" + k).c_str(), "");
    users[i].admin = prefs.getBool(("ua" + k).c_str(), false);
    String bk = "ub" + k;   // none saved yet: the family default, if any
    users[i].bday = prefs.isKey(bk.c_str()) ? prefs.getUShort(bk.c_str(), 0) : familyBirthday(users[i].name);
  }
  bool anyAdmin = false;
  for (int i = 0; i < userCount; i++) anyAdmin |= users[i].admin;
  if (!userCount || !anyAdmin) { firstUsers(); saveUsers(); }
}

void dropSessions(int user, int keep = -1) {
  for (int i = 0; i < MAX_SESSIONS; i++)
    if (i != keep && sessions[i].token[0] && sessions[i].user == user) sessions[i].token[0] = 0;
}

// Finds the session in the request's cookie. Sets currentUser and currentSession.
void findSession() {
  currentUser = currentSession = -1;
  String c = server.header("Cookie");
  for (int at = c.indexOf("sid="); at >= 0; at = c.indexOf("sid=", at + 1)) {
    if (at > 0 && c[at - 1] != ' ' && c[at - 1] != ';') continue;
    String t = c.substring(at + 4, at + 36);
    for (int i = 0; i < MAX_SESSIONS; i++) {
      Session &s = sessions[i];
      if (!s.token[0] || !sameText(t, s.token)) continue;
      if (millis() - s.used > SESSION_IDLE_MS) { s.token[0] = 0; return; }
      s.used = millis();
      currentUser = s.user;
      currentSession = i;
      return;
    }
  }
}

// For every request except signing in. Sends the refusal itself.
bool authorized(bool needAdmin = false) {
  findSession();
  if (currentUser < 0) { server.send(401, "text/plain", "Please sign in again"); return false; }
  if (sessions[currentSession].mustSet) { server.send(403, "text/plain", "Choose your password first"); return false; }
  if (needAdmin && !users[currentUser].admin) { server.send(403, "text/plain", "Only Mom or Dad (an admin) can change that"); return false; }
  return true;
}

// Commands must come from this page: other websites can't add this header.
bool fromPage() {
  if (server.header("X-Thermostat") == "1") return true;
  server.send(403, "text/plain", "Forbidden");
  return false;
}

void handleLogin() {
  if (!fromPage()) return;
  if ((int32_t)(loginBlockedUntil - millis()) > 0) { server.send(429, "text/plain", "Too many tries. Wait a minute."); return; }
  String name = server.arg("name"), pass = server.arg("pass");
  name.trim();
  int u = findUser(name);
  bool noPassword = u >= 0 && users[u].hash.length() == 0;
  String tried = hashPassword(u >= 0 ? users[u].salt : String("x"), pass);  // same time either way
  bool ok = noPassword || (u >= 0 && sameText(tried, users[u].hash));
  if (!ok) {
    if (++loginFails >= 5) { loginFails = 0; loginBlockedUntil = millis() + 60000; }
    server.send(401, "text/plain", "Wrong name or password");
    return;
  }
  loginFails = 0;
  int slot = 0;  // a free slot, or the one unused longest
  for (int i = 0; i < MAX_SESSIONS; i++) {
    if (!sessions[i].token[0]) { slot = i; break; }
    if (millis() - sessions[i].used > millis() - sessions[slot].used) slot = i;
  }
  Session &s = sessions[slot];
  strlcpy(s.token, randomHex(16).c_str(), sizeof(s.token));
  s.user = u;
  s.used = millis();
  s.mustSet = noPassword;
  server.sendHeader("Set-Cookie", String("sid=") + s.token + "; Path=/; HttpOnly; SameSite=Strict; Max-Age=2592000");
  server.sendHeader("Cache-Control", "no-store");
  server.send(200, "application/json", noPassword ? "{\"setPassword\":true}" : "{}");
}

void handleLogout() {
  if (!fromPage()) return;
  findSession();
  if (currentSession >= 0) sessions[currentSession].token[0] = 0;
  server.sendHeader("Set-Cookie", "sid=; Path=/; HttpOnly; SameSite=Strict; Max-Age=0");
  server.send(200, "application/json", "{}");
}

// Your own password. The current one is needed, unless you are choosing your first.
void handleMyPassword() {
  if (!fromPage()) return;
  findSession();
  if (currentUser < 0) { server.send(401, "text/plain", "Please sign in again"); return; }
  User &u = users[currentUser];
  String old = server.arg("old"), pass = server.arg("pass");
  bool first = sessions[currentSession].mustSet || u.hash.length() == 0;
  if (!first && !sameText(hashPassword(u.salt, old), u.hash)) { server.send(403, "text/plain", "Your current password is wrong"); return; }
  if (!validPassword(pass)) { server.send(400, "text/plain", "Use 8 to 64 characters"); return; }
  User saved = u;
  setPassword(u, pass);
  lockState();
  bool ok = saveUsers();
  unlockState();
  if (!ok) { u = saved; server.send(500, "text/plain", "Could not be saved"); return; }
  sessions[currentSession].mustSet = false;
  dropSessions(currentUser, currentSession);  // signs this person out everywhere else
  server.send(200, "application/json", "{}");
}

// Your own birthday, for anyone signed in.
void handleMyBirthday() {
  if (!fromPage() || !authorized()) return;
  int b = parseBirthday(server.arg("v"));
  if (b < 0) { server.send(400, "text/plain", "Use month and day, like 03-18"); return; }
  uint16_t before = users[currentUser].bday;
  users[currentUser].bday = b;
  lockState();
  bool ok = saveUsers();
  unlockState();
  if (!ok) { users[currentUser].bday = before; server.send(500, "text/plain", "Could not be saved"); return; }
  server.send(200, "application/json", "{\"birthday\":\"" + birthdayText(b) + "\"}");
}

void sendUsers() {
  String out = "{\"users\":[";
  for (int i = 0; i < userCount; i++) {
    if (i) out += ",";
    out += "{\"name\":\"" + users[i].name + "\",\"admin\":" + (users[i].admin ? "true" : "false") +
           ",\"hasPassword\":" + (users[i].hash.length() ? "true" : "false") + ",\"me\":" + (i == currentUser ? "true" : "false") + ",\"birthday\":\"" + birthdayText(users[i].bday) + "\"}";
  }
  server.send(200, "application/json", out + "]}");
}

// Admins: add, remove, make admin or not, or clear a password (they choose a new one).
void handleUsers() {
  if (!authorized(true)) return;
  if (server.method() == HTTP_GET) { sendUsers(); return; }
  if (!fromPage()) return;
  String action = server.arg("action"), name = server.arg("name");
  name.trim();
  int u = findUser(name);
  int admins = 0;
  for (int i = 0; i < userCount; i++) admins += users[i].admin;
  const char *error = nullptr;
  User before[MAX_USERS];
  for (int i = 0; i < userCount; i++) before[i] = users[i];
  int countBefore = userCount;
  if (action == "add") {
    if (!validName(name)) error = "Names are 1 to 16 letters or numbers";
    else if (u >= 0) error = "That name is already used";
    else if (userCount >= MAX_USERS) error = "Users are full (8)";
    else users[userCount++] = {name, "", "", server.arg("admin") == "1", familyBirthday(name)};
  } else if (u < 0) error = "No such user";
  else if (action == "remove") {
    if (u == currentUser) error = "You can't remove yourself";
    else if (users[u].admin && admins <= 1) error = "Keep at least one admin";
    else {
      dropSessions(u);
      for (int i = u; i < userCount - 1; i++) users[i] = users[i + 1];
      userCount--;
      for (Session &s : sessions) if (s.token[0] && s.user > u) s.user--;
    }
  } else if (action == "admin") {
    bool on = server.arg("on") == "1";
    if (!on && users[u].admin && admins <= 1) error = "Keep at least one admin";
    else users[u].admin = on;
  } else if (action == "birthday") {
    int b = parseBirthday(server.arg("v"));
    if (b < 0) error = "Use month and day, like 03-18";
    else users[u].bday = b;
  } else if (action == "reset") {
    setPassword(users[u], "");
    dropSessions(u);
  } else error = "Unknown action";
  if (!error) {
    lockState();
    bool ok = saveUsers();
    unlockState();
    if (!ok) {
      for (int i = 0; i < countBefore; i++) users[i] = before[i];
      userCount = countBefore;
      error = "Could not be saved";
    }
  }
  if (error) server.send(400, "text/plain", error);
  else sendUsers();
}

// Typing "reset logins" over USB puts the users back to Dad, Mom, Kid1 and Kid2,
// all without passwords. Needs the USB cable, so only someone at the board can do it.
void checkSerialReset() {
  static String line;
  while (Serial.available()) {
    char c = Serial.read();
    if (c != '\n' && c != '\r') { if (line.length() < 32) line += c; continue; }
    if (line == "reset logins") {
      firstUsers();
      lockState();
      saveUsers();
      unlockState();
      for (Session &s : sessions) s.token[0] = 0;
      Serial.println("Logins reset: Dad, Mom, Kid1 and Kid2 choose a password when they sign in");
    }
    if (line == "lcd" || line == "lcd2") { Serial.println("Screen test"); lockState(); screenTest(line == "lcd"); unlockState(); Serial.println("Screen test done"); }
    if (line == "runtime") {  // the run-time counters and rates, for checking
      lockState();
      Serial.printf("Runtime: clock %s, today %lu\n", clockSet() ? "set" : "NOT set", (unsigned long)rt.today);
      for (int c = 0; c < RT_CH; c++)
        Serial.printf("  %-24s on=%d today=%lus total=%lus run=%lus pending=%lus\n", RT_NAMES[c], rtChannelOn(c),
                      (unsigned long)rt.days[0].sec[c], (unsigned long)rt.total[c], (unsigned long)runSecs[c], (unsigned long)rtPending[c]);
      Serial.print("  rates:");
      for (int i = 0; i < RATE_COUNT; i++) Serial.printf(" %s=%g", RATE_KEYS[i], rates[i]);
      Serial.printf("\n  stove: enabled=%d mode=%d call=%d fault=%d\n", zones[STOVE].enabled, zones[STOVE].mode, zones[STOVE].call, zones[STOVE].fault);
      unlockState();
    }
    line = "";
  }
}

void sendStatus() {
  String out = "{\"zones\":[";
  char part[480];
  lockState();
  for (int i = 0; i < ZONE_COUNT; i++) {
    Zone &z = zones[i];
    snprintf(part, sizeof(part),
             "%s{\"name\":\"%s\",\"type\":%d,\"enabled\":%s,\"temp\":%.2f,\"fault\":%s,\"mode\":%d,"
             "\"fanMode\":%d,\"call\":%s,\"fan\":%s,\"emergency\":%s,\"heat\":%.1f,\"cool\":%.1f,"
             "\"hyst\":%.1f,\"offset\":%.1f,\"run\":%.0f,\"drop\":%.2f,\"hours\":%.2f,\"sensor\":%d,\"knob\":%d,\"eshut\":%d}",
             i ? "," : "", NAMES[i], z.type, z.enabled ? "true" : "false", z.temp,
             z.fault ? "true" : "false", z.mode, z.fanMode, z.call ? "true" : "false",
             z.fan ? "true" : "false", z.emergency ? "true" : "false", z.heatSet, z.coolSet,
             z.hyst, z.offset, z.fanRunSec, z.dropC, z.holdHours, z.sensor, knobZone[i] ? 1 : 0, z.emergOn ? 1 : 0);
    out += part;
  }
  snprintf(part, sizeof(part), "],\"bme\":{\"ok\":%s,\"c\":%.2f,\"rh\":%.1f,\"hpa\":%.1f,\"kohm\":%.1f,"
           "\"iaq\":%d,\"iaqText\":\"%s\",\"iaqWait\":%d}}",
           sensorGood[3] ? "true" : "false", bme.c, bme.rh, bme.hpa, bme.kohm,
           iaqValue, iaqLabel(iaqValue), iaqWaitMinutes());
  out += part;
  out.remove(out.length() - 1);  // reopen the object
  wirelessJson(out);
  unlockState();
  if (currentUser >= 0)
    out += ",\"me\":{\"name\":\"" + users[currentUser].name + "\",\"admin\":" + (users[currentUser].admin ? "true" : "false") + ",\"birthday\":\"" + birthdayText(users[currentUser].bday) + "\"}";
  out += "}";
  server.send(200, "application/json", out);
}

void handleSettings() {
  if (!authorized()) return;
  // Browsers cannot add this header cross-site, so other sites can't send commands.
  if (server.header("X-Thermostat") != "1") { server.send(403, "text/plain", "Forbidden"); return; }
  String zone = server.arg("z"), key = server.arg("k"), value = server.arg("v");
  if (zone != "0" && zone != "1" && zone != "2") { server.send(400, "text/plain", "bad zone"); return; }
  lockState();
  bool ok = changeSetting(zone.toInt(), key.c_str(), value.c_str());
  unlockState();
  if (ok) sendStatus();
  else server.send(400, "text/plain", "value out of range for this zone");
}
void handleWireless() {
  if (!authorized(true)) return;
  if (server.header("X-Thermostat") != "1") { server.send(403, "text/plain", "Forbidden"); return; }
  String slot = server.arg("slot"), mac = server.arg("mac");
  if (slot.length() != 1 || slot[0] < '1' || slot[0] > '4') { server.send(400, "text/plain", "bad slot"); return; }
  lockState();
  bool ok = setWirelessSlot(slot[0] - '1', mac);
  unlockState();
  if (ok) sendStatus();
  else server.send(400, "text/plain", "check the address, or it could not be saved");
}
// ---- Pip link: one line of news for the Pip desktop buddy. Read only. ----
String pipKey;  // empty = sharing off
// Desktop Pip dances to Spotify: it says so ("X-Pip-Mood: jam") when it asks for news, if
// "Share Pip's mood" is ticked for this thermostat. It asks about every 20 seconds, so the
// dance stops a minute after the music does (or at once when it says another mood).
uint32_t deskJamUntil = 0;
bool deskJamming() { return deskJamUntil && (int32_t)(deskJamUntil - millis()) > 0; }

// Changes only when something happens: no temperatures or countdowns.
// Call with the state locked.
String pipNews() {
  for (int i = 0; i < 3; i++)
    if (zones[i].emergency) return String(NAMES[i]) + " is in emergency shutdown";
  for (int i = 0; i < 3; i++)
    if (zones[i].type == STOVE && !zones[i].fault && zones[i].temp >= OVERTEMP_C)
      return String(NAMES[i]) + " sensor is very hot";
  for (int i = 0; i < 3; i++) {
    bool needsSensor = zones[i].type == FANZONE ? zones[i].mode == FZ_AUTO : zones[i].mode != OFF;
    if (zones[i].enabled && needsSensor && zones[i].fault && zones[i].sensor)
      return String(NAMES[i]) + " sensor needs a look";
  }
  for (int i = 0; i < 3; i++)
    if (zones[i].call && zones[i].type != FANZONE)
      return String(NAMES[i]) + (zones[i].mode == COOL ? " is cooling" : " is heating");
  for (int i = 0; i < 3; i++)
    if (zones[i].call && zones[i].enabled) return String(NAMES[i]) + " is running";
  for (int i = 0; i < 3; i++)
    if (zones[i].enabled && zones[i].mode != OFF) return "All zones are comfy";
  return "The thermostat is off";
}

void handlePipLink() {  // the Pip key only
  if (!sameText(server.header("X-Pip-Key"), pipKey)) { server.send(403, "text/plain", "Not allowed"); return; }
  String mood = server.header("X-Pip-Mood");   // only from desktop Pip, with the key
  if (mood == "jam") deskJamUntil = millis() + 60000 | 1;
  else if (mood.length()) deskJamUntil = 0;
  lockState();
  String news = pipNews();
  unlockState();
  server.sendHeader("Cache-Control", "no-store");
  server.send(200, "application/json", "{\"pip\":1,\"on\":true,\"say\":\"" + news + "\"}");
}

#if WIRELESS_BLE
void handlePipGadgets() {  // the Pip key only: what the quiet gadget detector heard, for the hub and the watch
  if (!sameText(server.header("X-Pip-Key"), pipKey)) { server.send(403, "text/plain", "Not allowed"); return; }
  server.sendHeader("Cache-Control", "no-store");
  server.send(200, "application/json", Gadgets::json());
}
#endif
void handlePipSwitch() {  // on=1 makes (or shows) the key, on=0 erases it
  if (!authorized(true)) return;
  if (server.header("X-Thermostat") != "1") { server.send(403, "text/plain", "Forbidden"); return; }
  String on = server.arg("on");
  if (on != "0" && on != "1") { server.send(400, "text/plain", "bad value"); return; }
  lockState();
  bool ok = true;
  if (on == "0") {
    pipKey = "";
    ok = !prefs.isKey("pipkey") || prefs.remove("pipkey");
  } else if (pipKey.length() == 0) {
    char key[33];
    for (int i = 0; i < 4; i++) snprintf(key + i * 8, 9, "%08lx", (unsigned long)esp_random());
    if (prefs.putString("pipkey", key) == 32) pipKey = key;
    else ok = false;
  }
  unlockState();
  server.sendHeader("Cache-Control", "no-store");
  if (!ok) server.send(500, "text/plain", on == "1" ? "could not save, so sharing is off"
                                                   : "sharing is off until a restart, but that could not be saved");
  else server.send(200, "application/json", "{\"key\":\"" + pipKey + "\"}");
}

bool restartSoon = false;
unsigned long restartAt = 0;

// Two access points can share one Wi-Fi name but be separate networks (an extender working
// as a router). Then the thermostat should stay on the main one, or thermostat.local and the
// other boards can't find it. It joins the pinned access point first; if that fails twice,
// it tries any with the name, so it is never left offline. Admins change it on the page.
const char *const DEFAULT_AP = "";   // your main router, like "AA:BB:CC:DD:EE:FF"; empty = any
String apPin;   // "" = any access point
bool parseMac(const String &s, uint8_t *mac) {
  if (s.length() != 17) return false;
  for (int i = 0; i < 6; i++) {
    if (i < 5 && s[i * 3 + 2] != ':') return false;
    char *end;
    String part = s.substring(i * 3, i * 3 + 2);
    long v = strtol(part.c_str(), &end, 16);
    if (*end || !isxdigit(part[0]) || !isxdigit(part[1])) return false;
    mac[i] = v;
  }
  return true;
}
void loadApPin() {
  apPin = prefs.isKey("appin") ? prefs.getString("appin", "") : String(DEFAULT_AP);
  uint8_t m[6];
  if (apPin.length() && !parseMac(apPin, m)) apPin = "";
  apPin.toUpperCase();
}
void wifiJoin(const String &ssid, const String &pass, int tries) {
  uint8_t mac[6];
  if (apPin.length() && tries % 3 != 2 && parseMac(apPin, mac)) {
    Serial.printf("Joining access point %s\n", apPin.c_str());
    WiFi.begin(ssid.c_str(), pass.c_str(), 0, mac);
  } else WiFi.begin(ssid.c_str(), pass.c_str());
}
// GET: the pinned access point and the one in use. POST v = here (pin the one in use), any,
// or an address like AA:BB:CC:DD:EE:FF. Restarts to use it.
void handleAccessPoint() {
  if (!authorized(true)) return;
  if (server.method() == HTTP_POST) {
    if (!fromPage()) return;
    String v = server.arg("v");
    v.trim();
    v.toUpperCase();
    uint8_t m[6];
    if (v == "HERE") v = WiFi.status() == WL_CONNECTED ? WiFi.BSSIDstr() : String("");
    if (v == "ANY") v = "";
    else if (!parseMac(v, m)) { server.send(400, "text/plain", "Not connected to an access point, or not an address like AA:BB:CC:DD:EE:FF"); return; }
    v.toUpperCase();
    lockState();
    bool ok = prefs.putString("appin", v) == v.length() || v.length() == 0;
    unlockState();
    if (!ok) { server.send(500, "text/plain", "Could not be saved"); return; }
    apPin = v;
    restartSoon = true;
    restartAt = millis() + 1500;
  }
  String now = WiFi.status() == WL_CONNECTED ? WiFi.BSSIDstr() : String("");
  server.send(200, "application/json", "{\"pin\":\"" + apPin + "\",\"now\":\"" + now + "\",\"ip\":\"" + WiFi.localIP().toString() + "\"}");
}

// Home Wi-Fi is entered on the page and kept on the board. It is never sent back.
void handleWifi() {
  if (!authorized(true)) return;
  if (server.header("X-Thermostat") != "1") { server.send(403, "text/plain", "Forbidden"); return; }
  String name = server.arg("name"), pass = server.arg("pass");
  if (name.length() > 32 || pass.length() > 63 || (pass.length() > 0 && pass.length() < 8)) {
    server.send(400, "text/plain", "check the name and password length");
    return;
  }
  lockState();
  prefs.putString("ssid", name);
  prefs.putString("wifipw", pass);
  unlockState();
  server.send(200, "application/json", "{}");
  restartSoon = true;
  restartAt = millis() + 1500;
}

// ---- Run time: counters, graph data and the run log ----
// The temperature log, oldest first: t and set in tenths of a degree (null = none),
// on = seconds calling in each 2 minutes. age = seconds since the newest point.
void handleTemps() {
  if (!authorized()) return;
  String out;
  out.reserve(32000);
  char b[200];
  lockState();
  snprintf(b, sizeof(b), "{\"step\":%d,\"age\":%lu,\"z\":[", TL_STEP, tlCount ? (unsigned long)((millis() - tlLastMs) / 1000) : 0UL);
  out += b;
  for (int i = 0; i < ZONE_COUNT; i++) {
    const Zone &z = zones[i];
    snprintf(b, sizeof(b), "%s{\"name\":\"%s\",\"type\":%d,\"enabled\":%d,\"mode\":%d,\"hyst\":%.1f,\"drop\":%.2f,\"call\":%d,",
             i ? "," : "", NAMES[i], z.type, z.enabled, z.mode, z.hyst, z.dropC, z.call);
    out += b;
    for (int k = 0; k < 3; k++) {
      out += k == 0 ? "\"t\":[" : k == 1 ? "],\"set\":[" : "],\"on\":[";
      for (int n = 0; n < tlCount; n++) {
        const TlPoint &p = tlog[i][(tlNext - tlCount + n + TL_N) % TL_N];
        int v = k == 0 ? p.t : k == 1 ? p.set : p.on;
        if (n) out += ',';
        if (k < 2 && v == TL_NONE) out += "null";
        else out += v;
      }
    }
    out += "]}";
  }
  unlockState();
  out += "]}";
  server.sendHeader("Cache-Control", "no-store");
  server.send(200, "application/json", out);
}

void handleRuntime() {
  if (!authorized()) return;
  String out;
  out.reserve(4096);
  char b[160];
  lockState();
  bool synced = clockSet();
  const Zone &hp = zones[HEATPUMP];
  bool show[RT_CH] = {true, ZONE_COUNT > 1 && (hp.enabled || rt.total[1]), ZONE_COUNT > 1 && (hp.enabled || rt.total[2]),
                      ZONE_COUNT > 2 && (zones[FANZONE].enabled || rt.total[3]), true};
  snprintf(b, sizeof(b), "{\"synced\":%s,\"now\":%lu,\"today\":%lu,\"tz\":%d,\"tzChosen\":%s,\"ch\":[",
           synced ? "true" : "false", (unsigned long)time(nullptr), (unsigned long)rt.today, tzIndex, tzChosen ? "true" : "false");
  out += b;
  for (int c = 0; c < RT_CH; c++) {
    snprintf(b, sizeof(b), "%s{\"name\":\"%s\",\"show\":%s,\"on\":%s,\"since\":%lu,\"runSec\":%lu,\"total\":%lu,\"hours\":[",
             c ? "," : "", RT_NAMES[c], show[c] ? "true" : "false", runSecs[c] ? "true" : "false",
             (unsigned long)runStart[c], (unsigned long)runSecs[c], (unsigned long)rt.total[c]);
    out += b;
    for (int h = 0; h < 24; h++) { out += h ? "," : ""; out += rt.hour[c][h]; }
    out += "]}";
  }
  out += "],\"days\":[";
  bool first = true;
  for (int d = 0; d < RT_DAYS; d++) {
    if (!rt.days[d].date) continue;
    snprintf(b, sizeof(b), "%s[%lu", first ? "" : ",", (unsigned long)rt.days[d].date);
    out += b;
    for (int c = 0; c < RT_CH; c++) { out += ','; out += (unsigned long)rt.days[d].sec[c]; }
    out += ']';
    first = false;
  }
  out += "],\"runs\":[";  // newest first: [channel, start, seconds]
  for (int k = 0; k < runLog.count; k++) {
    const RtRun &r = runLog.runs[(runLog.next + RT_RUNS - 1 - k) % RT_RUNS];
    snprintf(b, sizeof(b), "%s[%u,%lu,%lu]", k ? "," : "", (unsigned)r.ch, (unsigned long)r.start, (unsigned long)r.secs);
    out += b;
  }
  out += "],\"rates\":[";
  for (int i = 0; i < RATE_COUNT; i++) {
    snprintf(b, sizeof(b), "%s%.4g", i ? "," : "", rates[i]);
    out += b;
  }
  unlockState();
  out += "]}";
  server.sendHeader("Cache-Control", "no-store");
  server.send(200, "application/json", out);
}

void handleRates() {
  if (!authorized(true) || !fromPage()) return;
  String k = server.arg("k"), v = server.arg("v");
  int i = k.toInt();
  char *end;
  float f = strtof(v.c_str(), &end);
  if (k.length() != 1 || i < 0 || i >= RATE_COUNT || end == v.c_str() || *end || !isfinite(f) || f < 0 || f > RATE_MAX[i]) {
    server.send(400, "text/plain", "value out of range");
    return;
  }
  lockState();
  rates[i] = f;
  prefs.putFloat(RATE_KEYS[i], f);
  unlockState();
  handleRuntime();
}

void handleTimezone() {
  if (!authorized(true) || !fromPage()) return;
  String v = server.arg("tz");
  int i = v.toInt();
  if (v.length() != 1 || i < 0 || i >= TZ_COUNT) { server.send(400, "text/plain", "unknown time zone"); return; }
  lockState();
  tzIndex = i;
  tzChosen = true;
  prefs.putInt("tz", i);
  setenv("TZ", TZ_RULES[i], 1);
  tzset();
  unlockState();
  server.send(200, "application/json", "{}");
}

// ---- Firmware update over Wi-Fi (admins only) ----
// The new firmware goes into the spare app slot while this one keeps running, and is
// only switched to once it has all arrived and checks out. Settings and users are kept.
bool updateAllowed = false;
String updateError;

void handleUpdateUpload() {
  HTTPUpload &up = server.upload();
  if (up.status == UPLOAD_FILE_START) {
    findSession();
    updateError = "";
    updateAllowed = currentUser >= 0 && !sessions[currentSession].mustSet && users[currentUser].admin &&
                    server.header("X-Thermostat") == "1";
    if (!updateAllowed) return;
    Serial.printf("Firmware update started by %s\n", users[currentUser].name.c_str());
    if (!Update.begin(UPDATE_SIZE_UNKNOWN, U_FLASH)) updateError = Update.errorString();
  } else if (!updateAllowed || updateError.length()) {
    return;
  } else if (up.status == UPLOAD_FILE_WRITE) {
    if (Update.write(up.buf, up.currentSize) != up.currentSize) updateError = Update.errorString();
  } else if (up.status == UPLOAD_FILE_END) {
    if (!Update.end(true)) updateError = Update.errorString();
  } else if (up.status == UPLOAD_FILE_ABORTED) {
    Update.abort();
    updateError = "the upload stopped";
  }
}

void handleUpdateDone() {
  if (!updateAllowed) { server.send(403, "text/plain", "Only Mom or Dad (an admin) can update the firmware"); return; }
  if (updateError.length() || !Update.isFinished()) {
    if (Update.isRunning()) Update.abort();
    Serial.printf("Firmware update failed: %s\n", updateError.c_str());
    server.send(400, "text/plain", updateError.length() ? updateError : String("the file did not finish"));
    return;
  }
  Serial.println("Firmware update done, restarting");
  server.send(200, "application/json", "{}");
  restartSoon = true;
  restartAt = millis() + 1500;
}

void webTask(void *) {
  WiFi.persistent(false);
  WiFi.setHostname("thermostat");
  WiFi.mode(WIFI_STA);
  startNodeReceiver();

  // Radio is on here, so esp_random() is properly random.
  lockState();
  String ssid = prefs.getString("ssid", WIFI_NAME);
  String wifiPass = prefs.getString("wifipw", WIFI_PASSWORD);
  pipKey = prefs.isKey("pipkey") ? prefs.getString("pipkey", "") : String("");
  if (pipKey.length() != 32) pipKey = "";
  webPassword = prefs.getString("webpw", "");
  if (webPassword.length() < 12) {
    const char chars[] = "abcdefghjkmnpqrstuvwxyz23456789";
    webPassword = "";
    for (int i = 0; i < 12; i++) webPassword += chars[esp_random() % (sizeof(chars) - 1)];
    prefs.putString("webpw", webPassword);
  }
  loadUsers();
  unlockState();

  const bool haveWifi = ssid.length() > 0;
  // The loop below retries; constant automatic retries would disturb the hotspot.
  WiFi.setAutoReconnect(false);
  // With several access points on one name, join the strongest.
  WiFi.setScanMethod(WIFI_ALL_CHANNEL_SCAN);
  WiFi.setSortMethod(WIFI_CONNECT_AP_BY_SIGNAL);
  WiFi.onEvent([](arduino_event_id_t, arduino_event_info_t info) {
    int reason = info.wifi_sta_disconnected.reason;
    const char *why = reason == 201 ? "network name not found (or 5 GHz only, or too far away)"
                      : (reason == 15 || reason == 202 || reason == 204) ? "probably the wrong password"
                                                                         : "see reason number";
    Serial.printf("Home Wi-Fi not joined: reason %d, %s\n", reason, why);
  }, ARDUINO_EVENT_WIFI_STA_DISCONNECTED);
  loadApPin();
  int joinTries = 0;
  if (haveWifi) wifiJoin(ssid, wifiPass, joinTries);

  const char *headers[] = {"X-Thermostat", "X-Pip-Key", "Cookie", "X-Pip-Mood"};
  server.collectHeaders(headers, 4);
  server.on("/", HTTP_GET, [] {
    findSession();
    server.sendHeader("Cache-Control", "no-store");
    if (currentUser < 0 || sessions[currentSession].mustSet) {
      server.sendHeader("Location", "/login");
      server.send(302, "text/plain", "");
    } else server.send_P(200, "text/html", PAGE);
  });
  server.on("/login", HTTP_GET, [] { server.send_P(200, "text/html", LOGIN_PAGE); });
  server.on("/login", HTTP_POST, handleLogin);
  server.on("/logout", HTTP_POST, handleLogout);
  server.on("/api/password", HTTP_POST, handleMyPassword);
  server.on("/api/birthday", HTTP_POST, handleMyBirthday);
  server.on("/api/watering-link", HTTP_ANY, handleWateringLink);
  server.on("/api/users", HTTP_ANY, handleUsers);
  server.on("/api/status", HTTP_GET, [] { if (authorized()) sendStatus(); });
  server.on("/api/settings", HTTP_POST, handleSettings);
  server.on("/api/wifi", HTTP_POST, handleWifi);
  server.on("/api/wifi-ap", HTTP_ANY, handleAccessPoint);
  server.on("/api/wireless", HTTP_POST, handleWireless);
  server.on("/pip-link", HTTP_GET, handlePipLink);
#if WIRELESS_BLE
  server.on("/pip-gadgets", HTTP_GET, handlePipGadgets);
#endif
  server.on("/api/pip", HTTP_POST, handlePipSwitch);
  server.on("/api/update", HTTP_POST, handleUpdateDone, handleUpdateUpload);
  server.on("/api/runtime", HTTP_GET, handleRuntime);
  server.on("/api/temps", HTTP_GET, handleTemps);
  server.on("/api/timezone", HTTP_POST, handleTimezone);
  server.on("/api/rates", HTTP_POST, handleRates);
  server.begin();
  Serial.printf("Setup network password: %s\n", webPassword.c_str());

  bool wasConnected = false, hotspot = false;
  unsigned long downSince = millis(), lastTry = millis();
  for (;;) {
    bool connected = haveWifi && WiFi.status() == WL_CONNECTED;
    if (connected && !wasConnected) {
      static bool clockStarted = false;
      if (!clockStarted) {  // the clock, for the run-time counters: Canada's NRC time server, then the public pool
        clockStarted = true;
        configTzTime(TZ_RULES[tzIndex], "time.nrc.ca", "pool.ntp.org");
      }
      MDNS.end();
      if (MDNS.begin("thermostat")) MDNS.addService("http", "tcp", 80);
      Serial.printf("App: http://thermostat.local/ or http://%s/\n", WiFi.localIP().toString().c_str());
      if (hotspot) { WiFi.softAPdisconnect(true); hotspot = false; }
      Serial.printf("Access point %s, signal %d dBm, channel %d\n", WiFi.BSSIDstr().c_str(), (int)WiFi.RSSI(), (int)WiFi.channel());
    }
    if (!connected && wasConnected) downSince = millis();
    wasConnected = connected;
    if (!connected) {
      if (!hotspot && (!haveWifi || millis() - downSince > 20000)) {
        WiFi.mode(haveWifi ? WIFI_AP_STA : WIFI_AP);
        hotspot = WiFi.softAP("ESP32-Thermostat", webPassword.c_str());
        MDNS.end();
        if (MDNS.begin("thermostat")) MDNS.addService("http", "tcp", 80);
        if (hotspot) Serial.println("Join Wi-Fi \"ESP32-Thermostat\" (same password), open http://192.168.4.1");
        else delay(1000);
      }
      // Retrying disturbs the hotspot, so leave it alone while someone is using it.
      if (haveWifi && millis() - lastTry > 60000 && (!hotspot || WiFi.softAPgetStationNum() == 0)) {
        lastTry = millis();
        WiFi.disconnect();
        delay(200);
        wifiJoin(ssid, wifiPass, ++joinTries);
      }
    }
    server.dropIdle(500);
    server.handleClient();
    checkSerialReset();
    if (restartSoon && (long)(millis() - restartAt) >= 0) {
      lockState();
      rtSave();  // keep the run-time counters
      unlockState();
      ESP.restart();
    }
    delay(5);
  }
}

void startWeb() {
  xTaskCreate(webTask, "web", 8192, nullptr, 1, nullptr);
}
