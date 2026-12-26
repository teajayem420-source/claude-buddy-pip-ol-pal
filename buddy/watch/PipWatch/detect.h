// Pip's gadget detector: listens to Wi-Fi and Bluetooth and matches what it hears against
// SquachWatch-CYD's signature tables (signatures.cpp, GPL-3.0). It only listens; it never transmits
// anything to other devices except the normal Bluetooth scan requests every phone makes.
#pragma once
#include <Arduino.h>
#include "state.h"

struct Catch {
  uint8_t mac[6];
  DetectionType type;
  int8_t rssi;          // signal strength: closer is nearer 0
  uint8_t ch;           // Wi-Fi channel, 0 for Bluetooth
  bool ble;
  uint8_t owner;        // AirTags: 0 unknown, 1 with its owner, 2 away from its owner
  uint32_t first, last; // millis()
  uint16_t hits;
  char what[28];        // maker, model or network name
};

namespace Detect {
  void begin(bool scanMode);
  void setScanMode(bool scanMode);   // true: hop every Wi-Fi channel (home Wi-Fi off); false: stay on home Wi-Fi
  void loop();                       // call often from loop()
  void radar(void (*hook)(const uint8_t *mac, DetectionType t, int8_t rssi));   // hear every signal while set; nullptr to stop
  void follow(int slot, const uint8_t *mac);   // Wi-Fi: note how strongly this sender is heard (slots 0 to 2); nullptr to stop
  bool followed(int slot, uint32_t withinMs, int &rssi);   // its middle signal lately; false if heard fewer than twice
  void quiet(int level, bool wifi);  // low power: 0 off, 1 following one gadget, 2 only an occasional listen. wifi: keep the Wi-Fi radio on
  int count();                       // devices in the log
  const Catch &at(int i);            // 0 = most recently seen
  bool popAlert(Catch &out);         // a new catch Pip should shout about
  uint32_t total();                  // catches since power-on
  int nearbyNow(uint32_t withinMs);  // how many logged devices were heard lately
  uint8_t channel();

  const char *typeLabel(DetectionType t);   // short name for the screen
  const char *pipLine(DetectionType t);     // what Pip says about it
  uint32_t typeColor(DetectionType t);      // 0xRRGGBB
  bool alarms(DetectionType t);             // false: logged quietly
  bool logged(DetectionType t);             // false: ignored altogether
}
