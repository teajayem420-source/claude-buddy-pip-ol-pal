// See gadget_listen.h. The matching is the same as the watch's detect.cpp.
#include "gadget_listen.h"
#include "signatures.h"
#include <WiFi.h>
#include <esp_wifi.h>
#include <esp_system.h>
#include <freertos/queue.h>
#include <freertos/semphr.h>

namespace {

struct Hit {
  uint8_t mac[6];
  DetectionType type;
  Confidence conf;
  int8_t rssi;
  bool ble;
  char what[28];
};
struct Entry { Hit h; uint32_t first, last; };

const int MAX_LOG = 32;
const uint32_t KEEP_MS = 3600000;                            // one hour
const uint32_t WIFI_EVERY_MS = 30000, WIFI_FOR_MS = 5000;    // short turns keep the chip cool and the web page quick
const uint32_t BLE_EVERY_MS = 60000, BLE_FOR_MS = 20000;
Entry logBuf[MAX_LOG];
int logN = 0;
QueueHandle_t hitQ = nullptr;
SemaphoreHandle_t logLock = nullptr;
volatile bool running = false;
bool ownBle = false, crashed = false;

const char *typeName(DetectionType t) {   // the names desktop Pip uses
  static const char *N[] = {"UNKNOWN", "FLOCK", "AXON", "META", "SKIMMER", "RAVEN", "AIRTAG", "DRONE", "ALPR", "CAMERA", "SAMSUNG_TAG",
                            "GOOGLE_TAG", "TILE", "RING", "DEAUTH", "EVILTWIN", "IBEACON", "HACKER", "LORAWAN", "MINE", "LISTENER"};
  static_assert(sizeof(N) / sizeof(N[0]) == (int)DetectionType::COUNT, "one name per type");
  return (int)t < (int)DetectionType::COUNT ? N[(int)t] : N[0];
}
bool wanted(DetectionType t) {
  return t != DetectionType::UNKNOWN && t != DetectionType::IBEACON && t != DetectionType::LISTENER && t != DetectionType::LORAWAN && t != DetectionType::MINE;
}

void copyLabel(char *dst, size_t n, const char *a, const char *b = nullptr) {
  if (!a) a = "";
  if (b && *b) snprintf(dst, n, "%s %s", a, b); else snprintf(dst, n, "%s", a);
  for (char *p = dst; *p; p++) if ((uint8_t)*p < 32 || (uint8_t)*p > 126) *p = '?';
}

// The radio tasks only queue hits, and skip repeats of the same device within two seconds.
struct Recent { uint8_t mac[6]; uint8_t type; uint32_t t; };
Recent recentW[12], recentB[12];   // one per radio task, so they need no lock
bool seenRecently(Recent *r, const uint8_t *mac, DetectionType t) {
  uint32_t now = millis();
  int old = 0;
  for (int i = 0; i < 12; i++) {
    if (r[i].type == (uint8_t)t && !memcmp(r[i].mac, mac, 6) && now - r[i].t < 2000) return true;
    if (now - r[i].t > now - r[old].t) old = i;
  }
  memcpy(r[old].mac, mac, 6); r[old].type = (uint8_t)t; r[old].t = now;
  return false;
}
void push(Recent *r, const uint8_t *mac, DetectionType t, int8_t rssi, uint8_t, bool ble, const char *what, Confidence conf = Confidence::HIGH_CONF) {
  if (!wanted(t) || !hitQ || seenRecently(r, mac, t)) return;
  Hit h;
  memcpy(h.mac, mac, 6); h.type = t; h.conf = conf; h.rssi = rssi; h.ble = ble;
  copyLabel(h.what, sizeof(h.what), what);
  xQueueSend(hitQ, &h, 0);
}

// ---------- Wi-Fi: only the home network's own channel, so the board never leaves it ----------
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

// Makers' prefixes: most frames come from the same few devices, so remember the ones that match nothing.
uint32_t dull[32];
DetectionType maker(const uint8_t *mac, Confidence &conf) {
  uint32_t k = (uint32_t)mac[0] << 16 | mac[1] << 8 | mac[2], &slot = dull[(mac[0] ^ mac[1] * 7 ^ mac[2] * 31) & 31];
  if (slot == (k | 0x1000000)) return DetectionType::UNKNOWN;
  DetectionType t = lookupOui(mac, &conf);
  if (t == DetectionType::UNKNOWN) slot = k | 0x1000000;
  return t;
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
      Confidence cf = Confidence::HIGH_CONF;
      t = maker(a3, cf);
      if (t != DetectionType::UNKNOWN) { char w[28]; copyLabel(w, sizeof(w), ouiVendor(a3), ssid); push(recentW, a3, t, rssi, ch, false, w, cf); }
    }
    if (sub == 8) checkTwin(ssid, a3, priv, rssi, ch);
  } else if (ftype == 0 && sub == 4) {           // probe request: a device looking for its network
    if (a2[0] & 0x02) return;                    // made-up (private) address: tells us nothing
    Confidence cf = Confidence::HIGH_CONF;
    DetectionType t = maker(a2, cf);
    if (t != DetectionType::UNKNOWN) push(recentW, a2, t, rssi, ch, false, ouiVendor(a2), cf);
  } else if (ftype == 0 && (sub == 12 || sub == 10)) {
    countDeauth(a2, a1, rssi, ch);
  } else if (ftype == 2) {                       // data: a device talking on a network
    if (a2[0] & 0x02) return;
    Confidence cf = Confidence::HIGH_CONF;
    DetectionType t = maker(a2, cf);
    if (t != DetectionType::UNKNOWN) push(recentW, a2, t, rssi, ch, false, ouiVendor(a2), cf);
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
    push(recentB, mac, DetectionType::AIRTAG, rssi, 0, true, owner == 2 ? "away from owner" : owner == 1 ? "with owner" : "Find My");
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
    Confidence cf = Confidence::HIGH_CONF;
    DetectionType t = lookupOui(mac, &cf);
    if (t != DetectionType::UNKNOWN) push(recentB, mac, t, rssi, 0, true, ouiVendor(mac), cf);
  }
}


