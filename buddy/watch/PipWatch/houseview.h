// The house map: the radar's other view. Your PC is in the middle, with the boards that listen for Pip where you say they are.
// A gadget, or you, gets a spot only when three or more listeners with known places hear it. Otherwise he just says which is nearest.
// Where things stand is kept in the watch's own memory: it is never sent, logged or written in this code.
#pragma once
#include <esp_netif.h>
#include <esp_netif_net_stack.h>
#include <lwip/etharp.h>
#include <lwip/tcpip.h>
#include "house_locate.h"

const int STATIONS = 3;                          // 0 is always the PC. word: how its name is known in the house list
const struct { const char *name, *word, *host; } STATION[STATIONS] = {{"PC", "this pc", ""}, {"Timer", "timer", "watering.local"}, {"Thermostat", "thermostat", "thermostat.local"}};
const char *const UPS[] = {"the way your PC screen faces", "the way you face at your PC", "north"};
struct Stand { uint8_t set; int16_t deg; float m; };   // deg: clockwise from up on the map
struct Dot { int row, best; Spot spot; bool todo; };
struct {
  Stand at[STATIONS] = {}; int up = 0; bool ready = false;
  std::vector<Dot> dots; uint32_t serial = 0; bool redo = true;
  String ip[STATIONS]; bool addr[STATIONS] = {}; uint8_t mac[STATIONS][6] = {}; uint32_t lookAt[STATIONS] = {}; bool looking = false;
  int turn = 0, level[STATIONS] = {}; bool heard[STATIONS] = {}; uint32_t pokeAt = 0, meAt = 0, quietAt = 0; Spot me = {false, -1, 0, 0, 0}; int near = -1;
  float front = 0; uint32_t frontAt = 0;
} hv;
void houseLoad() {
  if (hv.ready) return; hv.ready = true; hv.up = max(0, min(2, (int)prefs.getInt("houseup", 0)));
  if (prefs.getBytesLength("housemap") == sizeof(hv.at)) prefs.getBytes("housemap", hv.at, sizeof(hv.at));
  for (auto &s : hv.at) if (!(s.m >= .5f && s.m <= 60)) s.set = 0;
  hv.at[0] = {1, 0, 0};
}
void houseSave() { prefs.putBytes("housemap", hv.at, sizeof(hv.at)); hv.redo = true; hv.meAt = 0; }
float standX(int i) { return hv.at[i].m * sinf(hv.at[i].deg * PI / 180); }
float standY(int i) { return hv.at[i].m * cosf(hv.at[i].deg * PI / 180); }
int stationNamed(String s) { s.toLowerCase(); for (int i = 0; i < STATIONS; i++) if (s.indexOf(STATION[i].word) >= 0) return i; return -1; }

// ---------- hearing where you are: how strongly the watch hears the PC and the boards on your Wi-Fi ----------
// Asks "who has this address?" so it answers with a short signal straight from its own antenna, and learns which hardware address to listen for.
bool poke(const String &where, uint8_t *mac) {
  IPAddress ip; esp_netif_t *h = esp_netif_get_handle_from_ifkey("WIFI_STA_DEF"); if (!h || WiFi.status() != WL_CONNECTED || !ip.fromString(where) || !homeAddress(ip)) return false;
  struct netif *n = (struct netif *)esp_netif_get_netif_impl(h); if (!n) return false;
  ip4_addr_t a; a.addr = (uint32_t)ip; struct eth_addr *e = nullptr; const ip4_addr_t *r = nullptr; bool ok = false;
  LOCK_TCPIP_CORE();
  if (netif_is_up(n)) { ok = etharp_find_addr(n, &a, &e, &r) >= 0 && e; if (ok) memcpy(mac, e->addr, 6); etharp_request(n, &a); }
  UNLOCK_TCPIP_CORE(); return ok;
}
void houseStop() { for (int i = 0; i < STATIONS; i++) { Detect::follow(i, nullptr); hv.addr[i] = hv.heard[i] = false; } hv.near = -1; hv.me.placed = false; hv.meAt = hv.quietAt = 0; hv.frontAt = 0; }
void houseListen() {
  uint32_t now = millis(); if (WiFi.status() != WL_CONNECTED) { if (hv.meAt) { uint32_t f = hv.frontAt; houseStop(); hv.frontAt = f; } return; }
  hv.ip[0] = cfg.pcIp;
  if (!hv.looking) for (int i = 1; i < STATIONS; i++) if (!hv.heard[i] && (!hv.lookAt[i] || now - hv.lookAt[i] > 45000)) {   // the network task looks it up, one at a time
    hv.looking = true; hv.lookAt[i] = now | 1; askPc("", "", String("dns:") + STATION[i].host, "", [i](int code, const String &r) { hv.looking = false; if (code == 200) hv.ip[i] = r; }); break;
  }
  if (now - hv.pokeAt > 700) {                   // each one about every 2 seconds
    hv.pokeAt = now; int i = hv.turn = (hv.turn + 1) % STATIONS; uint8_t mac[6];
    if (hv.ip[i].length() && poke(hv.ip[i], mac) && (!hv.addr[i] || memcmp(mac, hv.mac[i], 6))) { memcpy(hv.mac[i], mac, 6); hv.addr[i] = true; Detect::follow(i, mac); }
  }
  if (hv.meAt && now - hv.meAt < 1000) return;
  hv.meAt = now | 1; std::vector<Ear> ears; hv.near = -1;
  for (int i = 0; i < STATIONS; i++) {
    hv.heard[i] = hv.addr[i] && Detect::followed(i, 10000, hv.level[i]); if (!hv.heard[i]) continue;
    if (hv.near < 0 || hv.level[i] > hv.level[hv.near]) hv.near = i; if (hv.at[i].set) ears.push_back({standX(i), standY(i), (float)hv.level[i]});
  }
  if (hv.near >= 0 || !hv.quietAt) hv.quietAt = now | 1;   // since when he has heard none of them
  hv.me = locate(ears, -42);                     // Wi-Fi is stronger than a tracker's Bluetooth: the same 1 m figure as metres()
}

