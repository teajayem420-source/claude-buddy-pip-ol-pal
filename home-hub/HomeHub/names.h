#pragma once
// Local names (mDNS). The usual ESPmDNS library cannot answer for a name with two parts, such
// as hub.home.local, so this small version does. It also looks up the two boards.
#include <WiFi.h>
#include <WiFiUdp.h>

const char *const MY_NAMES[] = {"hub.local", "hub.home.local"};
const IPAddress MDNS_GROUP(224, 0, 0, 251);
const uint16_t MDNS_PORT = 5353;

WiFiUDP mdns;
String wantedName;       // the board being looked up
IPAddress wantedIp;      // its answer

// Reads a name at pos, following compression. Returns the position after it, or -1.
int readName(const uint8_t *p, int len, int pos, String &out) {
  out = "";
  int after = -1;
  for (int hops = 0; hops < 40; hops++) {
    if (pos < 0 || pos >= len) return -1;
    uint8_t n = p[pos];
    if (n == 0) return after >= 0 ? after : pos + 1;
    if ((n & 0xC0) == 0xC0) {
      if (pos + 1 >= len) return -1;
      if (after < 0) after = pos + 2;
      pos = ((n & 0x3F) << 8) | p[pos + 1];
      continue;
    }
    if ((n & 0xC0) || pos + 1 + n > len || out.length() + n > 200) return -1;
    if (out.length()) out += '.';
    for (int i = 0; i < n; i++) out += (char)tolower(p[pos + 1 + i]);
    pos += n + 1;
  }
  return -1;
}

int putName(uint8_t *b, int at, const char *name) {
  while (*name) {
    const char *dot = strchr(name, '.');
    int n = dot ? dot - name : strlen(name);
    b[at++] = n;
    memcpy(b + at, name, n);
    at += n;
    name += n + (dot ? 1 : 0);
  }
  b[at++] = 0;
  return at;
}

void sendName(const char *name) {   // "name is at my address, and it has only an IPv4 one"
  uint8_t b[160] = {0, 0, 0x84, 0, 0, 0, 0, 1, 0, 0, 0, 1};
  IPAddress ip = WiFi.localIP();
  int at = putName(b, 12, name);
  const uint8_t a[] = {0, 1, 0x80, 1, 0, 0, 0, 120, 0, 4, ip[0], ip[1], ip[2], ip[3]};
  memcpy(b + at, a, sizeof a);
  at += sizeof a;
  const uint8_t nsec[] = {0xC0, 12, 0, 47, 0x80, 1, 0, 0, 0, 120, 0, 5, 0xC0, 12, 0, 1, 0x40};
  memcpy(b + at, nsec, sizeof nsec);
  at += sizeof nsec;
  mdns.beginPacket(MDNS_GROUP, MDNS_PORT);
  mdns.write(b, at);
  mdns.endPacket();
}

void namesPoll() {
  static uint8_t p[1500];
  for (int packets = 0; packets < 8 && mdns.parsePacket() > 0; packets++) {
    int len = mdns.read(p, sizeof p);
    if (len < 12) continue;
    bool answer = p[2] & 0x80;
    int questions = (p[4] << 8) | p[5], records = (p[6] << 8) | p[7];
    records += ((p[8] << 8) | p[9]) + ((p[10] << 8) | p[11]);
    int pos = 12;
    String name;
    bool say[2] = {false, false};
    for (int i = 0; i < questions && pos >= 0; i++) {
      pos = readName(p, len, pos, name);
      if (pos < 0 || pos + 4 > len) { pos = -1; break; }
      int type = (p[pos] << 8) | p[pos + 1];
      pos += 4;
      if (!answer && (type == 1 || type == 28 || type == 255))
        for (int k = 0; k < 2; k++) if (name == MY_NAMES[k]) say[k] = true;
    }
    for (int k = 0; k < 2; k++) if (say[k]) sendName(MY_NAMES[k]);
    if (!answer || !wantedName.length()) continue;
    for (int i = 0; i < records && pos >= 0; i++) {
      pos = readName(p, len, pos, name);
      if (pos < 0 || pos + 10 > len) break;
      int type = (p[pos] << 8) | p[pos + 1], size = (p[pos + 8] << 8) | p[pos + 9];
      pos += 10;
      if (pos + size > len) break;
      if (type == 1 && size == 4 && name == wantedName) wantedIp = IPAddress(p[pos], p[pos + 1], p[pos + 2], p[pos + 3]);
      pos += size;
    }
  }
}

void namesStart() {
  mdns.stop();
  mdns.beginMulticast(MDNS_GROUP, MDNS_PORT);
  for (const char *n : MY_NAMES) sendName(n);
}

bool onHomeNetwork(IPAddress ip) {
  return ((uint32_t)ip & (uint32_t)WiFi.subnetMask()) == ((uint32_t)WiFi.localIP() & (uint32_t)WiFi.subnetMask());
}

// Asks the network for a board's address. Waits up to 2 seconds.
IPAddress findName(const char *name) {
  wantedName = name;
  wantedIp = IPAddress();
  uint32_t start = millis();
  for (int tries = 0; tries < 2 && !(uint32_t)wantedIp; tries++) {
    uint8_t b[80] = {0, 0, 0, 0, 0, 1};
    int at = putName(b, 12, name);
    b[at++] = 0; b[at++] = 1; b[at++] = 0; b[at++] = 1;
    mdns.beginPacket(MDNS_GROUP, MDNS_PORT);
    mdns.write(b, at);
    mdns.endPacket();
    while (!(uint32_t)wantedIp && millis() - start < 1000UL * (tries + 1)) { namesPoll(); delay(5); }
  }
  wantedName = "";
  return (uint32_t)wantedIp && onHomeNetwork(wantedIp) ? wantedIp : IPAddress();
}