void onScanned(const BLEAdvertisedDevice &d) { Gadgets::hear(d); }

void add(const Hit &h) {
  uint32_t now = millis();
  xSemaphoreTake(logLock, portMAX_DELAY);
  int use = -1, old = 0;
  for (int i = 0; i < logN; i++) {
    if (logBuf[i].h.type == h.type && !memcmp(logBuf[i].h.mac, h.mac, 6)) { use = i; break; }
    if (now - logBuf[i].last > now - logBuf[old].last) old = i;
  }
  if (use < 0) {   // new: a free place, or the one heard longest ago
    use = logN < MAX_LOG ? logN++ : old;
    logBuf[use].first = now;
  } else if (now - logBuf[use].last > KEEP_MS) logBuf[use].first = now;
  logBuf[use].h = h;
  logBuf[use].last = now;
  xSemaphoreGive(logLock);
}

void listenTask(void *) {
  vTaskDelay(pdMS_TO_TICKS(60000));
  BLEScan scan;
  if (ownBle) {
    WiFi.setSleep(true);   // the chip needs this to share its one antenna between Wi-Fi and Bluetooth
    if (BLE.begin("")) {
      scan = BLE.getScan();
      if (scan) {
        scan.setActiveScan(false);   // only listen
        scan.setInterval(500);
        scan.setWindow(100);         // a fifth of the time, to leave room for Wi-Fi
        scan.setFilterDuplicates(false);
        scan.onResult(onScanned);
      }
    } else Serial.println("Gadget detector: Bluetooth did not start");
  }
  running = true;
  Serial.printf("Gadget detector: listening, free %lu\n", (unsigned long)ESP.getFreeHeap());
  uint32_t wifiAt = millis() - WIFI_EVERY_MS, bleAt = millis() - BLE_EVERY_MS;
  bool wifiOn = false;
  for (;;) {
    uint32_t now = millis();
    if (!wifiOn && now - wifiAt >= WIFI_EVERY_MS && WiFi.status() == WL_CONNECTED) {
      wifi_promiscuous_filter_t flt = {.filter_mask = WIFI_PROMIS_FILTER_MASK_MGMT | WIFI_PROMIS_FILTER_MASK_DATA};
      esp_wifi_set_promiscuous_filter(&flt);
      esp_wifi_set_promiscuous_rx_cb(onWifi);
      wifiOn = esp_wifi_set_promiscuous(true) == ESP_OK;
      wifiAt = now;
    } else if (wifiOn && now - wifiAt >= WIFI_FOR_MS) {
      esp_wifi_set_promiscuous(false);
      wifiOn = false;
    }
    if (scan && now - bleAt >= BLE_EVERY_MS && !scan.isScanning()) {
      scan.clearResults();   // short runs, so the stored list cannot fill memory
      scan.start(BLE_FOR_MS);
      bleAt = now;
    }
    Hit h;
    while (xQueueReceive(hitQ, &h, 0) == pdTRUE) add(h);
    vTaskDelay(pdMS_TO_TICKS(50));
  }
}

