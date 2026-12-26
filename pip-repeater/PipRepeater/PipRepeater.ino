// Pip repeater: a plug-in ESP32-S3 Mini that carries the house Wi-Fi further, for the watering timer and
// other Pip gadgets, and runs Pip's quiet gadget detector. Set it up with setup.ps1 (see README.md).
//
// It joins the house Wi-Fi, or another repeater, and offers the same name and password, so nothing that
// already knows the Wi-Fi needs a change. Several of them arrange themselves into a mesh.
// Behind a repeater is a small network of its own (10.77.x.x). So that the house can still open the watering
// timer, the repeater answers to "watering.local" there and passes page requests on.
#include <WiFi.h>
#include <WiFiUdp.h>
#include <WebServer.h>
#include <Preferences.h>
#include <mdns.h>
#include <esp_wifi.h>
#include <esp_netif.h>
#include <lwip/lwip_napt.h>
#include <lwip/ip.h>
#include "config.h"
#include "rules.h"
#include "gadget_listen.h"

#ifndef TIMER_MAC
#define TIMER_MAC ""
#endif
#ifndef LIGHT_ON_LEVEL
#define LIGHT_ON_LEVEL 1
#endif

const int PLACES = 16;                  // see portOf()
const int MAX_DEVICES = 8;              // on this repeater, counting other repeaters
const uint16_t NEWS_PORT = 4213;
const uint32_t RELINK_MS = 6000, SEARCH_MS = 15000, STUCK_MS = 30 * 60000;

WebServer server(portOf(REPEATER_NUMBER));
Preferences store;
WiFiUDP news;
String pipKey;                          // "" = not shared with Pip
uint8_t timerMac[6];
bool timerKnown = false;

bool sharing = false, parentIsPip = false;
int sharedHop = 0;
uint8_t parent[6];
int parentChannel = 0;
uint32_t lastOnline = 0, lastTry = 0, quietSince = 0;

int32_t upSeconds() { return millis() / 1000; }

// ---------- Joining the best network ----------

struct Known { uint8_t bssid[6]; bool used; };
Known pips[8];                          // access points that turned out to be repeaters
int nextPip = 0;

bool isPip(const uint8_t *bssid) {
  for (const Known &k : pips) if (k.used && !memcmp(k.bssid, bssid, 6)) return true;
  return false;
}
void rememberPip(const uint8_t *bssid) {
  if (isPip(bssid)) return;
  memcpy(pips[nextPip].bssid, bssid, 6);
  pips[nextPip].used = true;
  nextPip = (nextPip + 1) % 8;
}

void joinParent() { WiFi.begin(WIFI_SSID, WIFI_PASSWORD, parentChannel, parent); }

bool chooseParent() {
  bool pipAllowed = mayJoinPip((millis() - quietSince) / 1000);
  WiFi.disconnect();
  int found = WiFi.scanNetworks(), pick = -1;
  for (int i = 0; i < found; i++) {
    if (WiFi.SSID(i) != WIFI_SSID) continue;
    bool pip = isPip(WiFi.BSSID(i));
    if (pip && !pipAllowed) continue;
    if (pick < 0 || betterParent(pip, WiFi.RSSI(i), isPip(WiFi.BSSID(pick)), WiFi.RSSI(pick))) pick = i;
  }
  if (pick >= 0) {
    parentChannel = WiFi.channel(pick);
    memcpy(parent, WiFi.BSSID(pick), 6);
    Serial.printf("Joining %s, %d dBm, channel %d\n", isPip(parent) ? "a repeater" : WIFI_SSID, (int)WiFi.RSSI(pick), parentChannel);
  } else Serial.println("No Wi-Fi to join yet");
  WiFi.scanDelete();
  return pick >= 0;
}

int myHop() { IPAddress me = WiFi.STA.localIP(); return hopOf(me[0], me[1], me[2]) + 1; }

// ---------- Passing page requests on to what is behind this repeater ----------

struct Behind { uint32_t ip; int32_t at; };
Behind told[PLACES];                    // what repeaters further out say they can reach
uint32_t passed[PLACES], passedAs = 0;  // what is switched on now: 0 = nothing
bool timerHere = false;                 // joined to this very repeater
int8_t timerSignal = 0;

struct PassJob { bool on; uint32_t from, to; uint16_t port; bool ok; };
esp_err_t passNow(void *p) {            // on the network task, which owns this table
  PassJob &j = *(PassJob *)p;
  j.ok = j.on ? ip_portmap_add(IP_PROTO_TCP, j.from, j.port, j.to, j.port) : ip_portmap_remove(IP_PROTO_TCP, j.port);
  return ESP_OK;
}
bool setPass(int place, uint32_t to) {
  PassJob j = {to != 0, passedAs, to, (uint16_t)portOf(place), false};
  return esp_netif_tcpip_exec(passNow, &j) == ESP_OK && j.ok;
}