// ---------- the gadgets in the house list ----------
long houseAge() {                                // seconds since the PC last joined the list
  long s = (millis() - gg.at) / 1000; time_t t = isoTime(gg.checked), n = time(nullptr); return t && n > 1700000000 ? max(s, (long)(n - t)) : s;
}
void houseGadgets() {
  if (linked() && !gg.asking && !gg.busy && (!gg.askedAt || millis() - gg.askedAt > 20000)) loadGadgets();
  if (hv.redo || hv.serial != gg.serial) {
    hv.redo = false; hv.serial = gg.serial; hv.dots.clear();
    for (int i = 0; i < (int)gg.list.size(); i++) if (gg.list[i].now) { auto &h = gg.list[i]; hv.dots.push_back({i, h.hears.empty() ? -1 : stationNamed(h.hears[0].name), {false, -1, 0, 0, 0}, true}); }
  }
  for (auto &d : hv.dots) if (d.todo) {          // one a frame, so the screen never stalls
    d.todo = false; auto &h = gg.list[d.row]; std::vector<Ear> ears;
    for (auto &p : h.hears) { int k = stationNamed(p.name); if (k >= 0 && hv.at[k].set) ears.push_back({standX(k), standY(k), (float)p.rssi}); }
    if (ears.size() >= 3) { d.spot = locate(ears, h.via == "Wi-Fi" ? -42 : -62); break; }
  }
}

// ---------- where the listeners stand ----------
String dirText(int deg) {
  const char *const M[8] = {"up", "up and right", "right", "down and right", "down", "down and left", "left", "up and left"}, *const N[8] = {"north", "north-east", "east", "south-east", "south", "south-west", "west", "north-west"};
  int k = ((deg + 22) / 45) % 8; return String((hv.up == 2 ? N : M)[k]) + (deg % 45 ? " (" + String(deg) + " degrees)" : String(""));
}
void standPage(int i, float m0, int deg0) {
  static float m = 0; static int deg = 0; if (m0 > 0) { m = m0; deg = deg0; }   // starts from what was saved
  heading(String(STATION[i].name) + (hv.at[i].set ? "" : " (not set)")); para("From your PC, how far is it, and which way on the map?");
  para(String(m, 1) + " m", GOLD, 3); int r = btnRow({"-5", "-0.5", "+0.5", "+5"}); const float D[4] = {-5, -.5f, .5f, 5}; if (r >= 0) m = max(.5f, min(60.0f, m + D[r]));
  para(dirText(deg), GOLD); r = btnRow({"-45", "-15", "+15", "+45"}); const int T[4] = {-45, -15, 15, 45}; if (r >= 0) deg = (deg + T[r] + 360) % 360;
  para("Degrees go clockwise. Up is " + String(UPS[hv.up]) + ".");
  if (btn("Save", 1)) { hv.at[i] = {1, (int16_t)deg, m}; houseSave(); back(); return; }
  if (hv.at[i].set && btn("Forget where it is")) { hv.at[i].set = 0; houseSave(); back(); }
}
void houseSetup() {
  heading("House map"); para("Your PC is the middle. Say where the others are, and they stay on this watch only.");
  if (card("Up on the map", UPS[hv.up])) { hv.up = (hv.up + 1) % 3; prefs.putInt("houseup", hv.up); }
  for (int i = 1; i < STATIONS; i++) if (card(STATION[i].name, hv.at[i].set ? String(hv.at[i].m, 1) + " m " + dirText(hv.at[i].deg) : String("Not set"))) {
    float m = hv.at[i].set ? hv.at[i].m : 5; int deg = hv.at[i].set ? hv.at[i].deg : 0; auto first = std::make_shared<bool>(true);
    go([i, m, deg, first] { standPage(i, *first ? m : 0, deg); *first = false; }); return;
  }
  para("Spots are guesses from signal strength. Walls and bodies bend them by a few metres.");
}
void houseListPage() { heading("House hears"); houseList(); }

