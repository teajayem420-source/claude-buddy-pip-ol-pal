#pragma once
// Wireless sensors: Bluetooth thermometers and sleeping ESP32 sensor nodes (ESP-NOW).
// Each of the 4 wireless slots is given one sensor's address on the web page.
// Included after the globals; uses lockState(), prefs, sensorTemp and sensorGood.
#include <WiFi.h>
#include <esp_now.h>
#include <esp_wifi.h>
#include "wireless_parse.h"
#if WIRELESS_BLE
#include <BLE.h>
#include "gadget_listen.h"
#endif

const int WIRELESS_SLOTS = 4, HEARD_MAX = 8;
const uint32_t WIRELESS_STALE_MS = 15UL * 60 * 1000;  // older than this = sensor fault
const int KIND_NODE = 1, KIND_BLE = 2;

struct Heard {
  char mac[18];      // "AA:BB:CC:DD:EE:FF", empty = unused
  int kind, rssi;
  WirelessReading r;
  uint32_t at;
};

// Written by the radio tasks, so guarded by a spinlock: they must never wait long.
portMUX_TYPE heardMux = portMUX_INITIALIZER_UNLOCKED;
Heard heard[HEARD_MAX];
char slotMac[WIRELESS_SLOTS][18];
Heard slotLast[WIRELESS_SLOTS];  // mac empty = nothing received yet

void formatMac(const uint8_t *m, char *out) {
  snprintf(out, 18, "%02X:%02X:%02X:%02X:%02X:%02X", m[0], m[1], m[2], m[3], m[4], m[5]);
}

void noteHeard(const char *mac, int kind, int rssi, const WirelessReading &r) {
  uint32_t now = millis();
  portENTER_CRITICAL(&heardMux);
  int use = -1;
  for (int i = 0; i < HEARD_MAX && use < 0; i++)
    if (!strcmp(heard[i].mac, mac)) use = i;
  for (int i = 0; i < HEARD_MAX && use < 0; i++)
    if (!heard[i].mac[0]) use = i;
  if (use < 0) {  // full: replace the one heard longest ago
    use = 0;
    for (int i = 1; i < HEARD_MAX; i++)
      if (now - heard[i].at > now - heard[use].at) use = i;
  }
  Heard &h = heard[use];
  strcpy(h.mac, mac);
  h.kind = kind;
  h.rssi = rssi;
  h.r = r;
  h.at = now;
  for (int s = 0; s < WIRELESS_SLOTS; s++)
    if (slotMac[s][0] && !strcmp(slotMac[s], mac)) slotLast[s] = h;
  portEXIT_CRITICAL(&heardMux);
}

void onNodeData(const esp_now_recv_info_t *info, const uint8_t *data, int len) {
  WirelessReading r;
  if (!parseNode(data, len, r)) return;
  char mac[18];
  formatMac(info->src_addr, mac);
  noteHeard(mac, KIND_NODE, info->rx_ctrl ? info->rx_ctrl->rssi : 0, r);
}

// Keeping the radio fully awake runs the chip about 20 C hotter, so it is only done
// while a wireless sensor is in use. Bluetooth also only listens while one is in use,
// and for 10 minutes after starting or after a slot is changed, to find new sensors.
const uint32_t DISCOVER_MS = 10UL * 60 * 1000;
uint32_t discoverUntil = DISCOVER_MS;

bool anyWirelessSlot() {
  bool any = false;
  portENTER_CRITICAL(&heardMux);
  for (int s = 0; s < WIRELESS_SLOTS; s++) any = any || slotMac[s][0];
  portEXIT_CRITICAL(&heardMux);
  return any;
}

bool discovering() { return (int32_t)(discoverUntil - millis()) > 0; }

void applyRadioPower() {
  // Power saving would miss some of the nodes' short messages.
  WiFi.setSleep(!anyWirelessSlot());
}

// Call from the web task after WiFi.mode(), so the radio is running.
void startNodeReceiver() {
  applyRadioPower();
  if (esp_now_init() == ESP_OK) esp_now_register_recv_cb(onNodeData);
  else Serial.println("ESP-NOW did not start: sensor nodes will not be heard");
}

#if WIRELESS_BLE
BLEScan bleScan;

void startBleScan() {
  if (!BLE.begin("thermostat")) { Serial.println("Bluetooth did not start"); return; }
  bleScan = BLE.getScan();
  if (!bleScan) return;
  bleScan.setActiveScan(false);  // only listen
  bleScan.setInterval(1000);     // listen 10% of the time, to leave room for Wi-Fi
  bleScan.setWindow(100);
  bleScan.setFilterDuplicates(false);
  bleScan.onResult([](const BLEAdvertisedDevice &dev) {
    Gadgets::hear(dev);   // Pip's quiet gadget detector
    WirelessReading r;
    if (!parseAdvert(dev.getPayload(), dev.getPayloadLength(), r)) return;
    noteHeard(dev.getAddress().toString(true).c_str(), KIND_BLE, dev.getRSSI(), r);
  });
}