uint32_t findTimer() {                  // its address on our own network, or 0
  timerHere = false;
  wifi_sta_list_t list;
  if (!sharing || !timerKnown || esp_wifi_ap_get_sta_list(&list) != ESP_OK) return 0;
  for (int i = 0; i < list.num; i++) {
    if (memcmp(list.sta[i].mac, timerMac, 6)) continue;
    timerHere = true;
    timerSignal = list.sta[i].rssi;
    esp_netif_pair_mac_ip_t who = {};
    memcpy(who.mac, timerMac, 6);
    if (esp_netif_dhcps_get_clients_by_mac(WiFi.AP.netif(), 1, &who) == ESP_OK) return who.ip.addr;
  }
  return 0;
}

bool nameOn = false;                    // answering to watering.local for the timer
uint32_t nameIp = 0;
void timerName(bool on) {
  if (on && nameOn && nameIp == passedAs) return;
  if (nameOn) { mdns_delegate_hostname_remove("watering"); nameOn = false; }
  if (!on) return;
  mdns_ip_addr_t a = {};
  a.addr.type = ESP_IPADDR_TYPE_V4;
  a.addr.u_addr.ip4.addr = passedAs;
  nameOn = mdns_delegate_hostname_add("watering", &a) == ESP_OK;
  nameIp = passedAs;
}

void stopPassing() {
  timerName(false);
  for (int n = 0; n < PLACES; n++) {
    if (passed[n]) setPass(n, 0);
    passed[n] = 0;
    told[n] = {0, -1};
  }
}

void updatePassing() {                  // once a second while sharing
  // Only the house side may hear our names. On our own network the timer answers for itself, and a second
  // answer would make it change its name.
  mdns_netif_action(WiFi.AP.netif(), MDNS_EVENT_DISABLE_IP4);

  uint32_t me = WiFi.STA.localIP(), timer = findTimer();
  if (!me) return;                      // a short dropout: keep things as they are
  if (me != passedAs) {                 // our address changed: do them all again
    for (int n = 0; n < PLACES; n++) if (passed[n]) { setPass(n, 0); passed[n] = 0; }
    passedAs = me;
  }
  for (int n = 0; n < PLACES; n++) {
    uint32_t to = newsFresh(upSeconds(), told[n].at) ? told[n].ip : 0;
    if (n == 0 && timer) to = timer;
    if (n == REPEATER_NUMBER) to = 0;   // that is this board's own page
    if (to == passed[n]) continue;
    if (passed[n]) setPass(n, 0);
    passed[n] = to && setPass(n, to) ? to : 0;
    if (passed[n]) Serial.printf("Port %d goes to %s\n", portOf(n), IPAddress(to).toString().c_str());
  }
  timerName(passed[0] != 0);
}

struct __attribute__((packed)) News { char tag[4]; uint16_t places; };   // bit n = place n can be reached

void swapNews() {
  News m;
  while (int size = news.parsePacket()) {
    int got = news.read((uint8_t *)&m, sizeof m);
    IPAddress from = news.remoteIP(), us = WiFi.AP.localIP();
    if (size != sizeof m || got != sizeof m || memcmp(m.tag, "PRP1", 4)) continue;
    if (!sharing || from[0] != us[0] || from[1] != us[1] || from[2] != us[2]) continue;   // only from our own side
    for (int n = 0; n < PLACES; n++) {
      if (m.places >> n & 1) told[n] = {(uint32_t)from, upSeconds()};
      else if (told[n].ip == (uint32_t)from) told[n].at = -1;
    }
  }
  static uint32_t lastSent = 0;
  if (!parentIsPip || !sharing || millis() - lastSent < 10000) return;
  lastSent = millis();
  m = {{'P', 'R', 'P', '1'}, (uint16_t)(1 << REPEATER_NUMBER)};
  for (int n = 0; n < PLACES; n++) if (passed[n]) m.places |= 1 << n;
  if (news.beginPacket(WiFi.STA.gatewayIP(), NEWS_PORT)) { news.write((uint8_t *)&m, sizeof m); news.endPacket(); }
}

// ---------- Sharing ----------

void stopSharing() {
  if (!sharing) return;
  stopPassing();
  WiFi.AP.enableNAPT(false);
  WiFi.AP.end();
  sharing = false;
  quietSince = millis();
  Serial.println("Stopped sharing");
}

