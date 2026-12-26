// Pip-Landmark WiFi extender for a classic ESP32 board
// Put the same sketch on the ESP32 in every Pip-Landmark. They share one
// network name and arrange themselves: each one joins your home WiFi if it can
// hear it well, or the strongest Pip-Landmark if it can't. That carries the
// WiFi further than having every extender reach the router itself.
// Only EXTENDER_NUMBER changes from board to board.
// Needs "esp32 by Espressif" in the Arduino Boards Manager.

#include <WiFi.h>

// ---------- Your settings ----------
const int EXTENDER_NUMBER = 1;   // 1 to 15, different on every extender

const char HOME_WIFI_NAME[] = "your-wifi-name";          // 2.4 GHz WiFi
const char HOME_WIFI_PASSWORD[] = "your-wifi-password";

// The one network that all the extenders offer. It needs a different name from
// your home WiFi. The password needs 8 or more characters.
const char SHARED_NAME[] = "your-wifi-name-outdoor";
const char SHARED_PASSWORD[] = "your-shared-password";

// ---------- Behaviour ----------
const int GOOD_HOME_SIGNAL = -75;      // dBm: at or above this, use home WiFi
const int MAX_HOPS = 4;                // longest chain of extenders
const int MAX_DEVICES = 8;             // per extender, counting other extenders
const unsigned long LOST_MS = 12000;   // link gone this long: stop sharing
const unsigned long RELINK_MS = 6000;  // time between quick reconnects
const unsigned long SEARCH_MS = 15000; // time between searches
// After losing its link, an extender only joins another extender after this
// long. By then, any that depended on it have gone quiet too, so two extenders
// can't end up joined to each other with no way home.
const unsigned long QUIET_MS = 60000;

bool settingsOk = false, sharing = false;
uint8_t parent[6];
int parentChannel = 0;
bool parentIsHome = true;
unsigned long lastOnline = 0, lastTry = 0, quietSince = 0;

void joinParent() {
  WiFi.begin(parentIsHome ? HOME_WIFI_NAME : SHARED_NAME,
             parentIsHome ? HOME_WIFI_PASSWORD : SHARED_PASSWORD,
             parentChannel, parent);
}

// Finds the best network to join. Returns false if there is none.
bool chooseParent(bool extendersAllowed) {
  WiFi.disconnect();
  int found = WiFi.scanNetworks();
  int home = -1, extender = -1;
  for (int i = 0; i < found; i++) {
    if (WiFi.SSID(i) == HOME_WIFI_NAME) {
      if (home < 0 || WiFi.RSSI(i) > WiFi.RSSI(home)) home = i;
    } else if (WiFi.SSID(i) == SHARED_NAME && extendersAllowed) {
      if (extender < 0 || WiFi.RSSI(i) > WiFi.RSSI(extender)) extender = i;
    }
  }
  int pick = home;
  if (extender >= 0 && (home < 0 || (WiFi.RSSI(home) < GOOD_HOME_SIGNAL
                                     && WiFi.RSSI(extender) > WiFi.RSSI(home)))) {
    pick = extender;
  }
  if (pick >= 0) {
    parentIsHome = pick == home;
    parentChannel = WiFi.channel(pick);
    memcpy(parent, WiFi.BSSID(pick), 6);
  }
  WiFi.scanDelete();
  return pick >= 0;
}

void startSharing() {
  // Addresses are 10.77.<hop>.x, so the address we were given says how many
  // extenders are between us and home.
  IPAddress mine = WiFi.STA.localIP();
  int hop = parentIsHome ? 1 : mine[2] + 1;
  if (hop > MAX_HOPS) {
    Serial.println("Too many extenders in a row, looking again");
    WiFi.disconnect();
    return;
  }
  IPAddress gateway(10, 77, hop, 1);
  IPAddress mask(255, 255, 255, 0);
  // Each extender hands out its own block of 11 addresses. A phone that keeps
  // its old address after moving then can't clash with one already here.
  IPAddress firstDevice(10, 77, hop, EXTENDER_NUMBER * 16);
  IPAddress dns = WiFi.STA.dnsIP();
  if (dns == IPAddress(0, 0, 0, 0)) dns = WiFi.STA.gatewayIP();

  // An ESP32 has one radio, so everything shares the home WiFi's channel.
  sharing = WiFi.AP.begin()
            && WiFi.AP.config(gateway, gateway, mask, firstDevice, dns)
            && WiFi.AP.create(SHARED_NAME, SHARED_PASSWORD, parentChannel, 0, MAX_DEVICES)
            && WiFi.AP.waitStatusBits(ESP_NETIF_STARTED_BIT, 2000)
            && WiFi.AP.enableNAPT(true);
  if (!sharing) WiFi.AP.end();
  Serial.print(sharing ? "Sharing WiFi, hop " : "Could not share, hop ");
  Serial.println(hop);
}

void setup() {
  Serial.begin(115200);
  if (EXTENDER_NUMBER < 1 || EXTENDER_NUMBER > 15) {
    Serial.println("EXTENDER_NUMBER must be from 1 to 15");
  } else if (strcmp(HOME_WIFI_NAME, SHARED_NAME) == 0) {
    Serial.println("SHARED_NAME must differ from HOME_WIFI_NAME");
  } else if (strlen(SHARED_PASSWORD) < 8) {
    Serial.println("SHARED_PASSWORD needs 8 or more characters");
  } else {
    settingsOk = true;
  }
  if (!settingsOk) return;

  WiFi.persistent(false);
  WiFi.setAutoReconnect(false);   // loop() does this itself
  WiFi.mode(WIFI_STA);
  WiFi.setSleep(false);
  quietSince = millis();
  lastTry = quietSince - SEARCH_MS;
}

void loop() {
  delay(200);
  if (!settingsOk) return;
  unsigned long now = millis();

  if (WiFi.STA.connected() && WiFi.STA.hasIP()) {
    lastOnline = now;
    if (!sharing) startSharing();
    if (!sharing) { WiFi.disconnect(); lastTry = now; }
    return;
  }

  if (sharing) {
    if (now - lastOnline < LOST_MS) {
      // A short dropout: try the same link again and keep sharing.
      if (now - lastTry >= RELINK_MS) { lastTry = now; joinParent(); }
      return;
    }
    // Go quiet, so phones and other extenders move to one that still works.
    WiFi.AP.enableNAPT(false);
    WiFi.AP.end();
    sharing = false;
    quietSince = now;
    Serial.println("Link lost, stopped sharing");
  }

  if (now - lastTry >= SEARCH_MS) {
    if (chooseParent(now - quietSince >= QUIET_MS)) joinParent();
    else Serial.println("No WiFi to join yet");
    lastTry = millis();
  }
}