// Scans in 60 s runs, clearing the stored list each time so it cannot fill memory.
void keepBleScanning() {
  if (!bleScan || bleScan.isScanning()) return;
  const bool sensors = anyWirelessSlot() || discovering();
  // For the gadget detector alone, 20 s in every minute is enough and keeps the chip cooler.
  static uint32_t last = 0;
  if (!sensors && (!Gadgets::on() || millis() - last < 60000)) return;
  last = millis();
  bleScan.clearResults();
  bleScan.start(sensors ? 60000 : 20000);
}
#else
void startBleScan() {}
void keepBleScanning() {}
#endif

void loadWirelessSlots() {
  for (int s = 0; s < WIRELESS_SLOTS; s++) {
    String m = prefs.getString(("wmac" + String(s + 1)).c_str(), "");
    portENTER_CRITICAL(&heardMux);
    strlcpy(slotMac[s], m.length() == 17 ? m.c_str() : "", 18);
    slotLast[s].mac[0] = 0;
    portEXIT_CRITICAL(&heardMux);
  }
}

// Copies each slot's latest temperature into sensors 5 to 8. Call with the state locked.
void readWireless() {
  uint32_t now = millis();
  portENTER_CRITICAL(&heardMux);
  for (int s = 0; s < WIRELESS_SLOTS; s++) {
    const Heard &h = slotLast[s];
    bool fresh = slotMac[s][0] && h.mac[0] && now - h.at < WIRELESS_STALE_MS;
    sensorGood[4 + s] = fresh && isfinite(h.r.c);
    if (sensorGood[4 + s]) sensorTemp[4 + s] = h.r.c;
  }
  portEXIT_CRITICAL(&heardMux);
}

// mac "" clears the slot. Call with the state locked.
bool setWirelessSlot(int s, const String &mac) {
  if (s < 0 || s >= WIRELESS_SLOTS) return false;
  if (mac.length() != 0 && mac.length() != 17) return false;
  for (size_t i = 0; i < mac.length(); i++)
    if (i % 3 == 2 ? mac[i] != ':' : !isxdigit((unsigned char)mac[i])) return false;
  String upper = mac;
  upper.toUpperCase();
  if (!prefs.putString(("wmac" + String(s + 1)).c_str(), upper) && upper.length()) return false;
  portENTER_CRITICAL(&heardMux);
  strlcpy(slotMac[s], upper.c_str(), 18);
  slotLast[s].mac[0] = 0;  // wait for this sensor's next message
  for (int i = 0; i < HEARD_MAX; i++)
    if (upper.length() && !strcmp(heard[i].mac, slotMac[s])) slotLast[s] = heard[i];
  portEXIT_CRITICAL(&heardMux);
  sensorGood[4 + s] = false;
  discoverUntil = millis() + DISCOVER_MS;
  applyRadioPower();
  return true;
}

void jsonNumber(String &out, const char *key, float v, int digits) {
  out += ",\""; out += key; out += "\":";
  if (isfinite(v)) out += String(v, digits); else out += "null";
}

void jsonHeard(String &out, const Heard &h, uint32_t now) {
  out += "{\"mac\":\""; out += h.mac; out += "\",\"kind\":"; out += h.kind;
  jsonNumber(out, "c", h.r.c, 2);
  jsonNumber(out, "rh", h.r.rh, 1);
  jsonNumber(out, "hpa", h.r.hpa, 1);
  out += ",\"batt\":"; out += h.r.batt;
  out += ",\"mv\":"; out += h.r.mv;
  out += ",\"rssi\":"; out += h.rssi;
  out += ",\"age\":"; out += (now - h.at) / 1000;
  out += "}";
}

// The "wireless" part of /api/status. Call with the state locked.
void wirelessJson(String &out) {
  Heard list[HEARD_MAX], slots[WIRELESS_SLOTS];
  char macs[WIRELESS_SLOTS][18];
  portENTER_CRITICAL(&heardMux);
  memcpy(list, heard, sizeof(list));
  memcpy(slots, slotLast, sizeof(slots));
  memcpy(macs, slotMac, sizeof(macs));
  portEXIT_CRITICAL(&heardMux);
  uint32_t now = millis();
  out += ",\"wireless\":{\"heard\":[";
  bool first = true;
  for (const Heard &h : list) {
    if (!h.mac[0]) continue;
    if (!first) out += ",";
    first = false;
    jsonHeard(out, h, now);
  }
  out += "],\"slots\":[";
  for (int s = 0; s < WIRELESS_SLOTS; s++) {
    if (s) out += ",";
    out += "{\"mac\":\""; out += macs[s]; out += "\",\"ok\":"; out += sensorGood[4 + s] ? "true" : "false";
    out += ",\"last\":";
    if (slots[s].mac[0]) jsonHeard(out, slots[s], now); else out += "null";
    out += "}";
  }
  out += "],\"me\":\""; out += WiFi.macAddress(); out += "\"}";
}
