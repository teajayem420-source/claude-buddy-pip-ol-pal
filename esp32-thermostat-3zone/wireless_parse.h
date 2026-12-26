#pragma once
// Reads the messages wireless sensors send. No hardware access in this file.

// Sent by the sleeping ESP32 sensor node (esp32-sensor-node). Both sketches must match.
const uint32_t NODE_MAGIC = 0x314E5354;  // "TSN1"
struct __attribute__((packed)) NodePacket {
  uint32_t magic;
  uint8_t version;     // 1
  uint8_t flags;       // bit 0 = DS18B20 reading, bit 1 = BME680 reading
  uint16_t seq;
  int16_t dsC100;      // DS18B20, 0.01 C
  int16_t bmeC100;     // BME680, 0.01 C
  uint16_t rh100;      // 0.01 %
  uint32_t pa;         // pressure, Pa
  uint16_t mv;         // battery, mV (0 = not measured)
};

struct WirelessReading {
  float c, rh, hpa;  // NAN = not sent
  int batt, mv;      // -1 = not sent
};

void clearReading(WirelessReading &r) { r.c = r.rh = r.hpa = NAN; r.batt = r.mv = -1; }

bool parseNode(const uint8_t *d, int n, WirelessReading &r) {
  clearReading(r);
  if (n != (int)sizeof(NodePacket)) return false;
  NodePacket p;
  memcpy(&p, d, sizeof(p));
  if (p.magic != NODE_MAGIC || p.version != 1) return false;
  // The DS18B20 is preferred: the BME680 can be warmed by the board.
  if (p.flags & 1) r.c = p.dsC100 / 100.0f;
  else if (p.flags & 2) r.c = p.bmeC100 / 100.0f;
  else return false;
  if (p.flags & 2) { r.rh = p.rh100 / 100.0f; r.hpa = p.pa / 100.0f; }
  if (p.mv) r.mv = p.mv;
  return true;
}

int16_t le16(const uint8_t *d) { return (int16_t)(d[0] | d[1] << 8); }
int16_t be16(const uint8_t *d) { return (int16_t)(d[0] << 8 | d[1]); }

// Bluetooth thermometers with open firmware (pvvx or ATC1441), such as the Xiaomi
// LYWSD03MMC. uuid is the 16-bit service data UUID, d the data after it.
bool parseBle(uint16_t uuid, const uint8_t *d, int n, WirelessReading &r) {
  clearReading(r);
  if (uuid == 0x181A && n == 15) {         // pvvx "custom"
    r.c = le16(d + 6) / 100.0f;
    r.rh = (uint16_t)le16(d + 8) / 100.0f;
    r.mv = (uint16_t)le16(d + 10);
    r.batt = d[12];
  } else if (uuid == 0x181A && n == 13) {  // ATC1441
    r.c = be16(d + 6) / 10.0f;
    r.rh = d[8];
    r.batt = d[9];
    r.mv = (uint16_t)be16(d + 10);
  } else if (uuid == 0xFCD2 && n >= 1) {   // BTHome v2, not encrypted
    if ((d[0] & 0x01) || (d[0] >> 5) != 2) return false;
    for (int i = 1; i < n;) {
      uint8_t id = d[i++];
      int len;
      switch (id) {
        case 0x00: case 0x01: case 0x2E: len = 1; break;
        case 0x02: case 0x03: case 0x0C: case 0x45: len = 2; break;
        case 0x04: len = 3; break;
        default: i = n; continue;  // unknown object: stop, keep what was read
      }
      if (i + len > n) break;
      const uint8_t *v = d + i;
      if (id == 0x01) r.batt = v[0];
      else if (id == 0x02) r.c = le16(v) / 100.0f;
      else if (id == 0x45) r.c = le16(v) / 10.0f;
      else if (id == 0x03) r.rh = (uint16_t)le16(v) / 100.0f;
      else if (id == 0x2E) r.rh = v[0];
      else if (id == 0x0C) r.mv = (uint16_t)le16(v);
      else if (id == 0x04) r.hpa = (v[0] | v[1] << 8 | (uint32_t)v[2] << 16) / 100.0f;
      i += len;
    }
  } else return false;
  if (r.batt > 100) r.batt = -1;
  if (!(r.rh >= 0 && r.rh <= 100)) r.rh = NAN;
  return r.c >= -30.0f && r.c <= 80.0f;  // also false for NAN
}

// Walks a raw advertisement and reads the first service data it understands.
bool parseAdvert(const uint8_t *p, int n, WirelessReading &r) {
  for (int i = 0; i + 1 < n;) {
    int len = p[i];
    if (len == 0 || i + 1 + len > n) break;
    if (p[i + 1] == 0x16 && len >= 3) {  // service data, 16-bit UUID
      uint16_t uuid = p[i + 2] | p[i + 3] << 8;
      if (parseBle(uuid, p + i + 4, len - 3, r)) return true;
    }
    i += 1 + len;
  }
  clearReading(r);
  return false;
}