// ---------- the map ----------
void houseView() {
  houseLoad(); houseListen(); houseGadgets();
  const int X = 205, Y = 222, R = 146; uint32_t now = millis(); bool up = linked(); long age = houseAge(); bool old = !up || age > 180;
  float most = 3; auto reach = [&](float x, float y) { most = max(most, hypotf(x, y)); };
  for (int i = 1; i < STATIONS; i++) if (hv.at[i].set) reach(standX(i), standY(i));
  for (auto &d : hv.dots) if (d.spot.placed) reach(d.spot.x, d.spot.y); if (hv.me.placed) reach(hv.me.x, hv.me.y);
  float span = 80; for (float s : {40.0f, 30.0f, 20.0f, 14.0f, 10.0f, 6.0f, 4.0f}) if (most * 1.12f <= s) span = s;
  auto sx = [&](float x) { return X + (int)lroundf(x / span * R); }; auto sy = [&](float y) { return Y - (int)lroundf(y / span * R); };
  auto area = [&](const Spot &s, uint32_t col) { int r = max(12, (int)(s.within / span * R)), n = max(24, r); for (int k = 0; k < n; k++) { int x = sx(s.x) + (int)(r * cosf(k * 2 * PI / n)), y = sy(s.y) + (int)(r * sinf(k * 2 * PI / n)); if (hypotf(x - X, y - Y) < R) gfx->fillCircle(x, y, 1, C(col)); } };
  gfx->fillCircle(X, Y, R, C(0x0c2a1c)); gfx->drawFastHLine(X - R, Y, 2 * R, C(0x1c4631)); gfx->drawFastVLine(X, Y - R, 2 * R, C(0x1c4631));
  for (int k = 1; k <= 2; k++) { gfx->drawCircle(X, Y, R * k / 2, C(0x2f6b4c)); text(String((int)(span * k / 2)) + " m", X + 4, Y - R * k / 2 + 4, 1, 0x7fae95); }

  int best[STATIONS] = {}, other = 0; for (auto &d : hv.dots) if (!d.spot.placed) { if (d.best >= 0) best[d.best]++; else other++; }
  bool list = false;
  for (int i = 0; i < STATIONS; i++) {           // the listeners; ones without a place wait outside the map
    bool set = hv.at[i].set; int x = set ? sx(standX(i)) : i == 1 ? 48 : 362, y = set ? sy(standY(i)) : 340; uint32_t col = set ? 0x7cf0b0 : 0x5a6a64;
    if (set) gfx->fillRect(x - 7, y - 7, 14, 14, C(col)); else gfx->drawRect(x - 7, y - 7, 14, 14, C(col));
    textC(STATION[i].name, x, y + 11, 1, set ? INK : MUTED); if (!set) textC("not set", x, y + 21, 1, MUTED);
    if (best[i]) { gfx->fillCircle(x + 20, y - 8, 11, C(old ? 0x5a6a64 : 0xf2a541)); textC(String(best[i]), x + 21, y - 15, best[i] < 10 ? 2 : 1, 0x10201a); }   // gadgets it hears best, places unknown
    list |= tapped(x - 24, y - 24, 60, 50);
  }
  for (auto &d : hv.dots) if (d.spot.placed) {
    auto &h = gg.list[d.row]; uint32_t col = old ? 0x5a6a64 : h.known ? 0x7cf0b0 : 0xf08a7a; int x = sx(d.spot.x), y = sy(d.spot.y);
    area(d.spot, col); gfx->fillCircle(x, y, 6, C(col)); textC(h.label.substring(0, 14), x, y - 17, 1, col); list |= tapped(x - 20, y - 20, 40, 40);
  }
  bool aim = hv.frontAt && now - hv.frontAt < 240000 && motionReady; float way = turnTo(facing - hv.front) * PI / 180;
  auto arrow = [&](int x, int y, int r, int len, uint32_t col) { auto px = [&](float a, int q) { return x + (int)lroundf(q * sinf(way + a)); }; auto py = [&](float a, int q) { return y - (int)lroundf(q * cosf(way + a)); }; gfx->fillTriangle(px(0, r + len), py(0, r + len), px(-.12f * 40 / r, r), py(-.12f * 40 / r, r), px(.12f * 40 / r, r), py(.12f * 40 / r, r), C(col)); };
  if (aim) arrow(X, Y, R - 12, 11, 0xffffff);    // on the rim: the way you face
  if (hv.me.placed) { int x = sx(hv.me.x), y = sy(hv.me.y); area(hv.me, 0x7ae0ff); if (aim) arrow(x, y, 9, 13, 0xffffff); gfx->fillCircle(x, y, 8, C(0xffffff)); gfx->fillCircle(x, y, 5, C(0x4fa3e0)); textC("You", x, y + 12, 1, 0xffffff); }

  textC("House map", X, 24, 2, GOLD); textC("Up = " + String(UPS[hv.up]), X, 55, 1, MUTED);
  if (aim) textC("The arrow drifts. Good for " + String((240000 - (now - hv.frontAt)) / 60000 + 1) + " min.", X, 65, 1, MUTED); else if (!motionOk) textC("No motion sensor, so no arrow", X, 65, 1, WARN);
  auto ago = [](long s) { return s < 60 ? String(s) + " s" : s < 3600 ? String(s / 60) + " min" : String(s / 3600) + " h"; };
  int older = gg.list.size() - hv.dots.size(); String l1;
  if (!up) l1 = gg.loaded ? "PC link down, list " + ago(age) + " old" : String("PC link down, no list yet");
  else if (!gg.loaded) l1 = gg.failed ? "The PC sent no list" : "Asking the PC...";
  else l1 = old ? "Old list, from " + ago(age) + " ago" : "House: " + String((int)hv.dots.size()) + " now, " + String(older) + " older, " + ago(age);
  textC(l1, X, 379, 2, old && (gg.loaded || !up) ? WARN : INK); list |= tapped(60, 374, 290, 24);
  String l2; int n = 0, placed = 0; for (int i = 0; i < STATIONS; i++) { n += hv.heard[i]; placed += hv.heard[i] && hv.at[i].set; }
  if (scanMode) l2 = "You: unknown in Scan mode"; else if (WiFi.status() != WL_CONNECTED) l2 = "You: unknown, not on Wi-Fi";
  else if (hv.me.placed) l2 = "You: within " + String(max(1, (int)lroundf(hv.me.within))) + " m of the dot"; else if (n) l2 = "You: near the " + String(STATION[hv.near].name);
  else l2 = hv.quietAt && now - hv.quietAt > 15000 ? "You: can't hear any of them" : "You: listening...";
  textC(l2, X, 399, 2, hv.me.placed ? 0x7ae0ff : INK);
  String l3; for (int i = 0; i < STATIONS; i++) l3 += String(i ? "   " : "Watch hears  ") + STATION[i].name + " " + (hv.heard[i] ? String(hv.level[i]) : String("-"));
  textC(n >= 3 && placed < 3 ? String("Set where they all are to get a dot") : l3, X, 421, 1, MUTED);
  if (other) textC(String(other) + " more elsewhere", X, 430, 1, MUTED);

  if (btnAt(26, 8, 98, 44, "Ahead")) { rd.house = false; listenSync(); return; }
  if (btnAt(326, 8, 58, 44, "X")) { back(); return; }
  if (btnAt(70, 440, 131, 50, "Face up, then tap", aim ? 2 : 1, motionOk && motionReady)) { hv.front = facing; hv.frontAt = millis() | 1; }
  if (btnAt(209, 440, 131, 50, "Set up")) { go(houseSetup); return; }
  if (list) go(houseListPage);
}
