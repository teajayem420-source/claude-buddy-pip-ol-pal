#pragma once
// ---- Edit these before uploading ----

#define WIFI_SSID      "CHANGE-ME"
#define WIFI_PASSWORD  "CHANGE-ME"

// Login for the web page (user "admin"). It is also the password of the
// "WateringTimer" hotspot that appears when your Wi-Fi is unreachable.
// 8 to 63 characters. The sketch will not compile until you change it.
#define PAGE_PASSWORD  "CHANGE-ME"

// Time zone as a POSIX TZ string. Other examples:
//   US Central  CST6CDT,M3.2.0,M11.1.0     US Pacific  PST8PDT,M3.2.0,M11.1.0
//   UK          GMT0BST,M3.5.0/1,M10.5.0   Central EU  CET-1CEST,M3.5.0,M10.5.0/3
#define TIME_ZONE      "PST8PDT,M3.2.0,M11.1.0"

#define ZONE_COUNT     4                  // 1 to 4
// Pins for the Waveshare ESP32-S3 Mini (ESP32-S3FH4R2).
static const int ZONE_PINS[4] = {10, 11, 12, 13};   // relays
static const int PROBE_PINS[4] = {1, 2, 4, 5};      // moisture, zone 1 to 4 (ADC1 only)
#define I2C_SDA 8                         // VEML7700 light sensor
#define I2C_SCL 9
#define RELAY_ON_LEVEL 0                  // 0 = active-low relay board, 1 = active-high

// Only for Pip-Landmark soil probes: 16 or more random letters and numbers, the same on every
// Landmark. Not your page password, because it crosses your Wi-Fi unencrypted. "" = off.
#define PROBE_KEY ""

// A valve that stays open this long without a break is forced shut.
#define MAX_OPEN_SECONDS (4 * 3600)

static_assert(__builtin_strcmp(PAGE_PASSWORD, "change-me") != 0,
              "Set PAGE_PASSWORD in config.h");
static_assert(sizeof(PAGE_PASSWORD) >= 9 && sizeof(PAGE_PASSWORD) <= 64,
              "PAGE_PASSWORD must be 8 to 63 characters");
static_assert(sizeof(PROBE_KEY) == 1 || sizeof(PROBE_KEY) >= 17, "PROBE_KEY must be 16 or more characters, or empty");
static_assert(__builtin_strcmp(PROBE_KEY, PAGE_PASSWORD) != 0, "PROBE_KEY must differ from PAGE_PASSWORD");
static_assert(ZONE_COUNT >= 1 && ZONE_COUNT <= 4, "ZONE_COUNT must be 1 to 4");
