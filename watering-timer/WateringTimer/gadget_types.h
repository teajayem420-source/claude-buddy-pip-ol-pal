// The two enums signatures.cpp needs, copied from SquachWatch-CYD's include/state.h (GPL-3.0, see LICENSE-GPL-3.0.txt).
#pragma once
#include <stdint.h>

enum class DetectionType : uint8_t {
    UNKNOWN = 0,
    FLOCK   = 1,   // Flock Safety camera / sensor
    AXON    = 2,   // Axon body camera / LE equipment
    META    = 3,   // Ray-Ban Meta smart glasses
    SKIMMER = 4,   // HC-05/06/03 Bluetooth skimmer
    RAVEN   = 5,   // Raven gunshot detector
    AIRTAG  = 6,   // Apple AirTag / FindMy
    DRONE   = 7,   // OpenDroneID drone
    ALPR    = 8,   // Motorola / Vigilant ALPR
    CAMERA  = 9,   // Generic camera (existing OUI list)
    SAMSUNG_TAG = 10,  // Samsung Galaxy SmartTag / SmartTag+
    GOOGLE_TAG  = 11,  // Google Find My Device network tracker (Chipolo/Pebblebee/Moto Tag)
    TILE    = 12,  // Tile BLE tracker (was previously bucketed under AIRTAG)
    RING    = 13,  // Ring doorbell/camera (was previously bucketed under CAMERA)
    DEAUTH  = 14,  // WiFi deauth/disassoc flood -- rate-detected, not a signature match (see DetectionEngine)
    EVILTWIN = 15, // One SSID beaconing from a second BSSID whose OUI differs -- rogue/spoofed AP (see DetectionEngine)
    IBEACON = 16,  // Apple iBeacon proximity beacon -- retail/venue tracking, not police kit
    // Pentest and wireless-audit hardware: Flipper Zero, Pwnagotchi, WiFi
    // Pineapple, ESP deauthers. One bucket rather than four types because
    // what matters to somebody reading the screen is that a tool for
    // attacking radios is in the room, not which model it is -- the
    // specific device goes in the vendor label and, where it announces
    // one, its own name goes in the name field.
    //
    // Deliberately NOT in this bucket: bare Espressif and other generic
    // silicon. A nyanBOX, an ESP32 Marauder and a SquachWatch are the same
    // chip, which is why the Espressif prefixes came out of FLOCK. HACKER
    // takes exact signatures only, which is what keeps it worth alerting on.
    HACKER  = 17,
    // A LoRaWAN operator's network within earshot: a utility's meters, a
    // city's sensors, The Things Network. One per OPERATOR, not per device --
    // the DevAddr prefix names who runs it (lora_opalert.h), and a street of
    // meters is one fact, not three hundred. Only a board with a LoRa radio
    // can raise it, and only while that radio is listening on a LoRaWAN
    // profile.
    LORAWAN = 18,
    // MY ALERTS: a WiFi name matching one of the owner's own patterns (see
    // my_alerts.h). Kept LAST and outside everything that walks the catalogue
    // of known kit -- the DEX, BINGO and the TYPE FILTER stop short of it
    // (they loop to MINE, not COUNT): it is not a kind of device anybody
    // could collect, and its on/off switch is the list itself.
    MINE    = 19,
    // A smart speaker with microphones: Sonos, Apple's HomePod, and an Echo or
    // a Google speaker while it is in setup. The room check -- a hotel, a
    // rental -- next to the hidden cameras. Ships OFF, like IBEACON: a kitchen
    // counter is not a threat. AFTER MINE, not before it: MINE's number is
    // saved in LOG rows and IGNORE lists since v1.49.0, so it keeps 19, and the
    // lists that walk the catalogue use catalogueAt() below to skip MINE.
    LISTENER = 20,
    COUNT   = 21
};


enum class Confidence : uint8_t { LOW_CONF, MED_CONF, HIGH_CONF };
