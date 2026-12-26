// Pip's ear: a small ESP32 board that rides in (or on) any speaker and tells pip_locate.py which Bluetooth
// broadcasts it hears and how strongly. It has nothing to do with the speaker's sound, so any speaker works.
// It only listens. Addresses are scrambled with your key before they leave the board.
//
// Arduino IDE: "esp32 by Espressif" boards package 4.0 or newer, board "ESP32 Dev Module",
// Tools > Partition Scheme > "Huge APP". Copy config.example.h to config.h and fill it in first.
#include <WiFi.h>
#include <WiFiUdp.h>
#include <BLE.h>
#include <psa/crypto.h>
#include "config.h"

const uint16_t BOX_PORT = 4212;
const int LISTEN_S = 4;          // then send what was heard, and listen again
const size_t MAX_HEARD = 60, MAX_PACKET = 1200;

struct Heard {
  uint8_t id[8], maker[3], data[62], len;
  bool isPublic;
  int32_t sum; uint16_t count;   // for the average signal
};
Heard heard[MAX_HEARD];
size_t heardCount = 0;
psa_key_id_t key;
WiFiUDP udp;
BLEScan scan;

void seal(const uint8_t *msg, size_t len, uint8_t out[32]) {
  size_t n;
  if (psa_mac_compute(key, PSA_ALG_HMAC(PSA_ALG_SHA_256), msg, len, out, 32, &n) != PSA_SUCCESS) ESP.restart();   // never send unsealed
}

bool readKey() {
  if (strlen(EAR_KEY) != 32) return false;
  uint8_t k[16], any = 0;
  for (int i = 0; i < 16; i++) {
    char two[3] = {EAR_KEY[i * 2], EAR_KEY[i * 2 + 1], 0}, *end;
    k[i] = strtoul(two, &end, 16);
    if (*end) return false;
    any |= k[i];
  }
  if (!any) return false;   // still all zeros: not filled in
  psa_key_attributes_t a = PSA_KEY_ATTRIBUTES_INIT;
  psa_set_key_type(&a, PSA_KEY_TYPE_HMAC);
  psa_set_key_usage_flags(&a, PSA_KEY_USAGE_SIGN_MESSAGE);
  psa_set_key_algorithm(&a, PSA_ALG_HMAC(PSA_ALG_SHA_256));
  return psa_crypto_init() == PSA_SUCCESS && psa_import_key(&a, k, sizeof k, &key) == PSA_SUCCESS;
}

void hear(const BLEAdvertisedDevice &d) {
  String addr = d.getAddress().toString();
  uint8_t h[32];
  seal((const uint8_t *)addr.c_str(), addr.length(), h);
  size_t i = 0;
  while (i < heardCount && memcmp(heard[i].id, h, 8)) i++;
  if (i == MAX_HEARD || !d.haveRSSI()) return;
  Heard &g = heard[i];
  if (i == heardCount) {
    memset(&g, 0, sizeof g);
    memcpy(g.id, h, 8);
    g.isPublic = d.getAddressType() == BTAddress::Type::Public;
    if (g.isPublic) for (int b = 0; b < 3; b++) g.maker[b] = strtoul(addr.substring(b * 3, b * 3 + 2).c_str(), nullptr, 16);
    g.len = min(d.getPayloadLength(), sizeof g.data);
    memcpy(g.data, d.getPayload(), g.len);
    heardCount++;
  }
  g.sum += d.getRSSI();
  g.count++;
}

void sendHeard() {
  static uint8_t p[MAX_PACKET + 32];
  const size_t nameLen = min(strlen(EAR_NAME), (size_t)32);
  size_t next = 0;
  do {   // always at least one packet, so the map knows this ear is on
    size_t n = 0;
    memcpy(p, "PIP1", 4); n = 4;
    p[n++] = nameLen;
    memcpy(p + n, EAR_NAME, nameLen); n += nameLen;
    while (next < heardCount && n + 14 + heard[next].len + 16 <= MAX_PACKET) {
      Heard &g = heard[next++];
      memcpy(p + n, g.id, 8); n += 8;
      p[n++] = (int8_t)(g.sum / g.count);
      p[n++] = g.isPublic;
      memcpy(p + n, g.maker, 3); n += 3;
      p[n++] = g.len;
      memcpy(p + n, g.data, g.len); n += g.len;
    }
    uint8_t h[32];
    seal(p, n, h);
    memcpy(p + n, h, 16); n += 16;
    if (udp.beginPacket(BOX_ADDRESS, BOX_PORT)) { udp.write(p, n); udp.endPacket(); }
  } while (next < heardCount);
}

void setup() {
  Serial.begin(115200);
  if (!readKey()) {
    while (true) { Serial.println("Put your key in config.h (python3 pip_locate.py --setup shows it)."); delay(5000); }
  }
  WiFi.mode(WIFI_STA);
  WiFi.begin(WIFI_NAME, WIFI_PASSWORD);
  WiFi.setAutoReconnect(true);
  while (!BLE.begin("")) { Serial.println("Bluetooth didn't start."); delay(5000); }
  scan = BLE.getScan();
  scan.onResult(hear);
  scan.setFilterDuplicates(false);   // hear repeats too, to average the signal
  scan.setActiveScan(false);         // only listen
  scan.setInterval(100);
  scan.setWindow(50);                // half the time, leaving the radio free for Wi-Fi
}

void loop() {
  heardCount = 0;
  scan.startBlocking(LISTEN_S * 1000);
  scan.clearResults();
  if (WiFi.status() == WL_CONNECTED) sendHeard();
  Serial.printf("%s: heard %u devices, Wi-Fi %s\n", EAR_NAME, (unsigned)heardCount, WiFi.status() == WL_CONNECTED ? "on" : "off");
}