bool startSharing() {
  int hop = myHop();
  IPAddress gateway(10, 77, hop, 1), mask(255, 255, 255, 0);
  // Each repeater hands out its own block of addresses, so a device that moves can't clash with one already here.
  IPAddress first(10, 77, hop, REPEATER_NUMBER * 16), dns = WiFi.STA.dnsIP();
  if (dns == IPAddress(0, 0, 0, 0)) dns = WiFi.STA.gatewayIP();
  // One radio, so this side always uses the same channel as the side towards the house.
  sharing = WiFi.AP.begin() && WiFi.AP.config(gateway, gateway, mask, first, dns)
            && WiFi.AP.create(WIFI_SSID, WIFI_PASSWORD, WiFi.channel(), 0, MAX_DEVICES)
            && WiFi.AP.waitStatusBits(ESP_NETIF_STARTED_BIT, 2000) && WiFi.AP.enableNAPT(true);
  if (!sharing) WiFi.AP.end();
  sharedHop = hop;
  Serial.printf(sharing ? "Sharing Wi-Fi, %d from the house\n" : "Could not share, %d from the house\n", hop);
  return sharing;
}

void updateWifi() {
  uint32_t now = millis();
  if (WiFi.STA.connected() && WiFi.STA.hasIP()) {
    lastOnline = now;
    int hop = myHop();
    if (sharing && hop == sharedHop) return;
    stopSharing();                      // the one above us moved: start again with the right addresses
    parentIsPip = hop > 1;
    if (parentIsPip) rememberPip(parent);
    if (hop <= maxHops() && (!parentIsPip || mayJoinPip((now - quietSince) / 1000)) && startSharing()) return;
    WiFi.disconnect();                  // too far out, too soon, or sharing failed: look again in a while
    lastTry = now;
    return;
  }
  if (sharing) {
    if (now - lastOnline < (uint32_t)lostSec() * 1000) {   // a short dropout: same link again, keep sharing
      if (now - lastTry >= RELINK_MS) { lastTry = now; joinParent(); }
      return;
    }
    stopSharing();
  }
  if (now - lastOnline > STUCK_MS) ESP.restart();          // nobody is there to unplug it
  if (now - lastTry >= SEARCH_MS) {
    if (chooseParent()) joinParent();
    lastTry = millis();
  }
}

// ---------- The light: blinks once per bar of signal, for finding a good outlet ----------

void updateLight() {
  static uint8_t shown = 255;
  uint32_t t = millis() % 4000;
  uint8_t level;
  if (!sharing) level = t % 2000 < 1000 ? 12 : 0;                       // slow: still looking
  else if (t < 2400) level = t / 300 % 2 == 0 && (int)(t / 600) < signalBars(WiFi.RSSI()) ? 60 : 0;
  else level = passed[0] ? 6 : 0;                                       // a glow in between: the timer is on it
  if (level == shown) return;
  shown = level;
#ifdef LIGHT_PIN                        // a board with a plain light, such as the Vision Master E213
  analogWrite(LIGHT_PIN, LIGHT_ON_LEVEL ? level : 255 - level);
#elif defined(RGB_BUILTIN)
  rgbLedWrite(RGB_BUILTIN, 0, 0, level);
#endif
}

// ---------- Its page, and Pip's friend link (buddy/PIP-LINK.md) ----------

bool sameText(const String &a, const String &b) {   // takes the same time however much matches
  if (!b.length() || a.length() != b.length()) return false;
  uint8_t wrong = 0;
  for (size_t i = 0; i < a.length(); i++) wrong |= a[i] ^ b[i];
  return !wrong;
}

bool signedIn() {
  if (server.authenticate("admin", PAGE_PASSWORD)) return true;
  server.requestAuthentication(DIGEST_AUTH, "Pip repeater");
  return false;
}

const char *BARS[] = {"", "very weak", "weak", "good", "strong"};

void handlePage() {
  if (!signedIn()) return;
  String h = F("<!DOCTYPE html><html lang=en><meta charset=utf-8><meta name=viewport content='width=device-width'>"
               "<meta http-equiv=refresh content=15><title>Pip repeater</title><style>body{font:17px system-ui;max-width:32rem;"
               "margin:2rem auto;padding:0 1rem;background:#eaf4fb;color:#1c3444}dt{color:#4b6675;margin-top:1rem}dd{margin:0;"
               "font-weight:600;overflow-wrap:anywhere}button{font:inherit;padding:.6rem 1rem;margin-top:1.5rem}</style>");
  int dbm = WiFi.RSSI();
  h += "<h1>Pip repeater " + String(REPEATER_NUMBER) + "</h1><dl><dt>Signal it receives</dt><dd>" + BARS[signalBars(dbm)] + " (" + dbm + " dBm)</dd>";
  h += "<dt>Joined to</dt><dd>" + String(parentIsPip ? "another Pip repeater" : "the house Wi-Fi") + ", as " + WiFi.localIP().toString() + "</dd>";
  if (timerKnown) {
    h += "<dt>Watering timer</dt><dd>";
    if (timerHere) h += String(passed[0] ? "connected here, " : "joining, ") + BARS[signalBars(timerSignal)] + " (" + timerSignal + " dBm)";
    else h += passed[0] ? "connected through another repeater" : "not on this repeater";
    h += "</dd>";
  }
  h += "<dt>Devices on it</dt><dd>" + String(WiFi.softAPgetStationNum()) + "</dd>";
  h += "<dt>Gadget detector</dt><dd>" + String(Gadgets::on() ? "listening" : "off, or starting") + "</dd>";
  h += "<dt>Running for</dt><dd>" + String(upSeconds() / 60) + " minutes, " + ESP.getFreeHeap() / 1024 + " KB free (lowest " + ESP.getMinFreeHeap() / 1024 + ")</dd>";
  h += "<dt>Pip</dt><dd>" + (pipKey.length() ? "shared. Friend key: " + pipKey : String("not shared")) + "</dd></dl>";
  h += "<button onclick=\"fetch('/share',{method:'POST',headers:{'X-Repeater':'1'}}).then(()=>location.reload())\">";
  h += String(pipKey.length() ? "Stop sharing with Pip" : "Share with Pip") + "</button></html>";
  server.sendHeader("Cache-Control", "no-store");
  server.sendHeader("X-Frame-Options", "DENY");
  server.send(200, "text/html; charset=utf-8", h);
}

