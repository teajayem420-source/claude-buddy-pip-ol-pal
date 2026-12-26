// Pip's gadget detector. The scanning, logging and Pip's words are written for Pip; what each gadget
// looks like over the air comes from SquachWatch-CYD's signatures.cpp (GPL-3.0, see LICENSE-GPL-3.0.txt).
#include "detect.h"
#include "signatures.h"
#include <WiFi.h>
#include <esp_wifi.h>
#include <BLE.h>
#include <freertos/FreeRTOS.h>
#include <freertos/queue.h>

namespace {

struct Hit {
  uint8_t mac[6];
  DetectionType type;
  int8_t rssi;
  uint8_t ch;
  bool ble;
  uint8_t owner;
  char what[28];
};

QueueHandle_t hitQ = nullptr;
const int MAX_LOG = 40;
Catch logBuf[MAX_LOG];
int logN = 0;
uint32_t totalCatches = 0;
const int MAX_ALERTS = 6;
Catch alertQ[MAX_ALERTS];
int alertN = 0;
bool scanning = true;
volatile uint8_t curCh = 1;
uint32_t lastHop = 0, lastBleStart = 0;
bool bleOk = false;

void copyLabel(char *dst, size_t n, const char *a, const char *b = nullptr) {
  if (!a) a = "";
  if (b && *b) snprintf(dst, n, "%s %s", a, b); else snprintf(dst, n, "%s", a);
  for (char *p = dst; *p; p++) if ((uint8_t)*p < 32 || (uint8_t)*p > 126) *p = '?';
}

// Callbacks run in the Wi-Fi and Bluetooth tasks: they only queue hits, and skip repeats
// of the same device seen in the last two seconds so a chatty camera can't fill the queue.
volatile uint32_t repeatMs = 2000;               // the radar wants to hear repeats much sooner
void (*hitHook)(const uint8_t *, DetectionType, int8_t) = nullptr;
struct Recent { uint8_t mac[6]; uint8_t type; uint32_t t; };
Recent recentW[12], recentB[12];
bool seenRecently(Recent *r, const uint8_t *mac, DetectionType t) {
  uint32_t now = millis(); int old = 0;
  for (int i = 0; i < 12; i++) {
    if (r[i].type == (uint8_t)t && !memcmp(r[i].mac, mac, 6) && now - r[i].t < repeatMs) return true;
    if (r[i].t < r[old].t) old = i;
  }
  memcpy(r[old].mac, mac, 6); r[old].type = (uint8_t)t; r[old].t = now;
  return false;
}

void push(Recent *r, const uint8_t *mac, DetectionType t, int8_t rssi, uint8_t ch, bool ble, const char *what, uint8_t owner = 0) {
  if (t == DetectionType::UNKNOWN || !Detect::logged(t) || !hitQ) return;
  if (seenRecently(r, mac, t)) return;
  Hit h; memcpy(h.mac, mac, 6); h.type = t; h.rssi = rssi; h.ch = ch; h.ble = ble; h.owner = owner;
  copyLabel(h.what, sizeof(h.what), what);
  xQueueSend(hitQ, &h, 0);
}

// ---------- Wi-Fi ----------
// Fake networks: one name broadcast by two access points that disagree about having a password.
struct NetSeen { uint32_t hash; uint8_t bssid[6]; bool priv; uint32_t t; };
NetSeen nets[24];
uint32_t fnv(const char *s) { uint32_t h = 2166136261u; while (*s) { h ^= (uint8_t)*s++; h *= 16777619u; } return h; }

void checkTwin(const char *ssid, const uint8_t *bssid, bool priv, int8_t rssi, uint8_t ch) {
  if (!*ssid) return;
  uint32_t h = fnv(ssid), now = millis(); int old = 0;
  for (int i = 0; i < 24; i++) {
    if (nets[i].hash == h && nets[i].t && now - nets[i].t < 120000) {
      if (memcmp(nets[i].bssid, bssid, 6) && nets[i].priv != priv) push(recentW, bssid, DetectionType::EVILTWIN, rssi, ch, false, ssid);
      if (!memcmp(nets[i].bssid, bssid, 6)) nets[i].t = now;
      return;
    }
    if (nets[i].t < nets[old].t) old = i;
  }
  nets[old].hash = h; memcpy(nets[old].bssid, bssid, 6); nets[old].priv = priv; nets[old].t = now;
}

// Floods that knock devices off Wi-Fi: lots of "disconnect" frames in 3 seconds.
struct Kicker { uint8_t mac[6]; uint16_t n; };
Kicker kick[4]; uint16_t kickBroadcast = 0; uint32_t kickWindow = 0;
void countDeauth(const uint8_t *tx, const uint8_t *rx, int8_t rssi, uint8_t ch) {
  uint32_t now = millis();
  if (now - kickWindow > 3000) { kickWindow = now; kickBroadcast = 0; memset(kick, 0, sizeof(kick)); }
  bool bcast = rx[0] == 0xFF && rx[1] == 0xFF;
  if (bcast && ++kickBroadcast == 24) push(recentW, tx, DetectionType::DEAUTH, rssi, ch, false, "many senders");
  int slot = -1;
  for (int i = 0; i < 4; i++) if (kick[i].n && !memcmp(kick[i].mac, tx, 6)) { slot = i; break; }
  if (slot < 0) for (int i = 0; i < 4; i++) if (!kick[i].n) { slot = i; memcpy(kick[i].mac, tx, 6); break; }
  if (slot < 0) return;
  kick[slot].n++;
  if (kick[slot].n == 12 || (bcast && kick[slot].n == 6)) push(recentW, tx, DetectionType::DEAUTH, rssi, ch, false, "");
}

// Up to three senders on your own Wi-Fi that the house map listens for: their last 16 signals.
struct Follow { bool on; uint8_t mac[6]; uint8_t n; int8_t rssi[16]; uint32_t t[16]; };
Follow followBuf[3]; volatile bool following = false; portMUX_TYPE followLock = portMUX_INITIALIZER_UNLOCKED;
void noteFollow(const uint8_t *tx, int8_t rssi) {
  portENTER_CRITICAL(&followLock);
  for (auto &x : followBuf) if (x.on && !memcmp(x.mac, tx, 6)) { int i = x.n++ % 16; x.rssi[i] = rssi; x.t[i] = millis() | 1; }
  portEXIT_CRITICAL(&followLock);
}

void onWifi(void *buf, wifi_promiscuous_pkt_type_t type) {
  if (type != WIFI_PKT_MGMT && type != WIFI_PKT_DATA) return;
  const wifi_promiscuous_pkt_t *p = (const wifi_promiscuous_pkt_t *)buf;
  const uint8_t *f = p->payload;
  int len = p->rx_ctrl.sig_len; if (len > 4) len -= 4;   // drop the checksum
  if (len < 24) return;
  int8_t rssi = p->rx_ctrl.rssi; uint8_t ch = p->rx_ctrl.channel;
  uint8_t ftype = (f[0] >> 2) & 3, sub = f[0] >> 4;
  const uint8_t *a1 = f + 4, *a2 = f + 10, *a3 = f + 16;
  if (following && (ftype == 0 || !(f[1] & 0x02))) noteFollow(a2, rssi);   // only straight from its own antenna, not passed on by the router

  if (ftype == 0 && (sub == 8 || sub == 5)) {   // beacon or probe response: an access point
    if (len < 36) return;
    bool priv = f[34] & 0x10;
    char ssid[33] = ""; bool remoteId = false;
    for (int i = 36; i + 2 <= len;) {
      uint8_t id = f[i], l = f[i + 1];
      if (i + 2 + l > len) break;
      if (id == 0 && l <= 32) { memcpy(ssid, f + i + 2, l); ssid[l] = 0; }
      if (id == 221 && l >= 4 && f[i + 2] == 0xFA && f[i + 3] == 0x0B && f[i + 4] == 0xBC && f[i + 5] == 0x0D) remoteId = true;
      i += 2 + l;
    }
    for (char *c = ssid; *c; c++) if ((uint8_t)*c < 32 || (uint8_t)*c > 126) *c = '?';
    if (sub == 8) {
      char pn[24];
      if (pwnagotchiName(f, (uint32_t)len, pn, sizeof(pn))) { char w[28]; snprintf(w, sizeof(w), "Pwnagotchi %s", pn); push(recentW, a3, DetectionType::HACKER, rssi, ch, false, w); }
    }
    if (remoteId) push(recentW, a3, DetectionType::DRONE, rssi, ch, false, "Remote ID");
    DetectionType t = lookupSsid(ssid);
    if (t != DetectionType::UNKNOWN) { const char *v = ssidVendorName(ssid); push(recentW, a3, t, rssi, ch, false, v ? v : ssid); }
    else {
      t = lookupOui(a3);
      if (t != DetectionType::UNKNOWN) { char w[28]; copyLabel(w, sizeof(w), ouiVendor(a3), ssid); push(recentW, a3, t, rssi, ch, false, w); }
    }
    if (sub == 8) checkTwin(ssid, a3, priv, rssi, ch);
  } else if (ftype == 0 && sub == 4) {           // probe request: a device looking for its network
    if (a2[0] & 0x02) return;                    // made-up (private) address: tells us nothing
    DetectionType t = lookupOui(a2);
    if (t != DetectionType::UNKNOWN) push(recentW, a2, t, rssi, ch, false, ouiVendor(a2));
  } else if (ftype == 0 && (sub == 12 || sub == 10)) {
    countDeauth(a2, a1, rssi, ch);
  } else if (ftype == 2) {                       // data: a device talking on a network
    if (a2[0] & 0x02) return;
    DetectionType t = lookupOui(a2);
    if (t != DetectionType::UNKNOWN) push(recentW, a2, t, rssi, ch, false, ouiVendor(a2));
  }
}

// ---------- Bluetooth ----------
void onBle(const BLEAdvertisedDevice &d) {
  const uint8_t *pl = d.getPayload(); size_t n = d.getPayloadLength();
  if (!pl || !n) return;
  uint8_t len = n > 255 ? 255 : (uint8_t)n;
  uint8_t mac[6]; d.getAddress().toEspBdAddr(mac);
  int8_t rssi = d.getRSSI();
  char name[30] = "";
  if (d.haveName()) copyLabel(name, sizeof(name), d.getName().c_str());

  uint8_t st = 0, fr = airTagFrame(pl, len, &st);
  if (isAirTagPayload(pl, len) || isAirTagPairingPayload(pl, len)) {
    uint8_t owner = fr == 0x02 ? 1 : fr == 0x19 ? 2 : 0;
    push(recentB, mac, DetectionType::AIRTAG, rssi, 0, true, owner == 2 ? "away from owner" : owner == 1 ? "with owner" : "Find My", owner);
    return;
  }
  if (isAxonBwcPayload(pl, len)) { push(recentB, mac, DetectionType::AXON, rssi, 0, true, "body camera"); return; }
  if (fmdnFrameType(pl, len)) { push(recentB, mac, DetectionType::GOOGLE_TAG, rssi, 0, true, "Find Hub"); return; }

  // walk the advert's pieces: service lists, service data, maker data
  for (uint8_t i = 0; i + 1 < len;) {
    uint8_t l = pl[i]; if (!l || i + 1 + l > len) break;
    uint8_t ty = pl[i + 1]; const uint8_t *v = pl + i + 2; uint8_t vl = l - 1;
    if (ty == 0x02 || ty == 0x03) {
      for (uint8_t k = 0; k + 1 < vl; k += 2) {
        uint16_t u = v[k] | (v[k + 1] << 8);
        DetectionType t = lookupUuid(u);
        if (t != DetectionType::UNKNOWN) { const char *nm = uuidName(u); push(recentB, mac, t, rssi, 0, true, nm ? nm : name); return; }
      }
    } else if (ty == 0x16 && vl >= 2) {
      uint16_t u = v[0] | (v[1] << 8);
      if (u == 0xFFFA) { push(recentB, mac, DetectionType::DRONE, rssi, 0, true, "Remote ID"); return; }
      DetectionType t = lookupUuid(u);
      if (t != DetectionType::UNKNOWN) { const char *nm = uuidName(u); push(recentB, mac, t, rssi, 0, true, nm ? nm : name); return; }
    } else if (ty == 0xFF && vl >= 2) {
      if (isIBeacon(v, vl)) { push(recentB, mac, DetectionType::IBEACON, rssi, 0, true, "shop beacon"); return; }
      if (isHomePodSiri(v, vl)) { push(recentB, mac, DetectionType::LISTENER, rssi, 0, true, "HomePod"); return; }
      uint16_t id = v[0] | (v[1] << 8);
      DetectionType t = lookupMfgId(id);
      if (t == DetectionType::AIRTAG) t = DetectionType::UNKNOWN;   // Apple's code alone is every iPhone; real tags were caught above
      if (t != DetectionType::UNKNOWN) { const char *nm = mfgIdName(id); push(recentB, mac, t, rssi, 0, true, nm ? nm : name); return; }
    }
    i += 1 + l;
  }
  if (*name) {
    DetectionType t = lookupBtName(name);
    if (t == DetectionType::UNKNOWN && (isBareSerialName(name) || isFlockFsName(name))) t = DetectionType::FLOCK;
    if (t != DetectionType::UNKNOWN) { push(recentB, mac, t, rssi, 0, true, name); return; }
  }
  if (d.getAddress().type() == BTAddress::Public) {   // a fixed address: the maker's prefix means something
    DetectionType t = lookupOui(mac);
    if (t != DetectionType::UNKNOWN) push(recentB, mac, t, rssi, 0, true, ouiVendor(mac));
  }
}

void startPromisc() {
  wifi_promiscuous_filter_t flt = { .filter_mask = WIFI_PROMIS_FILTER_MASK_MGMT | WIFI_PROMIS_FILTER_MASK_DATA };
  esp_wifi_set_promiscuous_filter(&flt);
  esp_wifi_set_promiscuous_rx_cb(onWifi);
  esp_wifi_set_promiscuous(true);
}

void addToLog(const Hit &h) {
  if (hitHook) hitHook(h.mac, h.type, h.rssi);
  uint32_t now = millis();
  for (int i = 0; i < logN; i++) {
    Catch &c = logBuf[i];
    if (c.type == h.type && !memcmp(c.mac, h.mac, 6)) {
      c.rssi = h.rssi; c.last = now; c.hits++; if (h.owner) c.owner = h.owner;
      Catch keep = c; memmove(&logBuf[1], &logBuf[0], i * sizeof(Catch)); logBuf[0] = keep;   // most recent first
      return;
    }
  }
  if (logN < MAX_LOG) logN++;
  memmove(&logBuf[1], &logBuf[0], (logN - 1) * sizeof(Catch));
  Catch &c = logBuf[0];
  memcpy(c.mac, h.mac, 6); c.type = h.type; c.rssi = h.rssi; c.ch = h.ch; c.ble = h.ble; c.owner = h.owner;
  c.first = c.last = now; c.hits = 1; strlcpy(c.what, h.what, sizeof(c.what));
  totalCatches++;
  if (Detect::alarms(h.type) && alertN < MAX_ALERTS) alertQ[alertN++] = c;
}

}  // namespace