String quoted(const char *s) {   // labels hold plain letters only
  String r = "\"";
  for (; *s; s++) { if (*s == '"' || *s == '\\') r += '\\'; r += *s; }
  return r + "\"";
}

}  // namespace

namespace Gadgets {

void begin(bool ownBluetooth) {
#if GADGET_LISTEN
  esp_reset_reason_t why = esp_reset_reason();
  crashed = why == ESP_RST_PANIC || why == ESP_RST_INT_WDT || why == ESP_RST_TASK_WDT || why == ESP_RST_WDT;
  if (crashed) { Serial.println("Gadget detector: off, because the last restart was a crash"); return; }
  ownBle = ownBluetooth;
  hitQ = xQueueCreate(24, sizeof(Hit));
  logLock = xSemaphoreCreateMutex();
  if (!hitQ || !logLock || xTaskCreate(listenTask, "gadgets", 6144, nullptr, 1, nullptr) != pdPASS) Serial.println("Gadget detector: did not start");
#endif
}

bool on() { return running; }
void hear(const BLEAdvertisedDevice &d) { if (running) onBle(d); }

String json() {
  String out = String("{\"pip\":1,\"on\":") + (running ? "true" : "false") + ",\"crashed\":" + (crashed ? "true" : "false") + ",\"gadgets\":[";
  if (running) {
    static const char *CONF[] = {"LOW", "MED", "HIGH"};
    out.reserve(5000);
    xSemaphoreTake(logLock, portMAX_DELAY);
    uint32_t now = millis();
    bool any = false;
    for (int i = 0; i < logN; i++) {
      const Entry &e = logBuf[i];
      if (now - e.last > KEEP_MS) continue;
      char b[96];
      snprintf(b, sizeof(b), "%s{\"mac\":\"%02X:%02X:%02X:%02X:%02X:%02X\",\"type\":\"%s\",\"what\":", any ? "," : "",
               e.h.mac[0], e.h.mac[1], e.h.mac[2], e.h.mac[3], e.h.mac[4], e.h.mac[5], typeName(e.h.type));
      out += b;
      out += quoted(e.h.what);
      snprintf(b, sizeof(b), ",\"conf\":\"%s\",\"ble\":%s,\"rssi\":%d,\"age\":%lu,\"first\":%lu}", CONF[(int)e.h.conf],
               e.h.ble ? "true" : "false", e.h.rssi, (unsigned long)((now - e.last) / 1000), (unsigned long)((now - e.first) / 1000));
      out += b;
      any = true;
    }
    xSemaphoreGive(logLock);
  }
  return out + "]}";
}

}  // namespace Gadgets