void handleShare() {                    // the header stops other web pages from pressing the button
  if (!signedIn()) return;
  if (server.header("X-Repeater") != "1") { server.send(403, "text/plain", "Missing header"); return; }
  String key;
  if (!pipKey.length()) for (int i = 0; i < 4; i++) { char b[9]; snprintf(b, sizeof b, "%08lx", (unsigned long)esp_random()); key += b; }
  if (store.putString("pip", key) != key.length()) { server.send(500, "text/plain", "Could not save"); return; }
  pipKey = key;
  server.send(200, "text/plain", "ok");
}

bool pipAllowed() {
  server.sendHeader("Cache-Control", "no-store");
  if (sameText(server.header("X-Pip-Key"), pipKey)) return true;
  server.send(403, "text/plain", "Not allowed");
  return false;
}

void handlePipLink() {
  if (!pipAllowed()) return;
  String say = "Repeater " + String(REPEATER_NUMBER) + (passed[0] ? " is passing Wi-Fi to the watering timer" : " is passing on the Wi-Fi");
  server.send(200, "application/json", "{\"pip\":1,\"on\":true,\"say\":\"" + say + "\"}");
}

// ---------- Start ----------

void setup() {
  Serial.begin(115200);
  unsigned b[6];
  timerKnown = sscanf(TIMER_MAC, "%x:%x:%x:%x:%x:%x", &b[0], &b[1], &b[2], &b[3], &b[4], &b[5]) == 6;
  for (int i = 0; i < 6 && timerKnown; i++) timerMac[i] = b[i];
  for (Behind &t : told) t.at = -1;
  store.begin("repeater");
  pipKey = store.getString("pip", "");

  String name = "pip-repeater-" + String(REPEATER_NUMBER);
  WiFi.persistent(false);
  WiFi.setAutoReconnect(false);         // updateWifi() does this itself
  WiFi.setHostname(name.c_str());
  WiFi.mode(WIFI_STA);
  WiFi.setSleep(true);                  // the chip insists on this when Bluetooth is on too
  quietSince = millis();
  lastTry = quietSince - SEARCH_MS;
  if (mdns_init() != ESP_OK || mdns_hostname_set(name.c_str()) != ESP_OK) Serial.println("Names did not start");
  news.begin(NEWS_PORT);

  static const char *headers[] = {"X-Pip-Key", "X-Repeater"};
  server.collectHeaders(headers, 2);
  server.on("/", HTTP_GET, handlePage);
  server.on("/share", HTTP_POST, handleShare);
  server.on("/pip-link", HTTP_GET, handlePipLink);
  server.on("/pip-gadgets", HTTP_GET, []() { if (pipAllowed()) server.send(200, "application/json", Gadgets::json()); });
  server.begin();
  Gadgets::begin(true);                 // starts a minute from now, once the Wi-Fi is up
}

void loop() {
  updateWifi();
  server.handleClient();
  swapNews();
  updateLight();
  static uint32_t lastPass = 0, lastNote = 0;
  if (sharing && millis() - lastPass >= 1000) { lastPass = millis(); updatePassing(); }
  if (millis() - lastNote >= 10000) {
    lastNote = millis();
    Serial.printf("wifi %s, signal %d dBm, devices %d, timer %s, free %lu\n", sharing ? "shared" : "searching", (int)WiFi.RSSI(),
                  sharing ? (int)WiFi.softAPgetStationNum() : 0, passed[0] ? "yes" : "no", (unsigned long)ESP.getFreeHeap());
  }
  delay(2);
}
