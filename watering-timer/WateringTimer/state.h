#pragma once
#include <stdint.h>

#define WINDOWS 3
#define SETTINGS_VERSION 6
#define SLOTS 4
#define MAX_WAIT_SECONDS (4 * 3600)  // a drip set time may start this late

enum Mode : uint8_t { MODE_CYCLE, MODE_MOISTURE, MODE_TIMES };
#define METER_SECONDS 30  // open time is charged in blocks of this size

struct Window {
  bool used;
  int16_t start, end;  // minutes after midnight
};

struct Slot {  // one set time
  bool used, skipUnlessDry, extraWhenDry;
  uint8_t days;
  int16_t start;
  int32_t durSec;
};

struct Zone {
  char name[21];
  bool enabled;
  uint8_t mode;
  bool drip;  // drip or soaker hose: sun does not apply. false = overhead
  uint8_t days;   // bit 0 = Sunday
  int32_t onSec, offSec;
  int32_t startPct, stopPct, dailySec;
  int32_t dryMv, wetMv;  // probe calibration, 0 = not done
  Window win[WINDOWS];
  Slot slot[SLOTS];
};

struct Drought {
  bool on, manualToo;
  uint8_t days, parity;
  int16_t start, end;
  int32_t capSec;  // per zone per day, 0 = no watering
};

struct Settings {
  uint32_t version;
  bool paused;
  bool lightHold;
  int32_t maxLux;
  bool useUv;
  int16_t maxUv10;          // UV index x 10
  int16_t eveStart, eveEnd;  // overhead watering hours, minutes after midnight
  Drought drought;
  Zone zone[4];
};

// Automatic watering already spent today. Saved, so a reboot cannot reset it.
struct Budget {
  int32_t day;
  int32_t used[4];
};

// Open time today from every source, for the drought cap. Saved.
struct Meter {
  int32_t day;
  int32_t used[4];
};

// Date each set time was last started or skipped. Saved, so a restart cannot
// water the same time twice.
struct Runs {
  int32_t day[4][SLOTS];
};

enum Wait : uint8_t { WAIT_NONE, WAIT_SUN, WAIT_DROUGHT, WAIT_PROBE };

enum Block : uint8_t { BLOCK_NONE, BLOCK_TIME, BLOCK_CAP, BLOCK_CLOCK };

struct Live {  // not saved
  bool open, tripped, manual;
  uint32_t openedAt, manualAt, manualMs;
  bool thirsty, pulse, soaking, noBudget;
  uint32_t pulseAt, soakAt;
  uint8_t job;         // running set time + 1, 0 = none
  bool jobOn;
  uint32_t jobMs, jobAt;  // water time left, and when it began
  Wait wait;
  Block block;         // why drought rules forbid watering now
  uint32_t creditMs;   // paid-for open time not yet used
  bool awaitProbe;     // dry, but the Landmark has not reported since the last watering soaked in
  int32_t closedAt;    // seconds since startup, -1 = not opened yet
};

// ---- Fan, heater and grow light ----

// Outputs for the fan, light and heater switches. To change them, define these in config.h.
#ifndef FAN_PIN
#define FAN_PIN 6
#endif
#ifndef LIGHT_PIN
#define LIGHT_PIN 7
#endif
#ifndef HEAT_PIN
#define HEAT_PIN 3
#endif
#ifndef CLIMATE_ON_LEVEL
#define CLIMATE_ON_LEVEL 1  // 1 = 3.3 V turns it on, 0 = active-low relay board
#endif
#define CLIMATE_VERSION 1
#define FAN_HOLD_MS 120000UL    // automatic changes are at least this far apart
#define HEAT_REST_MS 180000UL    // heater stays off at least this long
#define LIGHT_HOLD_MS 600000UL
#define GAS_EVERY_MS 60000UL    // seldom, so its tiny heater cannot warm the temperature reading
#define AIR_STALE_MS 60000UL    // no air reading for this long = sensor failed

// ---- Screen. To change these, define them in config.h ----
#ifndef SCREEN_FAHRENHEIT
#define SCREEN_FAHRENHEIT 1  // 1 = F and inHg, 0 = C and hPa
#endif
#ifndef SCREEN_PAGE_MS
#define SCREEN_PAGE_MS 42000UL  // each page
#endif
#ifndef SCREEN_BRIGHT
#define SCREEN_BRIGHT 0x50  // 0x00 to 0xFF. Lower makes the screen last longer
#endif

struct Climate {  // saved by itself, so adding it left the zone settings alone
  uint32_t version;
  uint8_t fanMode, lightMode;  // 0 off, 1 automatic, 2 always on
  uint8_t heatMode;            // 0 off, 1 automatic. Never "always on"
  int16_t fanTemp10, fanHum;   // degrees C x 10, percent
  int16_t heatTemp10;
  int16_t lightStart, lightEnd;
  int32_t lightOffLux, lightOnLux;
};

struct ClimateLive {  // not saved
  bool fanWant, fanHeld, fanOn;
  bool heatOn, heatRested;
  uint32_t heatOffAt;
  bool bright, lightHeld, lightOn, inHours;
  uint32_t fanAt, lightAt;
};

struct Air {  // BME680
  bool seen;
  float temp, hum, press;  // C, %, hPa
  float gas;               // kOhm, higher = cleaner air, -1 = none yet
  uint32_t at;
};

// ---- Soil probes on Pip-Landmark boards ----

// The key the boards send. To use them, set the same one in config.h and on every Landmark.
#ifndef PROBE_KEY
#define PROBE_KEY ""  // empty = off
#endif
static_assert(sizeof(PROBE_KEY) <= 65, "PROBE_KEY must be at most 64 characters");
#define LANDMARKS 40   // the same limit as in probes.h
#define PROBES_VERSION 1

struct Probes {  // saved by itself, like Climate
  uint32_t version;
  uint8_t source[4];  // per zone: 0 = wired probe, 1 to 40 = that Landmark
};

struct Landmark {  // not saved: after a restart, a zone waits for a new reading
  int32_t at;      // seconds since startup, -1 = not heard
  int32_t chip;
  int16_t mv;
  uint8_t battery;  // percent, 255 = none fitted
  uint32_t count;   // of its last radio report
};

struct Sensors {
  bool sampled, harsh, harshUv;
  float mv[4];
  float lux;  // -1 = light sensor not responding
  float uv10;  // UV index x 10, -1 = no UV sensor
  uint32_t at;
};