namespace Detect {

void begin(bool scanMode) {
  hitQ = xQueueCreate(32, sizeof(Hit));
  if (BLE.begin("")) {
    BLEScan s = BLE.getScan();
    s.setActiveScan(true);
    s.setInterval(100);
    s.setWindow(60);          // leaves the shared antenna time for Wi-Fi
    s.setFilterDuplicates(false);
    s.onResult(onBle);
    bleOk = true;
  }
  setScanMode(scanMode);
}

void setScanMode(bool scanMode) {
  scanning = scanMode;
  esp_wifi_set_promiscuous(false);
  if (scanning) {
    WiFi.setAutoReconnect(false);
    WiFi.disconnect(false, false);
  } else {
    WiFi.setAutoReconnect(true);
    WiFi.reconnect();
  }
  startPromisc();
}

bool wifiOn = true;
void quiet(int level, bool wifi) {
  if (bleOk) {                                   // a scan picks up new timings when it restarts
    BLEScan s = BLE.getScan(); s.stop(); s.clearResults();
    s.setInterval(level == 2 ? 1000 : 100); s.setWindow(level == 2 ? 120 : 60);
  }
  if (wifi == wifiOn) return;
  wifiOn = wifi;
  if (!wifi) { esp_wifi_set_promiscuous(false); WiFi.setAutoReconnect(false); WiFi.disconnect(false, false); WiFi.mode(WIFI_OFF); }
  else WiFi.mode(WIFI_STA);                      // the caller joins the network and picks the scan mode again
}

void loop() {
  uint32_t now = millis();
  if (!wifiOn) {}                                // nothing to tune
  else if (scanning && now - lastHop > 260) {   // Scan mode: visit every channel about every 3.5 s
    lastHop = now;
    curCh = curCh % 13 + 1;
    esp_wifi_set_channel(curCh, WIFI_SECOND_CHAN_NONE);
  } else if (!scanning) {
    uint8_t p; wifi_second_chan_t s; esp_wifi_get_channel(&p, &s); curCh = p;
  }
  if (bleOk) {   // short scans, restarted, so the library's result list never grows
    BLEScan s = BLE.getScan();
    if (!s.isScanning() && now - lastBleStart > 300) { s.clearResults(); s.start(8000); lastBleStart = now; }
  }
  Hit h;
  while (hitQ && xQueueReceive(hitQ, &h, 0) == pdTRUE) addToLog(h);
}

void radar(void (*hook)(const uint8_t *, DetectionType, int8_t)) { hitHook = hook; repeatMs = hook ? 150 : 2000; }
void follow(int slot, const uint8_t *mac) {
  portENTER_CRITICAL(&followLock);
  Follow &x = followBuf[slot]; memset(&x, 0, sizeof(x)); if (mac) { memcpy(x.mac, mac, 6); x.on = true; }
  following = followBuf[0].on || followBuf[1].on || followBuf[2].on;
  portEXIT_CRITICAL(&followLock);
}
bool followed(int slot, uint32_t withinMs, int &rssi) {
  Follow x; portENTER_CRITICAL(&followLock); x = followBuf[slot]; portEXIT_CRITICAL(&followLock);
  int8_t v[16]; int n = 0; uint32_t now = millis(); for (int i = 0; i < 16; i++) if (x.t[i] && now - x.t[i] <= withinMs) v[n++] = x.rssi[i];
  if (n < 2) return false;
  for (int i = 1; i < n; i++) for (int j = i; j && v[j] < v[j - 1]; j--) { int8_t k = v[j]; v[j] = v[j - 1]; v[j - 1] = k; }
  rssi = v[n / 2]; return true;
}
int count() { return logN; }
const Catch &at(int i) { return logBuf[i]; }
uint32_t total() { return totalCatches; }
uint8_t channel() { return curCh; }
int nearbyNow(uint32_t withinMs) { int n = 0; uint32_t now = millis(); for (int i = 0; i < logN; i++) if (now - logBuf[i].last < withinMs) n++; return n; }
bool popAlert(Catch &out) {
  if (!alertN) return false;
  out = alertQ[0]; memmove(&alertQ[0], &alertQ[1], (alertN - 1) * sizeof(Catch)); alertN--;
  return true;
}

// Pip's own words for everything he can find.
const char *typeLabel(DetectionType t) {
  switch (t) {
    case DetectionType::FLOCK:       return "FLOCK CAMERA";
    case DetectionType::AXON:        return "BODY CAMERA";
    case DetectionType::META:        return "CAMERA GLASSES";
    case DetectionType::SKIMMER:     return "CARD SKIMMER";
    case DetectionType::RAVEN:       return "GUNSHOT MIC";
    case DetectionType::AIRTAG:      return "AIRTAG";
    case DetectionType::DRONE:       return "DRONE";
    case DetectionType::ALPR:        return "PLATE READER";
    case DetectionType::CAMERA:      return "CAMERA";
    case DetectionType::SAMSUNG_TAG: return "SMARTTAG";
    case DetectionType::GOOGLE_TAG:  return "FIND HUB TAG";
    case DetectionType::TILE:        return "TILE";
    case DetectionType::RING:        return "RING CAMERA";
    case DetectionType::DEAUTH:      return "WI-FI KICKER";
    case DetectionType::EVILTWIN:    return "FAKE WI-FI";
    case DetectionType::IBEACON:     return "SHOP BEACON";
    case DetectionType::HACKER:      return "HACKER GADGET";
    case DetectionType::LISTENER:    return "SMART SPEAKER";
    default:                         return "GADGET";
  }
}

const char *pipLine(DetectionType t) {
  switch (t) {
    case DetectionType::FLOCK:       return "a plate camera is watching the road";
    case DetectionType::AXON:        return "a body camera is nearby";
    case DetectionType::META:        return "someone's glasses can film";
    case DetectionType::SKIMMER:     return "careful where you swipe!";
    case DetectionType::RAVEN:       return "a street mic is listening";
    case DetectionType::AIRTAG:      return "an AirTag is close by";
    case DetectionType::DRONE:       return "something's flying up there";
    case DetectionType::ALPR:        return "a plate reader is here";
    case DetectionType::CAMERA:      return "I spy a camera";
    case DetectionType::SAMSUNG_TAG: return "a SmartTag is close by";
    case DetectionType::GOOGLE_TAG:  return "a tracker tag is close by";
    case DetectionType::TILE:        return "a Tile is close by";
    case DetectionType::RING:        return "a doorbell camera sees us";
    case DetectionType::DEAUTH:      return "someone's kicking phones off Wi-Fi!";
    case DetectionType::EVILTWIN:    return "that Wi-Fi is pretending!";
    case DetectionType::IBEACON:     return "a shop beacon says hi";
    case DetectionType::HACKER:      return "a hacker gadget is here";
    case DetectionType::LISTENER:    return "a speaker with ears";
    default:                         return "I found something";
  }
}

uint32_t typeColor(DetectionType t) {
  switch (t) {
    case DetectionType::FLOCK: case DetectionType::ALPR: case DetectionType::RAVEN: return 0xe8605a;
    case DetectionType::AXON:                                                       return 0x4fa3e0;
    case DetectionType::META: case DetectionType::CAMERA: case DetectionType::RING:  return 0xf2a541;
    case DetectionType::SKIMMER: case DetectionType::DEAUTH: case DetectionType::EVILTWIN: case DetectionType::HACKER: return 0xd65cd6;
    case DetectionType::DRONE:                                                      return 0x7ae0ff;
    case DetectionType::AIRTAG: case DetectionType::SAMSUNG_TAG: case DetectionType::GOOGLE_TAG: case DetectionType::TILE: return 0xf5d547;
    default:                                                                        return 0x9dff7a;
  }
}

// Like SquachWatch on a watch: trackers and doorbells are logged without an alarm (they're everywhere),
// shop beacons and smart speakers are ignored. Everything else makes Pip shout.
bool alarms(DetectionType t) {
  switch (t) {
    case DetectionType::AIRTAG: case DetectionType::SAMSUNG_TAG: case DetectionType::GOOGLE_TAG:
    case DetectionType::TILE: case DetectionType::RING: return false;
    default: return logged(t);
  }
}
bool logged(DetectionType t) {
  return t != DetectionType::UNKNOWN && t != DetectionType::IBEACON && t != DetectionType::LISTENER && t != DetectionType::LORAWAN && t != DetectionType::MINE;
}

}  // namespace Detect
