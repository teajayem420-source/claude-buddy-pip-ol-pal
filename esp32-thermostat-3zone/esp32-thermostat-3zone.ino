// 3-zone thermostat: wood stove, 1-stage heat pump, fan. ESP32-S3 Mini, 4-channel relay.
// Sensors: a BME680, 1 wired DS18B20, and up to 4 wireless sensors, in any mix. Each zone chooses one on the web page, and may share. Control is from the web page.
#include <Arduino.h>
#include <Preferences.h>
#include <math.h>
#include "control.h"
#include "sensor.h"
#include "bme680.h"
#include "iaq.h"
#include "festive.h"   // Pip's holiday outfits
#include "pipline.h"   // what Pip says on the screen

// ---------------- How many zones ----------------
// 1 = wood stove   2 = wood stove + heat pump   3 = those + fan
#ifndef ZONE_COUNT
#define ZONE_COUNT 3
#endif
// Bluetooth thermometers. Build with the "Minimal SPIFFS (1.9MB APP with OTA)" partition
// scheme: it fits, and leaves a second slot for firmware updates over Wi-Fi.
#ifndef WIRELESS_BLE
#define WIRELESS_BLE 1
#endif
static_assert(ZONE_COUNT >= 1 && ZONE_COUNT <= 3, "ZONE_COUNT must be 1, 2 or 3");

// ---------------- Hardware: check these before wiring ----------------
const bool ACTIVE_HIGH = true;           // relay modules: high-level trigger
// Leave false until the heat pump's wiring is confirmed as 24 V with Y, G and O/B.
const bool HEATPUMP_CONFIRMED = false;
const bool VALVE_ON_FOR_COOL = true;     // O terminal = true, B terminal = false
const bool FAN_ENABLED = true;           // zone 3, the fan, only with ZONE_COUNT 3

// 4-channel relay board: IN1 to IN4
//                     stove  heat pump  fan
const int HEAT_PIN[]   = {4,  8, 10};    // K1 wood stove, K2 heat pump Y, K4 fan
const int VALVE_PIN    = 9;              // K3 heat pump O or B
const int RELAY_PINS[] = {4, 8, 9, 10};
// One wired DS18B20. Sensor numbers: 1 = wired, 4 = BME680, 5 to 8 = wireless.
// (2 and 3 were extra wired sensors and are no longer used.)
const int SENSOR_PIN[] = {2};
const int WIRED_COUNT  = 1;
const int SDA_PIN = 12, SCL_PIN = 13;    // BME680 (either way round: swapped automatically)
const int DEFAULT_SENSOR = 4;
const char *NAMES[]    = {"Wood stove", "Heat pump", "Fan"};

Preferences prefs;
Zone zones[3];
int badReads[4];
float sensorTemp[8];
bool sensorGood[8];   // [3] is the BME680, [4] to [7] wireless
BmeData bme;
SemaphoreHandle_t stateMutex;
void lockState() { xSemaphoreTake(stateMutex, portMAX_DELAY); }
void unlockState() { xSemaphoreGive(stateMutex); }

String prefKey(int i, const char *name) { return String(i) + name; }

// Which zones the temperature knob sets (chosen on the page, per zone).
bool knobZone[3];
float knobApplied[3] = {NAN, NAN, NAN};  // the last knob value given to each zone

void saveEmergency(Zone &z) {
  prefs.putBool(prefKey(&z - zones, "emerg").c_str(), z.emergency);
}

void writePin(int pin, bool on) { digitalWrite(pin, on == ACTIVE_HIGH ? HIGH : LOW); }

void writeOutputs() {
  for (int i = 0; i < 3; i++) writePin(HEAT_PIN[i], zones[i].enabled && zones[i].call);
  Zone &hp = zones[HEATPUMP];
  // Holds its position in Off, so it only moves after the minimum off time.
  writePin(VALVE_PIN, hp.enabled && hp.valveCool == VALVE_ON_FOR_COOL);
}

// Shared by loading and the web page. Call with the state locked.
bool applySetting(int i, const char *key, float v) {
  Zone &z = zones[i];
  if (!isfinite(v)) return false;
  auto in = [&](float lo, float hi) { return v >= lo && v <= hi; };
  const bool hp = z.type == HEATPUMP, stove = z.type == STOVE, fanz = z.type == FANZONE;
  if (!strcmp(key, "mode")) {
    if (v != (int)v) return false;
    if (fanz ? !in(FZ_OFF, FZ_STOVE) : (v != OFF && v != HEAT && !(v == COOL && hp))) return false;
    if ((int)v != z.mode) setCall(z, false, millis(), true);
    z.mode = (int)v;
  } else if (!strcmp(key, "sensor")) {
    if (v != (int)v || v < 0 || v > 8 || v == 2 || v == 3) return false;  // 2, 3: wired, removed
    chooseSensor(z, (int)v, millis());
  } else if (!strcmp(key, "heat")) {
    if (!in(hp ? 10 : 5, hp ? 30 : fanz ? 40 : 35)) return false;
    z.heatSet = v;
  } else if (!strcmp(key, "cool")) {
    if (!hp || !in(16, 32)) return false;
    z.coolSet = v;
  } else if (!strcmp(key, "hyst")) {
    float hi = stove ? fminf(2.5f, 2.0f * (z.dropC - 0.25f)) : 2.5f;
    if (!in(0.5f, hi + 0.001f)) return false;
    z.hyst = v;
  } else if (!strcmp(key, "offset")) {
    if (!in(-5, 5)) return false;
    z.offset = v;
  } else if (!strcmp(key, "run")) {
    if (!fanz || !in(0, 1800)) return false;
    z.fanRunSec = v;
  } else if (!strcmp(key, "eshut")) {
    if (!stove || (v != 0 && v != 1)) return false;
    z.emergOn = v;
  } else if (!strcmp(key, "drop")) {
    if (!stove || !in(fmaxf(0.5f, z.hyst / 2.0f + 0.25f) - 0.001f, 5)) return false;
    z.dropC = v;
  } else if (!strcmp(key, "hours")) {
    if (!stove || !in(0.5f, 24)) return false;
    z.holdHours = v;
  } else if (!strcmp(key, "knob")) {
    if (v != 0 && v != 1) return false;
    if (v && !knobZone[i]) knobApplied[i] = NAN;  // takes the knob's value next second
    knobZone[i] = v;
  } else return false;
  return true;
}

bool changeSetting(int i, const char *key, const char *text) {
  if (i < 0 || i >= ZONE_COUNT) return false;
  if (!strcmp(key, "reset")) {
    if (zones[i].type != STOVE) return false;
    setEmergency(zones[i], false, millis());
    return true;
  }
  char *end;
  float v = strtof(text, &end);
  if (end == text || *end || !applySetting(i, key, v)) return false;
  prefs.putFloat(prefKey(i, key).c_str(), v);
  writeOutputs();
  return true;
}

void setupZone(int i) {
  Zone &z = zones[i];
  z = Zone{};
  z.type = i;
  z.enabled = i < ZONE_COUNT && (i == STOVE || (i == HEATPUMP && HEATPUMP_CONFIRMED) || (i == FANZONE && FAN_ENABLED));
  z.mode = OFF;
  z.emergOn = true;
  z.fanMode = FAN_AUTO;
  z.sensor = DEFAULT_SENSOR;
  z.heatSet = z.heldSet = i == FANZONE ? 24.0f : 20.0f;
  z.coolSet = 24.0f;
  z.hyst = 1.0f;
  z.fanRunSec = 300.0f;
  z.dropC = 1.42f;
  z.holdHours = 4.0f;
  z.fault = true;   // until the sensor gives a good reading
  z.lastChange = z.valveChange = millis();
  knobZone[i] = i == STOVE;  // the knob starts on the wood stove
  // drop before hyst, because the hysteresis limit depends on it
  for (const char *k : {"drop", "hyst", "mode", "sensor", "heat", "cool", "offset", "run", "hours", "knob", "eshut"}) {
    String key = prefKey(i, k);
    if (prefs.isKey(key.c_str())) applySetting(i, k, prefs.getFloat(key.c_str()));
  }
  z.emergency = i == STOVE && prefs.getBool(prefKey(i, "emerg").c_str(), false);
}

void readSensor(int i) {
  lockState();
  bool used = false;
  for (int k = 0; k < ZONE_COUNT; k++) if (zones[k].sensor == i + 1) used = true;
  if (!used) { sensorGood[i] = false; badReads[i] = 0; }
  unlockState();
  if (!used) return;  // unused sensor pins are left alone
  float c;
  bool ok = sensorRead(SENSOR_PIN[i], c);
  lockState();
  if (ok) {
    sensorTemp[i] = c;
    sensorGood[i] = true;
    badReads[i] = 0;
  } else if (++badReads[i] >= 3) sensorGood[i] = false;
  unlockState();
  sensorStart(SENSOR_PIN[i]);
}

// Read even when no zone uses it, so the page can show its data.
// The pins in use. If nothing answers, SDA and SCL are swapped and tried again,
// so a BME680 wired the other way round still works.
int bmeSda = SDA_PIN, bmeScl = SCL_PIN;

void startI2c() {
  Wire.begin(bmeSda, bmeScl, 100000);
  Wire.setTimeOut(20);
}

void readBme() {
  static BmeData fresh;
  static int misses = 0;
  bool ok = bmePoll(fresh);
  if (bmeAddress) misses = 0;
  else if (++misses >= 5) {  // 5 s with no answer: try the wires the other way round
    misses = 0;
    Wire.end();
    int t = bmeSda; bmeSda = bmeScl; bmeScl = t;
    startI2c();
  }
  static uint32_t gasSeen = 0, lastSave = 0;
  lockState();
  if (ok) {
    bme = fresh;
    sensorTemp[3] = fresh.c;
    sensorGood[3] = true;
    badReads[3] = 0;
    if (bmeGasCount != gasSeen) {  // a new gas reading, once a minute
      gasSeen = bmeGasCount;
      iaqUpdate(fresh.kohm, fresh.rh);
      // Save the learned baseline once an hour, so a restart keeps it.
      if (iaqValue >= 0 && millis() - lastSave >= 3600000UL) {
        lastSave = millis();
        prefs.putFloat("iaqbase", iaqBaseline);
      }
    }
  } else if (badReads[3] < 3 && ++badReads[3] >= 3) sensorGood[3] = false;
  unlockState();
}

// ---- Temperature knob: a potentiometer on GPIO 3 sets the target of every zone that
// has Knob: On on the page (the wood stove at first). Fully one way = 10 C, the middle
// = 20 C, fully the other way = 30 C, in 0.5 C steps. A heat pump in Cool mode gets
// it as its cool target (16 C at least). Turning the knob or changing the target on the
// page both work: the last one wins.
// No knob fitted? Set KNOB_PIN to -1: a loose pin reads random values.
const bool KNOB_REVERSED = true;  // true: clockwise is warmer with the outer legs wired as they are now
const int KNOB_PIN = 3;     // GPIO 3 is the only free ADC1 pin (ADC2 can't be used with Wi-Fi)
const float KNOB_MIN = 10.0f, KNOB_MAX = 30.0f;

float screenKnob = NAN;        // shown big on the screen for a moment after turning
uint32_t screenKnobUntil = 0;

// Call once a second with the state locked.
void readKnob() {
  if (KNOB_PIN < 0) return;
  static float seen = NAN;
  static int steady = 0;
  uint32_t sum = 0;
  for (int i = 0; i < 16; i++) sum += analogRead(KNOB_PIN);
  float part = constrain(sum / 16.0f / 4095.0f, 0.0f, 1.0f);
  if (KNOB_REVERSED) part = 1.0f - part;
  float c = roundf((KNOB_MIN + (KNOB_MAX - KNOB_MIN) * part) * 2) / 2;  // 0.5 C steps
  // Only act on a value held for 2 seconds, so a reading that flickers between two
  // steps does not keep changing the target.
  steady = c == seen ? steady + 1 : 0;
  seen = c;
  if (steady < 2) return;
  static float lastShown = NAN;
  if (!isnan(lastShown) && fabsf(c - lastShown) >= 0.5f) { screenKnob = c; screenKnobUntil = millis() + 5000; }
  lastShown = c;
  for (int i = 0; i < ZONE_COUNT; i++) {
    if (!knobZone[i] || !zones[i].enabled) continue;
    if (!isnan(knobApplied[i]) && fabsf(c - knobApplied[i]) < 0.5f) continue;
    knobApplied[i] = c;
    bool cool = zones[i].type == HEATPUMP && zones[i].mode == COOL;
    char text[8];
    snprintf(text, sizeof(text), "%.1f", cool ? fmaxf(c, 16.0f) : c);
    if (changeSetting(i, cool ? "cool" : "heat", text))
      Serial.printf("Knob: %s %s target %s C\n", NAMES[i], cool ? "cool" : "heat", text);
  }
}

// ---- Run time: how long each relay is on, by hour and by day, and a log of each run ----
// Four counters: wood stove heating, heat pump heating, heat pump cooling, fan running.
// Days follow the time zone chosen on the page; the clock comes from the internet (NTP).
#include <time.h>
// A fifth counts the stove with its air closed: zone on, not calling, not shut down (fire
// burning slowly). It is graphed but not put in the run log.
const int RT_CH = 5, RT_DAYS = 30, RT_RUNS = 40, RT_CLOSED = 4;
const char *RT_NAMES[RT_CH] = {"Wood stove heating", "Heat pump heating", "Heat pump cooling", "Fan running", "Wood stove, air closed"};
struct RtDay { uint32_t date; uint32_t sec[RT_CH]; };   // date = YYYYMMDD
struct Runtime {
  uint32_t version;
  uint32_t today;                   // YYYYMMDD, 0 = not known yet
  uint16_t hour[RT_CH][24];         // seconds on in each hour of today
  RtDay days[RT_DAYS];              // [0] = today, then the days before it
  uint32_t total[RT_CH];            // since counting began
} rt;
struct __attribute__((packed)) RtRun { uint32_t start, secs; uint8_t ch; };
struct __attribute__((packed)) RunLog { uint32_t version; uint8_t next, count; RtRun runs[RT_RUNS]; } runLog;
uint32_t runStart[RT_CH], runSecs[RT_CH];   // the run going on now (start 0 = clock not set yet)
uint32_t rtPending[RT_CH];                  // seconds counted before the clock was set
bool rtDirty = false;

// Canadian time zones, offered on the page
const char *TZ_RULES[] = {
  "NST3:30NDT,M3.2.0,M11.1.0", "AST4ADT,M3.2.0,M11.1.0", "EST5EDT,M3.2.0,M11.1.0", "CST6CDT,M3.2.0,M11.1.0",
  "CST6", "MST7MDT,M3.2.0,M11.1.0", "MST7", "PST8PDT,M3.2.0,M11.1.0"};
const int TZ_COUNT = 8;
int tzIndex = 2;        // Eastern until one is chosen
bool tzChosen = false;

// Rates, entered on the page, for cost and wood graphs. The page does the sums.
// 0 price ($/kWh), 1 stove kW, 2 heat pump heating kW, 3 heat pump cooling kW, 4 fan kW,
// 5 hours a load lasts with the air open, 6 with the air closed, 7 loads in a cord, 8 price of a cord ($)
const int RATE_COUNT = 9;
const char *RATE_KEYS[RATE_COUNT] = {"r_price", "r_stove", "r_hpheat", "r_hpcool", "r_fan", "r_open", "r_closed", "r_loads", "r_cord"};
const float RATE_MAX[RATE_COUNT] = {5, 30, 30, 30, 30, 72, 72, 2000, 5000};
float rates[RATE_COUNT];

bool clockSet() { return time(nullptr) > 1700000000; }

void rtLoad() {
  if (prefs.getBytes("rt", &rt, sizeof(rt)) != sizeof(rt) || rt.version != 2) { memset(&rt, 0, sizeof(rt)); rt.version = 2; }
  if (prefs.getBytes("runlog", &runLog, sizeof(runLog)) != sizeof(runLog) || runLog.version != 1 || runLog.next >= RT_RUNS) {
    memset(&runLog, 0, sizeof(runLog));
    runLog.version = 1;
  }
  for (int i = 0; i < RATE_COUNT; i++) rates[i] = prefs.getFloat(RATE_KEYS[i], 0);
  tzChosen = prefs.isKey("tz");
  tzIndex = constrain(prefs.getInt("tz", 2), 0, TZ_COUNT - 1);
}

void rtSave() {
  prefs.putBytes("rt", &rt, sizeof(rt));
  rtDirty = false;
}

bool rtChannelOn(int c) {
  if (c == 0) return zones[STOVE].enabled && zones[STOVE].call;
  if (c == RT_CLOSED) {
    const Zone &s = zones[STOVE];
    return s.enabled && s.mode != OFF && !s.call && !s.emergency && !s.fault;
  }
  if (c == 3) return ZONE_COUNT > 2 && zones[FANZONE].enabled && zones[FANZONE].call;
  const Zone &hp = zones[HEATPUMP];
  return ZONE_COUNT > 1 && hp.enabled && hp.call && hp.mode == (c == 1 ? HEAT : COOL);
}

void rtEndRun(int c) {
  if (runSecs[c] >= 5 && c != RT_CLOSED) {  // ignore blips; air-closed time is not a run
    runLog.runs[runLog.next] = RtRun{runStart[c], runSecs[c], (uint8_t)c};
    runLog.next = (runLog.next + 1) % RT_RUNS;
    if (runLog.count < RT_RUNS) runLog.count++;
    prefs.putBytes("runlog", &runLog, sizeof(runLog));
  }
  runSecs[c] = runStart[c] = 0;
}

// Call once a second with the state locked.
void rtTick() {
  bool synced = clockSet();
  time_t now = time(nullptr);
  int hour = 0;
  if (synced) {
    struct tm t;
    localtime_r(&now, &t);
    uint32_t date = (t.tm_year + 1900) * 10000 + (t.tm_mon + 1) * 100 + t.tm_mday;
    hour = t.tm_hour;
    if (date != rt.today) {  // a new day
      if (rt.today) memmove(&rt.days[1], &rt.days[0], sizeof(RtDay) * (RT_DAYS - 1));
      memset(&rt.days[0], 0, sizeof(RtDay));
      rt.days[0].date = date;
      memset(rt.hour, 0, sizeof(rt.hour));
      rt.today = date;
      rtSave();
    }
  }
  for (int c = 0; c < RT_CH; c++) {
    bool on = rtChannelOn(c);
    if (!on && runSecs[c]) rtEndRun(c);
    uint32_t add = on ? 1 : 0;
    if (on) {
      runSecs[c]++;
      rt.total[c]++;
    }
    if (synced) {
      if (runSecs[c] && !runStart[c]) runStart[c] = now - runSecs[c] + 1;
      add += rtPending[c];
      rtPending[c] = 0;
      if (add) {
        uint32_t inHour = rt.hour[c][hour] + add;
        rt.hour[c][hour] = inHour > 3600 ? 3600 : inHour;
        rt.days[0].sec[c] += add;
      }
    } else rtPending[c] += add;
    if (add) rtDirty = true;
  }
  static uint32_t lastSave = 0;
  if (rtDirty && millis() - lastSave >= 600000UL) {  // every 10 minutes, to spare the flash
    lastSave = millis();
    rtSave();
  }
}

#include "wireless.h"
#include "templog.h"
#include "web_control.h"
#include "weather.h"
#include "wateringlink.h"

// ---- Screen: 1.54" ST7789 IPS, 240 x 240, colour, on SPI.
// Pip's page, the room air and the watering timer, 42 seconds each in turn, and the knob page
// while the knob is turned. Drawn in strips of 24 rows; only strips that changed are sent.
#include <SPI.h>
const int TFT_SCK = 5, TFT_MOSI = 7, TFT_DC = 6, TFT_RST = 1, TFT_CS = -1;  // SCL, SDA, DC, RES, CS (-1: CS wired to GND)
const int TFT_BL = 11;                 // BLK: backlight
const int TFT_BRIGHT = 180;            // backlight, 0 to 255
const uint32_t TFT_HZ = 20000000;      // SPI clock, the same as the screen test that works
const int TFT_W = 240, TFT_H = 240, BAND = 24;
uint16_t band[TFT_W * BAND];           // one strip, colours ready to send
int bandTop;
uint32_t bandHash[TFT_H / BAND];       // what each strip showed, to send only changes

// A colour from red, green, blue (0 to 255), byte-swapped for sending.
constexpr uint16_t rgb(int r, int g, int b) {
  return (uint16_t)((((r & 0xF8) << 8) | ((g & 0xFC) << 3) | (b >> 3)) >> 8) |
         (uint16_t)((((r & 0xF8) << 8) | ((g & 0xFC) << 3) | (b >> 3)) << 8);
}
const uint16_t C_BG = rgb(10, 14, 20), C_TEXT = rgb(238, 242, 245), C_DIM = rgb(140, 155, 170),
               C_RED = rgb(235, 55, 50), C_ORANGE = rgb(255, 140, 0), C_YELLOW = rgb(255, 205, 0),
               C_GREEN = rgb(60, 205, 110), C_LIME = rgb(160, 215, 60), C_BLUE = rgb(60, 150, 255),
               C_TEAL = rgb(40, 200, 200), C_PURPLE = rgb(170, 90, 230);

// Between two colours: t = 0 gives a, 1 gives b.
uint16_t blend(int r1, int g1, int b1, int r2, int g2, int b2, float t) {
  t = constrain(t, 0.0f, 1.0f);
  return rgb(r1 + (r2 - r1) * t, g1 + (g2 - g1) * t, b1 + (b2 - b1) * t);
}
// Blue at 0, green at 0.5, red at 1: for temperatures and the knob's bar.
uint16_t heatColour(float t) {
  return t < 0.5f ? blend(60, 150, 255, 60, 205, 110, t * 2) : blend(60, 205, 110, 240, 60, 40, (t - 0.5f) * 2);
}

const uint8_t FONT[][5] PROGMEM = {  // 5x7, ' ' to '~', then a degree sign
  {0x00,0x00,0x00,0x00,0x00},{0x00,0x00,0x5F,0x00,0x00},{0x00,0x07,0x00,0x07,0x00},{0x14,0x7F,0x14,0x7F,0x14},
  {0x24,0x2A,0x7F,0x2A,0x12},{0x23,0x13,0x08,0x64,0x62},{0x36,0x49,0x55,0x22,0x50},{0x00,0x05,0x03,0x00,0x00},
  {0x00,0x1C,0x22,0x41,0x00},{0x00,0x41,0x22,0x1C,0x00},{0x14,0x08,0x3E,0x08,0x14},{0x08,0x08,0x3E,0x08,0x08},
  {0x00,0x50,0x30,0x00,0x00},{0x08,0x08,0x08,0x08,0x08},{0x00,0x60,0x60,0x00,0x00},{0x20,0x10,0x08,0x04,0x02},
  {0x3E,0x51,0x49,0x45,0x3E},{0x00,0x42,0x7F,0x40,0x00},{0x42,0x61,0x51,0x49,0x46},{0x21,0x41,0x45,0x4B,0x31},
  {0x18,0x14,0x12,0x7F,0x10},{0x27,0x45,0x45,0x45,0x39},{0x3C,0x4A,0x49,0x49,0x30},{0x01,0x71,0x09,0x05,0x03},
  {0x36,0x49,0x49,0x49,0x36},{0x06,0x49,0x49,0x29,0x1E},{0x00,0x36,0x36,0x00,0x00},{0x00,0x56,0x36,0x00,0x00},
  {0x08,0x14,0x22,0x41,0x00},{0x14,0x14,0x14,0x14,0x14},{0x00,0x41,0x22,0x14,0x08},{0x02,0x01,0x51,0x09,0x06},
  {0x32,0x49,0x79,0x41,0x3E},{0x7E,0x11,0x11,0x11,0x7E},{0x7F,0x49,0x49,0x49,0x36},{0x3E,0x41,0x41,0x41,0x22},
  {0x7F,0x41,0x41,0x22,0x1C},{0x7F,0x49,0x49,0x49,0x41},{0x7F,0x09,0x09,0x09,0x01},{0x3E,0x41,0x49,0x49,0x7A},
  {0x7F,0x08,0x08,0x08,0x7F},{0x00,0x41,0x7F,0x41,0x00},{0x20,0x40,0x41,0x3F,0x01},{0x7F,0x08,0x14,0x22,0x41},
  {0x7F,0x40,0x40,0x40,0x40},{0x7F,0x02,0x0C,0x02,0x7F},{0x7F,0x04,0x08,0x10,0x7F},{0x3E,0x41,0x41,0x41,0x3E},
  {0x7F,0x09,0x09,0x09,0x06},{0x3E,0x41,0x51,0x21,0x5E},{0x7F,0x09,0x19,0x29,0x46},{0x46,0x49,0x49,0x49,0x31},
  {0x01,0x01,0x7F,0x01,0x01},{0x3F,0x40,0x40,0x40,0x3F},{0x1F,0x20,0x40,0x20,0x1F},{0x3F,0x40,0x38,0x40,0x3F},
  {0x63,0x14,0x08,0x14,0x63},{0x07,0x08,0x70,0x08,0x07},{0x61,0x51,0x49,0x45,0x43},{0x00,0x7F,0x41,0x41,0x00},
  {0x02,0x04,0x08,0x10,0x20},{0x00,0x41,0x41,0x7F,0x00},{0x04,0x02,0x01,0x02,0x04},{0x40,0x40,0x40,0x40,0x40},
  {0x00,0x01,0x02,0x04,0x00},{0x20,0x54,0x54,0x54,0x78},{0x7F,0x48,0x44,0x44,0x38},{0x38,0x44,0x44,0x44,0x20},
  {0x38,0x44,0x44,0x48,0x7F},{0x38,0x54,0x54,0x54,0x18},{0x08,0x7E,0x09,0x01,0x02},{0x0C,0x52,0x52,0x52,0x3E},
  {0x7F,0x08,0x04,0x04,0x78},{0x00,0x44,0x7D,0x40,0x00},{0x20,0x40,0x44,0x3D,0x00},{0x7F,0x10,0x28,0x44,0x00},
  {0x00,0x41,0x7F,0x40,0x00},{0x7C,0x04,0x18,0x04,0x78},{0x7C,0x08,0x04,0x04,0x78},{0x38,0x44,0x44,0x44,0x38},
  {0x7C,0x14,0x14,0x14,0x08},{0x08,0x14,0x14,0x18,0x7C},{0x7C,0x08,0x04,0x04,0x08},{0x48,0x54,0x54,0x54,0x20},
  {0x04,0x3F,0x44,0x40,0x20},{0x3C,0x40,0x40,0x20,0x7C},{0x1C,0x20,0x40,0x20,0x1C},{0x3C,0x40,0x30,0x40,0x3C},
  {0x44,0x28,0x10,0x28,0x44},{0x0C,0x50,0x50,0x50,0x3C},{0x44,0x64,0x54,0x4C,0x44},{0x00,0x08,0x36,0x41,0x00},
  {0x00,0x00,0x7F,0x00,0x00},{0x00,0x41,0x36,0x08,0x00},{0x10,0x08,0x08,0x10,0x08},{0x00,0x06,0x09,0x09,0x06},
};
const char DEG = 0x7F;  // the degree sign's place in FONT

// ---- Talking to the ST7789 ----
// The bus is set up once in tftStart and never changed: only the screen uses it. Setting
// it up again for each command can twitch the clock line, and with CS wired to ground one
// extra clock tick puts every later byte one bit out, so the screen shows nothing.
void tftCommand(uint8_t c, const uint8_t *data = nullptr, size_t n = 0) {
  if (TFT_CS >= 0) digitalWrite(TFT_CS, LOW);
  digitalWrite(TFT_DC, LOW);
  SPI.transfer(c);
  digitalWrite(TFT_DC, HIGH);
  if (n) SPI.writeBytes(data, n);
  if (TFT_CS >= 0) digitalWrite(TFT_CS, HIGH);
}

// Wakes it and sets it up. Safe to repeat: done each minute too, so a screen that was
// unplugged and plugged back in comes back by itself.
void tftWake() {
  static const uint8_t colours[] = {0x55}, turn[] = {0x00};
  tftCommand(0x11);                  // out of sleep
  delay(120);
  tftCommand(0x3A, colours, 1);      // 16-bit colour
  tftCommand(0x36, turn, 1);         // the right way up
  tftCommand(0x21);                  // IPS panels need their colours inverted
  tftCommand(0x13);                  // normal display
  tftCommand(0x29);                  // display on
  memset(bandHash, 0, sizeof(bandHash));  // send the whole picture again
}

void tftStart() {
  for (int pin : {TFT_CS, TFT_DC, TFT_RST}) if (pin >= 0) { pinMode(pin, OUTPUT); digitalWrite(pin, HIGH); }
  static bool begun = false;
  if (!begun) {
    begun = true;
    SPI.begin(TFT_SCK, -1, TFT_MOSI, -1);
    // Set once, and BEFORE the reset, so the clock is already at its resting level (high)
    SPI.setFrequency(TFT_HZ);
    SPI.setBitOrder(MSBFIRST);
    SPI.setDataMode(SPI_MODE3);
  }
  delay(1);
  digitalWrite(TFT_RST, LOW);
  delay(10);
  digitalWrite(TFT_RST, HIGH);
  delay(120);
  tftCommand(0x01);                  // software reset
  delay(150);
  tftWake();
  delay(110);
  analogWrite(TFT_BL, TFT_BRIGHT);
}

void sendBand() {
  uint8_t cols[] = {0, 0, 0, TFT_W - 1}, rows[] = {0, (uint8_t)bandTop, 0, (uint8_t)(bandTop + BAND - 1)};
  tftCommand(0x2A, cols, 4);
  tftCommand(0x2B, rows, 4);
  tftCommand(0x2C, (const uint8_t *)band, sizeof(band));
}

// ---- Drawing, into the current strip ----
void rect(int x, int y, int w, int h, uint16_t c) {
  int y0 = max(y, bandTop), y1 = min(y + h, bandTop + BAND);
  int x0 = max(x, 0), x1 = min(x + w, TFT_W);
  for (int yy = y0; yy < y1; yy++)
    for (int xx = x0; xx < x1; xx++) band[(yy - bandTop) * TFT_W + xx] = c;
}

// Text at pixel x, y. Size 1 = 6 x 8 per letter, size 2 = 12 x 16, and so on.
int text(int x, int y, const char *s, int size, uint16_t c) {
  if (y > bandTop + BAND || y + 8 * size < bandTop) return x + strlen(s) * 6 * size;  // not in this strip
  for (; *s; s++) {
    uint8_t ch = (uint8_t)*s;
    if (ch < 32 || ch > 127) ch = '?';
    for (int col = 0; col < 5; col++) {
      uint8_t bits = pgm_read_byte(&FONT[ch - 32][col]);
      for (int row = 0; row < 7; row++)
        if (bits & (1 << row)) rect(x + col * size, y + row * size, size, size, c);
    }
    x += 6 * size;
  }
  return x;
}

int textWidth(const char *s, int size) { return strlen(s) * 6 * size - size; }
void centred(int y, const char *s, int size, uint16_t c) { text((TFT_W - textWidth(s, size)) / 2, y, s, size, c); }
void rightText(int y, const char *s, int size, uint16_t c) { text(TFT_W - 6 - textWidth(s, size), y, s, size, c); }

// Up to `lines` lines of size 2 text, broken at spaces.
void wrapped(int y, String s, int lines, uint16_t c) {
  const int per = 19;
  for (int n = 0; n < lines && s.length(); n++) {
    int cut = s.length() <= per ? s.length() : s.lastIndexOf(' ', per);
    if (cut <= 0) cut = min((int)s.length(), per);
    text(6, y + n * 20, s.substring(0, cut).c_str(), 2, c);
    s = s.substring(cut);
    s.trim();
  }
}

uint16_t iaqColour(int v) {
  return v <= 50 ? C_GREEN : v <= 100 ? C_LIME : v <= 150 ? C_YELLOW : v <= 200 ? C_ORANGE : v <= 300 ? C_RED : C_PURPLE;
}

// Knob page: the knob's target, big, a colour bar from 10 to 30, and the zones it sets.
void drawKnobPage() {
  char line[24];
  float t = (screenKnob - KNOB_MIN) / (KNOB_MAX - KNOB_MIN);
  centred(10, "Knob", 2, C_DIM);
  snprintf(line, sizeof(line), "%.1f%c", screenKnob, DEG);
  centred(42, line, 6, heatColour(t));
  rect(8, 108, 224, 28, C_DIM);
  rect(10, 110, 220, 24, C_BG);
  int fill = (int)roundf(t * 216);
  for (int x = 0; x < fill; x++) rect(12 + x, 112, 1, 20, heatColour(x / 216.0f));
  text(8, 144, "10", 2, C_DIM);
  centred(144, "20", 2, C_DIM);
  rightText(144, "30", 2, C_DIM);
  String who;
  for (int i = 0; i < ZONE_COUNT; i++)
    if (knobZone[i] && zones[i].enabled) who += (who.length() ? ", " : "") + String(NAMES[i]);
  wrapped(186, who.length() ? String("Sets: ") + who : String("No zone follows the knob"), 2, C_TEXT);
}

// Room air page: the BME680's temperature, humidity, pressure and air quality.
void drawAirPage() {
  char line[24];
  text(6, 10, "Room air", 2, C_DIM);
  snprintf(line, sizeof(line), "%.1f%c", bme.c, DEG);
  centred(42, line, 5, heatColour((bme.c - 15) / 15));
  snprintf(line, sizeof(line), "Humidity %.0f%%", bme.rh);
  text(6, 104, line, 2, C_TEXT);
  snprintf(line, sizeof(line), "Pressure %.0f hPa", bme.hpa);
  text(6, 128, line, 2, C_TEXT);
  text(6, 164, "Air quality", 2, C_DIM);
  if (iaqValue >= 0) {
    snprintf(line, sizeof(line), "%d", iaqValue);
    int x = text(6, 190, line, 4, iaqColour(iaqValue));
    text(x + 12, 198, iaqLabel(iaqValue), 2, iaqColour(iaqValue));
  } else {
    snprintf(line, sizeof(line), "Learning %d min", iaqWaitMinutes());
    text(6, 196, line, 2, C_YELLOW);
  }
}

// ---- Pip, drawn like the Home hub's Pip: pixel Pip floating in a sky, with snowy
// mountains behind, and a speech bubble. 5-pixel blocks.
constexpr uint16_t hx(uint32_t h) { return rgb(h >> 16, (h >> 8) & 255, h & 255); }
const int PB = 5;                 // block size
const int SCENE_H = 130;          // 26 blocks of sky and ground
uint8_t pipShape[16][22];         // 0 outside, 1 body, 2 edge, 3 highlight

void buildPip() {
  static bool built = false;
  if (built) return;
  built = true;
  const float circ[5][3] = {{11, 9, 6.2f}, {5.5f, 11, 4.3f}, {16.5f, 11, 4.3f}, {14, 6, 4.2f}, {8, 6.5f, 3.6f}};
  bool m[16][22] = {};
  for (int y = 0; y < 15; y++)
    for (int x = 0; x < 22; x++)
      for (auto &c : circ) {
        float dx = x + 0.5f - c[0], dy = y + 0.5f - c[1];
        if (dx * dx + dy * dy <= c[2] * c[2]) m[y][x] = true;
      }
  auto in = [&](int x, int y) { return y >= 0 && y < 16 && x >= 0 && x < 22 && m[y][x]; };
  for (int y = 0; y < 16; y++)
    for (int x = 0; x < 22; x++) {
      if (!m[y][x]) { pipShape[y][x] = 0; continue; }
      bool edge = !in(x - 1, y) || !in(x + 1, y) || !in(x, y - 1) || !in(x, y + 1);
      bool hi = (!in(x, y - 2) || !in(x - 2, y)) && x < 12 && y < 10;
      pipShape[y][x] = edge ? 2 : hi ? 3 : 1;
    }
}

// Shapes from the widget: x, y pairs on Pip's grid
const int8_t EYE_N[] = {7,9, 8,9, 7,10, 8,10, 13,9, 14,9, 13,10, 14,10};
const int8_t EYE_BLINK[] = {7,10, 8,10, 13,10, 14,10};
const int8_t EYE_HAPPY[] = {7,9, 8,9, 6,10, 9,10, 13,9, 14,9, 12,10, 15,10};
const int8_t EYE_XX[] = {7,8, 8,9, 7,10, 14,8, 13,9, 14,10};
const int8_t M_FLAT[] = {10,12, 11,12, 12,12};
const int8_t M_SMILE[] = {9,11, 13,11, 10,12, 11,12, 12,12};
const int8_t M_OPEN[] = {10,12, 11,12, 12,12, 10,13, 12,13};
const int8_t M_TINY[] = {11,12};
const int8_t FEET[] = {7,15, 8,15, 13,15, 14,15};
const int8_t BOLT[] = {0,0, -1,1, -2,2, -1,2, 0,2, -1,3, -2,4, -3,5};

void block(int ox, int oy, int x, int y, uint16_t c) { rect(ox + x * PB, oy + y * PB, PB, PB, c); }
template <size_t N> void shape(const int8_t (&p)[N], int ox, int oy, int dx, int dy, uint16_t c) {
  for (size_t i = 0; i + 1 < N; i += 2) block(ox, oy, p[i] + dx, p[i + 1] + dy, c);
}
void glyph(const char *const *rows, int n, int ox, int oy, int x, int y, uint16_t c) {
  for (int j = 0; j < n; j++)
    for (int i = 0; rows[j][i]; i++)
      if (rows[j][i] == '#') block(ox, oy, x + i, y + j, c);
}

enum Scene { SC_DAY, SC_SUNNY, SC_NIGHT, SC_SNOW, SC_STORM, SC_CLOUDY, SC_RAIN, SC_FOG, SC_STAGE };

// The real weather as one of Pip's skies, like the widget's "Live weather" background
int weatherScene() {
  int c = weather.code;
  if (c >= 95) return SC_STORM;
  if ((c >= 71 && c <= 77) || c == 85 || c == 86) return SC_SNOW;
  if ((c >= 51 && c <= 67) || (c >= 80 && c <= 82)) return SC_RAIN;
  if (c == 45 || c == 48) return SC_FOG;
  if (!weather.isDay) return SC_NIGHT;
  if (c == 3 || c == 2) return SC_CLOUDY;
  return SC_SUNNY;
}

// Pip's scene, the same as the Home hub's Pip (home-hub\web\pip.js): a 48 x 26 grid of
// 5-pixel blocks, which is exactly the screen's width. Snowy mountains in every sky.
const int GW = 48, GH = 26, HZ = 23, SIDE = 8, P_OX = 5 + SIDE, P_OY = 4;
void cells(int x, int y, int w, int h, uint16_t c) { rect(x * PB, y * PB, w * PB, h * PB, c); }
void cell(int x, int y, uint16_t c) { cells(x, y, 1, 1, c); }

void drawScene(int sc, uint32_t f) {
  static const uint32_t SKY[9][3] = {{0x9fd8f5, 0xb8e3f8, 0xd2eef9}, {0x7fcbf5, 0xa6dcf8, 0xffe8a3},
                                     {0x1d2747, 0x26315a, 0x313d6b}, {0xb8c4d6, 0xcdd6e3, 0xe2e8f0},
                                     {0x343b4e, 0x3f475b, 0x4b5468}, {0xa8b8c8, 0xb8c6d4, 0xc8d4de},
                                     {0x76838f, 0x8a96a1, 0x9fa9b3}, {0xc8ccd0, 0xd4d8dc, 0xe0e3e6},
                                     {0x1e1538, 0x2a1d4a, 0x3a2560}};
  static const uint32_t GROUND[9][3] = {{0x7cc46b, 0x5aa64f, 0x4a8f42}, {0x86cf6f, 0x5aa64f, 0x4a8f42},
                                        {0x2f5a43, 0x24402f, 0x1c3326}, {0xf4f8fb, 0xe2e8ef, 0xc8d2dc},
                                        {0x4a5f52, 0x3d5246, 0x30443a}, {0x7cb46b, 0x5a9a4f, 0x4a8442},
                                        {0x6c8a74, 0x5f7d68, 0x4e6a57}, {0x9aa8a0, 0x8a988f, 0x7a887f},
                                        {0x8a6a4a, 0x5e4632, 0x4a3626}};   // stage: rocking out
  static const uint32_t LIGHTS[4] = {0xff7ad9, 0x7ae0ff, 0xffe27a, 0x9dff7a};
  static const uint8_t STARS[] = {3,5, 9,3, 14,1, 19,4, 28,2, 33,7, 38,2, 44,6, 6,10, 41,12, 36,16, 2,15, 31,14};
  static const int8_t PEAKS[5][3] = {{7, 11, 1}, {26, 6, 1}, {42, 9, 1}, {16, 14, 0}, {35, 13, 0}};  // x, top, back
  bool dark = sc == SC_NIGHT || sc == SC_STORM || sc == SC_STAGE;
  for (int i = 0; i < 3; i++) cells(0, i * 8, GW, 8, hx(SKY[sc][i]));
  if (sc == SC_STAGE)   // two dotted spotlight beams, changing colour each beat
    for (int y = 0; y < HZ; y += 2) {
      int x = (int)floorf(1 + y * .55f);
      cell(x, y, hx(LIGHTS[(f / 3) % 4]));
      cell(GW - 1 - x, y + 1, hx(LIGHTS[(f / 3 + 2) % 4]));
    }
  if (sc == SC_NIGHT) {
    for (int i = 0; i < (int)sizeof(STARS); i += 2) if ((f + i) % 5) cell(STARS[i], STARS[i + 1], hx(0xfff6c8));
    uint16_t moon = hx(0xf3efd0);
    cells(42, 2, 2, 1, moon); cells(41, 3, 1, 2, moon); cells(42, 5, 2, 1, moon);
  }
  if (sc == SC_SUNNY) {
    cells(41, 3, 3, 3, hx(0xf5c842));
    static const int8_t A[] = {40,2, 44,2, 40,6, 44,6}, B[] = {42,1, 39,4, 45,4, 42,7};
    const int8_t *r = f % 2 ? A : B;
    for (int i = 0; i < 8; i += 2) cell(r[i], r[i + 1], hx(0xf2a541));
  }
  for (int layer = 1; layer >= 0 && sc != SC_STAGE; layer--)   // snowy mountains
    for (int x = 0; x < GW; x++) {
      int top = HZ, pk = -1;
      for (int p = 0; p < 5; p++)
        if (PEAKS[p][2] == layer) { int t = PEAKS[p][1] + abs(x - PEAKS[p][0]); if (t < top) { top = t; pk = p; } }
      if (pk < 0) continue;
      cells(x, top, 1, HZ - top, hx(layer ? (dark ? 0x3a4260 : 0xa3b4cf) : (dark ? 0x2e3550 : 0x8396b6)));
      int cap = PEAKS[pk][1] + 4 + (x * 7 % 3);
      if (top < cap) cells(x, top, 1, cap - top, hx(x < PEAKS[pk][0] ? (dark ? 0xc8d0e0 : 0xffffff) : (dark ? 0xa0aac0 : 0xdde6f2)));
    }
  if (!dark && sc != SC_SNOW && sc != SC_STAGE) {   // clouds drifting across
    bool grey = sc == SC_RAIN || sc == SC_CLOUDY;
    for (int k = 0; k < (grey ? 4 : 2); k++) {
      int x = (int)((f / (4 + k * 2) + 3 + k * 19) % 56) - 6, y = 1 + k * 3;
      uint16_t c = hx(grey ? 0xe4e9ee : 0xf4fbff);
      cells(x + 1, y, 3, 1, c); cells(x, y + 1, 5, 1, c);
    }
  }
  if (sc == SC_FOG) for (int i = 0; i < 6; i++) cells((int)((f / 5 + i * 9) % 54) - 6, 8 + i * 2, 8, 1, hx(0xeef0f2));
  cells(0, HZ, GW, 1, hx(GROUND[sc][0]));
  cells(0, HZ + 1, GW, GH - HZ - 1, hx(GROUND[sc][1]));
  for (int x : {2, 9, 17, 25, 33, 41}) { cell(x, HZ - 1, hx(GROUND[sc][0])); cell(x + 1, HZ + 2, hx(GROUND[sc][2])); }
  if (sc == SC_RAIN || sc == SC_STORM)
    for (int i = 0, x = 1; x < GW; i++, x += 4) cells(x, (f * 3 + i * 7) % (HZ - 1), 1, 2, hx(0xb5c0ca));
  if (sc == SC_SNOW)
    for (int i = 0; i < 16; i++) cell((1 + i * 3 + f / 4 % 2) % GW, (f + i * 5) % HZ, hx(0xffffff));
}

// Holidays: Pip's outfits from pip-festive.json, the same as the watch (festive.h is
// made by buddy\make-watch-festive.ps1). Today's, or nullptr.
const int GOKU_DAY = 14;   // FESTIVE[14] in festive.h: red headband, golden aura
const FestiveEvent *festiveToday() {
  if (!clockSet()) return nullptr;
  time_t now = time(nullptr);
  struct tm t;
  localtime_r(&now, &t);
  const FestiveEvent *found[4];
  int n = 0;
  for (const FestiveDay &d : FESTIVE_DAYS)
    if (n < 4 && d.y == t.tm_year + 1900 && d.m == t.tm_mon + 1 && d.d == t.tm_mday) found[n++] = &FESTIVE[d.ev];
  return n ? found[t.tm_min % n] : nullptr;
}

// What Pip says, by the hub's rules (PipLine is in pipline.h). Trouble comes first and stays up.

int pipNewsList(PipLine *out, int max, const FestiveEvent *fest) {
  int n = 0, bad = 0;
  PipLine trouble[3];
  // a calm sky: the real weather when known, otherwise day or night by the clock
  int calm = SC_DAY;
  if (weather.ok && millis() - weather.at < 3UL * 3600000) calm = weatherScene();
  else if (clockSet()) {
    time_t now = time(nullptr);
    struct tm t;
    localtime_r(&now, &t);
    if (t.tm_hour >= 21 || t.tm_hour < 6) calm = SC_NIGHT;
  }
  auto add = [&](PipLine *list, int &k, int lim, int sc, int mood, int zone, const char *fmt, const char *name, float v) {
    if (k >= lim) return;
    PipLine &l = list[k++];
    l.scene = sc; l.mood = mood; l.zone = zone; l.party = false;
    snprintf(l.text, sizeof(l.text), fmt, name, v, DEG);
  };
  bool resting = true;
  for (int i = 0; i < ZONE_COUNT; i++) {
    const Zone &z = zones[i];
    if (!z.enabled) continue;
    if (z.mode) resting = false;
    if (z.emergency) add(trouble, bad, 3, SC_STORM, M_ALARM, i, "%s is in emergency shutdown!", NAMES[i], 0);
    else if (z.type == STOVE && !z.fault && z.temp >= OVERTEMP_C) add(trouble, bad, 3, SC_STORM, M_ALARM, i, "%s sensor is very hot!", NAMES[i], 0);
    else if (z.fault && (z.type == FANZONE ? z.mode == FZ_AUTO : z.mode != OFF)) add(out, n, max, calm, M_PUZZLED, i, "%s sensor needs a look", NAMES[i], 0);
    else if (z.type == FANZONE) { if (z.call) add(out, n, max, calm, M_CALM, i, "%s is running", NAMES[i], 0); }
    else if (z.call && z.mode == COOL) add(out, n, max, SC_SNOW, M_HAPPY, i, "%s is cooling to %.1f%c", NAMES[i], z.coolSet);
    else if (z.call) add(out, n, max, SC_SUNNY, M_WARM, i, "%s is heating to %.1f%c", NAMES[i], z.heatSet);
    else if (z.mode) add(out, n, max, calm, M_CALM, i, "%s is comfy at %.1f%c", NAMES[i], z.temp);
  }
  // the watering timer, by the hub's rules, from its one line of news
  if (wtKey.length()) {
    bool fresh = wtAt && millis() - wtAt < 5UL * 60000;
    String s = wtSay;
    s.toLowerCase();
    char text[48];
    if (wtStatus == WT_OK && fresh && wtSay[0]) {
      strlcpy(text, wtSay, sizeof(text));
      if (s.indexOf("safety") >= 0 || s.indexOf("shut") >= 0) add(trouble, bad, 3, SC_STORM, M_ALARM, -1, "%s", text, 0);
      else if (s.indexOf("thirsty") >= 0) add(out, n, max, SC_SUNNY, M_PUZZLED, -1, "%s", text, 0);
      else if (s.indexOf("drink") >= 0 || s.indexOf("watering ") == 0) add(out, n, max, SC_RAIN, M_HAPPY, -1, "%s", text, 0);
      else if (s.indexOf("paused") >= 0) add(out, n, max, calm, M_SLEEPY, -1, "%s", text, 0);
      else if (s.indexOf("heater") >= 0) add(out, n, max, SC_SUNNY, M_WARM, -1, "%s", text, 0);
      else add(out, n, max, calm, M_CALM, -1, "%s", text, 0);
    } else if (wtStatus == WT_DENIED) add(out, n, max, calm, M_PUZZLED, -1, "%s", "The watering timer said no to my key", 0);
    else if (wtStatus == WT_AWAY || (wtAt && !fresh)) add(out, n, max, calm, M_PUZZLED, -1, "%s", "I can't find the watering timer board", 0);
  }
  if (bad) { for (int k = 0; k < bad && k < max; k++) out[k] = trouble[k]; return min(bad, max); }
  // birthdays: first, in a party hat
  if (clockSet()) {
    time_t now = time(nullptr);
    struct tm t;
    localtime_r(&now, &t);
    uint16_t today = (t.tm_mon + 1) * 100 + t.tm_mday;
    PipLine bday[MAX_USERS];
    int nb = 0;
    for (int u = 0; u < userCount && nb < MAX_USERS; u++)
      if (users[u].bday == today) {
        PipLine &l = bday[nb++];
        l.scene = SC_SUNNY; l.mood = M_HAPPY; l.zone = -1; l.party = true;
        snprintf(l.text, sizeof(l.text), "Happy birthday, %s! Power up!", users[u].name.c_str());
      }
    if (nb) {
      int keep = min(n, max - nb);
      for (int k = keep - 1; k >= 0; k--) out[k + nb] = out[k];
      for (int k = 0; k < nb && k < max; k++) out[k] = bday[k];
      n = min(max, keep + nb);
    }
  }
  if (resting && n < max) { PipLine &l = out[n++]; l.party = false; l.scene = SC_NIGHT; l.mood = M_SLEEPY; l.zone = -1; strlcpy(l.text, "All the heating is off", sizeof(l.text)); }
  if (weather.ok && millis() - weather.at < 3UL * 3600000 && n < max) {   // the forecast, as on Pip's widget
    PipLine &l = out[n++]; l.party = false;
    l.scene = weatherScene(); l.mood = M_CALM; l.zone = -1;
    snprintf(l.text, sizeof(l.text), "Now %.0f%c %s\nTmrw %.0f%c/%.0f%c %s", weather.temp, DEG, weatherWord(weather.code),
             weather.hi[1], DEG, weather.lo[1], DEG, weatherWord(weather.dayCode[1]));
  }
  if (fest && n < max) {
    PipLine &l = out[n++]; l.party = false;
    l.scene = fest->sky == 2 ? SC_NIGHT : fest->sky == 1 ? SC_SUNNY : SC_DAY; l.mood = M_HAPPY; l.zone = -1;
    strlcpy(l.text, fest->say, sizeof(l.text));
  }
  if (!n) { PipLine &l = out[n++]; l.party = false; l.scene = calm; l.mood = M_CALM; l.zone = -1; strlcpy(l.text, "Looking around the house", sizeof(l.text)); }
  return n;
}

// Pip's page, the usual one: the Home hub's Pip, a speech bubble, and every zone below.
// What Pip says changes every 6 seconds; trouble stays up.
// Pip dances while desktop Pip dances to Spotify, exactly as the hub's Pip does: a stage with
// spotlights, an equalizer each side, headphones, and notes floating up. Not when something
// is wrong: then it is the storm as usual.
// The hub's frame counter: a frame every 0.16 s while he dances, every 0.32 s otherwise.
uint32_t pipFrame = 0;
PipLine pipLines[8];
int pipCount = 1, pipNow = 0;
const FestiveEvent *pipFest = nullptr;
bool pipJam = false;
bool pipPowered = false;   // a zone is heating, or it's someone's birthday: Super Saiyan

// Once per frame, before the strips: what Pip says, so it is not worked out for every strip.
void pipPrepare() {
  pipFest = festiveToday();
  pipCount = pipNewsList(pipLines, 8, pipFest);
  pipNow = (millis() / 6000) % pipCount;
  pipJam = deskJamming() && pipLines[pipNow].mood != M_ALARM;   // only while desktop Pip dances to Spotify
  pipPowered = false;
  for (int i = 0; i < ZONE_COUNT; i++) {
    const Zone &z = zones[i];
    if (z.enabled && z.call && z.type != FANZONE && z.mode != COOL) pipPowered = true;
  }
  for (int i = 0; i < pipCount; i++) if (pipLines[i].party) pipPowered = true;
}

// The hub's equalizer bar heights, 4 to 12 cells (the same sum, so the same dance)
int eqBar(int b, int i) { return 4 + ((b * 7 + i * 5 + (b * i) % 3 * 3) % 9 + 9) % 9; }

bool pipAt(int x, int y) { return y >= 0 && y < 16 && x >= 0 && x < 22 && pipShape[y][x]; }
// The aura's box on Pip's grid
const int PA_X = -6, PA_Y = -7, PA_W = 34, PA_H = 28;
void drawPipPage() {
  buildPip();
  uint32_t f = pipFrame;
  const FestiveEvent *fest = pipFest;
  const PipLine &now = pipLines[pipNow];
  bool jam = pipJam;
  int beat = f / 3, since = f % 3;   // about 3 frames a beat
  int sc = jam ? SC_STAGE : now.scene, mood = now.mood;
  bool alarm = mood == M_ALARM, dark = sc == SC_NIGHT || sc == SC_STORM || sc == SC_STAGE;
  static const uint32_t LIGHTS[4] = {0xff7ad9, 0x7ae0ff, 0xffe27a, 0x9dff7a};
  drawScene(sc, f);
  // Pip powers up into a Super Saiyan while a zone is heating or on a birthday: the Goku Day
  // headband and a big flaming aura (no hair: he's a cloud). When everything is comfy he is
  // plain Zip Pip. Other holidays bring their own outfit instead, unless it's a birthday.
  bool saiyan = pipPowered && (!fest || now.party || pipLines[0].party || fest == &FESTIVE[GOKU_DAY]);
  if (saiyan) fest = &FESTIVE[GOKU_DAY];
  if (fest && fest->nFx && !alarm) {   // holiday sparkle
    static const uint8_t TW[] = {3,3, 9,1, 33,2, 41,8, 2,12, 38,15, 24,0, 6,6, 44,20, 1,19, 15,0, 36,2};
    if (fest->effect == 1)
      for (int i = 0; i < 16; i++) cell(1 + i * 3, (f * 2 + i * 7) % HZ, hx(fest->fx[(i + f / 3) % fest->nFx]));
    if (fest->effect == 2)
      for (int i = 0; i < (int)sizeof(TW); i += 2) if ((f + i / 2) % 3) cell(TW[i], TW[i + 1], hx(fest->fx[(i / 2) % fest->nFx]));
  }

  if (jam) {   // the equalizer: green, then yellow, then red as a bar grows; a white peak falls slowly
    static const int EQ_X[] = {4, 6, 41, 43};
    for (int i = 0; i < 4; i++) {
      int x = EQ_X[i], h = max(1, eqBar(beat, i) - since * 2), cap = 0;
      for (int k = 0; k < 5; k++) cap = max(cap, eqBar(beat - k, i) - (k * 3 + since) / 2);
      cells(x, HZ - min(h, 6), 1, min(h, 6), hx(0x66bb6a));
      if (h > 6) cells(x, HZ - min(h, 10), 1, min(h, 10) - 6, hx(0xf5d547));
      if (h > 10) cells(x, HZ - h, 1, h - 10, hx(0xe8605a));
      if (cap > h) cell(x, HZ - 1 - cap, hx(0xffffff));
    }
  }

  // Pip: dancing, he sways each beat and hops on it
  int fx = P_OX + (alarm && f % 3 == 0 ? 1 : jam ? (beat % 2 ? 1 : -1) : 0);
  int fy = P_OY + (alarm ? (int)(f % 2) : jam ? since - 1 : mood == M_HAPPY ? (f % 2 ? -1 : 1) : f % 4 < 2 ? 0 : 1);
  if (saiyan) fy += 2;   // room above him for his aura
  // His colour: Zip (desktop Pip's lemon yellow, "lemon" in pip-festive.json), greyed in a
  // storm the way the hub greys desktop Pip's colours.
  static const uint32_t ZIP[3] = {0xf4d65c, 0xcfb23c, 0xfaea9c};
  auto grey = [](uint32_t c) {   // 55% of the way to 4a5a60
    int r = (c >> 16) * .45f + 0x4a * .55f, g = ((c >> 8) & 255) * .45f + 0x5a * .55f, b = (c & 255) * .45f + 0x60 * .55f;
    return (uint32_t)(r << 16 | g << 8 | b);
  };
  if (saiyan && !alarm) {   // a big energy aura: pale gold, gold, then orange, taller above him
    static int8_t dist[PA_H][PA_W];
    static bool made = false;
    if (!made) {
      made = true;
      for (int y = 0; y < PA_H; y++)
        for (int x = 0; x < PA_W; x++) {
          int px = x + PA_X, py = y + PA_Y;
          if (pipAt(px, py)) { dist[y][x] = 0; continue; }
          float near2 = 999;
          for (int by = 0; by < 16; by++)
            for (int bx = 0; bx < 22; bx++) {
              if (!pipAt(bx, by)) continue;
              float dx = bx - px, dy = by - py;   // dy > 0: the cell is above him, so flames reach higher
              if (dy > 0) dy *= .6f;
              near2 = min(near2, dx * dx + dy * dy);
            }
          float d = sqrtf(near2);
          dist[y][x] = d <= 1.5f ? 1 : d <= 2.6f ? 2 : d <= 3.7f ? 3 : d <= 4.9f ? 4 : 9;
        }
    }
    for (int y = 0; y < PA_H; y++)
      for (int x = 0; x < PA_W; x++) {
        int d = dist[y][x], px = x + PA_X, py = y + PA_Y;
        if (d < 1 || d > 4) continue;
        bool on = d == 1 ? (px * 3 + py + f) % 7 != 0
                : d == 2 ? (px + py * 7 + f) % 4 != 0
                : d == 3 ? (px * 5 + py * 3 + f) % 3 != 0
                : py < 3 && (px + f) % 3 == 0;   // flames licking up off the top
        if (on) cell(px + fx, py + fy, hx(d == 1 ? 0xfff2a8 : d == 2 ? 0xf5c842 : d == 3 ? 0xf2a541 : 0xe8802a));
      }
  } else if (fest && fest->effect == 3 && fest->nFx && !alarm)   // a holiday's small aura
    for (int y = -1; y < 17; y++)
      for (int x = -1; x < 23; x++) {
        if (y >= 0 && y < 16 && x >= 0 && x < 22 && pipShape[y][x]) continue;
        bool near = false;
        for (int j = -1; j <= 1 && !near; j++)
          for (int i = -1; i <= 1 && !near; i++) {
            int yy = y + j, xx = x + i;
            near = yy >= 0 && yy < 16 && xx >= 0 && xx < 22 && pipShape[yy][xx];
          }
        if (near && (x * 7 + y * 3 + f) % 3) cell(x + fx, y + fy, hx(fest->fx[(x + y + f) % fest->nFx]));
      }
  for (int y = 0; y < 16; y++)
    for (int x = 0; x < 22; x++)
      if (pipShape[y][x]) { uint32_t c = ZIP[pipShape[y][x] - 1]; cell(x + fx, y + fy, hx(alarm ? grey(c) : c)); }
  uint16_t face = hx(0x6a5414);   // Zip's face colour
  if (jam) { shape(EYE_HAPPY, 0, 0, fx, fy, face); if (since <= 1) shape(M_OPEN, 0, 0, fx, fy, face); else shape(M_SMILE, 0, 0, fx, fy, face); }
  else switch (mood) {
    case M_CALM:    if (f % 9 == 0) shape(EYE_BLINK, 0, 0, fx, fy, face); else shape(EYE_N, 0, 0, fx, fy, face);
                    shape(M_SMILE, 0, 0, fx, fy, face); break;
    case M_HAPPY:   shape(EYE_HAPPY, 0, 0, fx, fy, face); shape(M_OPEN, 0, 0, fx, fy, face); break;
    case M_WARM:    shape(EYE_HAPPY, 0, 0, fx, fy, face); shape(M_SMILE, 0, 0, fx, fy, face); break;
    case M_SLEEPY:  shape(EYE_BLINK, 0, 0, fx, fy, face); shape(M_TINY, 0, 0, fx, fy, face); break;
    case M_PUZZLED: shape(EYE_N, 0, 0, fx, fy, face); shape(M_TINY, 0, 0, fx, fy, face); break;
    default:        shape(EYE_XX, 0, 0, fx, fy, face); shape(M_OPEN, 0, 0, fx, fy, face); break;
  }
  shape(FEET, 0, 0, fx, fy, face);
  if ((!jam && (mood == M_WARM || mood == M_HAPPY)) || (jam && since <= 1)) { cell(5 + fx, 11 + fy, hx(0xe87c8a)); cell(16 + fx, 11 + fy, hx(0xe87c8a)); }
  if (jam) {
    static int8_t arc[64][2];   // the headphone band, the same points as the hub's
    static int nArc = 0;
    if (!nArc)
      for (double a = 0; a <= M_PI && nArc < 64; a += .02) {
        int x = (int)floor(10.5 + 10.5 * cos(a) + .5), y = (int)floor(8 - 6.5 * sin(a) + .5);
        bool seen = false;
        for (int k = 0; k < nArc; k++) seen |= arc[k][0] == x && arc[k][1] == y;
        if (!seen) { arc[nArc][0] = x; arc[nArc][1] = y; nArc++; }
      }
    for (int k = 0; k < nArc; k++) cell(arc[k][0] + fx, arc[k][1] + fy, hx(arc[k][1] <= 2 ? 0xe4e8f0 : 0xa0a6b4));
    static const char *CUP[] = {"sMM", "sMh", "sMM", "sMM"};
    for (int j = 0; j < 4; j++)
      for (int i = 0; i < 3; i++) {
        char ch = CUP[j][i];
        uint16_t c = hx(ch == 's' ? 0xb23a44 : ch == 'h' ? 0xffc2c7 : since <= 1 ? 0xff6b75 : 0xe8505a);
        cell(fx - 1 + i, fy + 8 + j, c);
        cell(fx + 22 - i, fy + 8 + j, c);
      }
    static const char *NOTE[] = {".##", ".#.", "##.", "##."}, *NOTE2[] = {".####", ".#..#", "##.##", "##.##"};
    int k = f % 10;   // notes floating up from his ears
    if (k < 7) glyph(NOTE, 4, 0, 0, P_OX - 4, P_OY + 5 - k, hx(LIGHTS[(beat + 1) % 4]));
    k = (f + 5) % 10;
    if (k < 7) glyph(NOTE2, 4, 0, 0, P_OX + 22, P_OY + 4 - k, hx(LIGHTS[(beat + 3) % 4]));
  }
  if (fest)   // a real holiday's outfit
    for (uint16_t k = 0; k < fest->nPx; k++) {
      const FestivePx &p = fest->px[k];
      if (p.atPip) cell(p.x + fx, p.y + fy, hx(p.color));
      else cell(p.x + SIDE, p.y, hx(p.color));
    }
  if (mood == M_PUZZLED && !jam) {
    static const char *Q[] = {".##.", "#..#", "..#.", ".#..", "....", ".#.."};
    glyph(Q, 6, 0, 0, fx - 3, fy - 2 + (int)(f % 2), hx(dark ? 0xc0cad8 : 0x2b5d46));
  }
  if (mood == M_SLEEPY && !jam) {
    static const char *Z[] = {"###", ".#.", "###"};
    glyph(Z, 3, 0, 0, fx + 20, fy + 2 - (int)(f % 6), hx(dark ? 0xc0cad8 : 0x5d708c));
  }
  if (alarm && f % 3 != 2) shape(BOLT, 0, 0, f % 2 ? 40 : 8, 3, hx(0xf5c842));

  // the address, small, at the top
  if (WiFi.status() == WL_CONNECTED) text(4, 4, WiFi.localIP().toString().c_str(), 1, dark ? C_DIM : hx(0x2b4a6a));
  else text(4, 4, "No Wi-Fi", 1, C_RED);

  // speech bubble with a little tail pointing up at Pip
  uint16_t bub = hx(0xf4fbff);
  rect(116, SCENE_H - 6, 8, 2, bub); rect(114, SCENE_H - 4, 12, 4, bub);
  rect(4, SCENE_H + 2, TFT_W - 8, 42, bub);
  rect(2, SCENE_H + 4, TFT_W - 4, 38, bub);
  String s = now.text;
  for (int n = 0, y = SCENE_H + 6; n < 2 && s.length(); n++, y += 18) {
    const int per = 19;
    int nl = s.indexOf('\n');
    int cut = nl >= 0 && nl <= per ? nl : s.length() <= per ? s.length() : s.lastIndexOf(' ', per);
    if (cut <= 0) cut = min((int)s.length(), per);
    String part = s.substring(0, cut);
    text((TFT_W - textWidth(part.c_str(), 2)) / 2, y, part.c_str(), 2, alarm ? C_RED : hx(0x1f3a2e));
    s = s.substring(cut);
    s.trim();
  }

  // every zone, the one Pip is talking about marked
  int y = SCENE_H + 50;
  for (int i = 0; i < ZONE_COUNT && y < 230; i++) {
    const Zone &z = zones[i];
    if (!z.enabled) continue;
    char line[24];
    uint16_t c;
    if (z.type == FANZONE) {
      static const char *how[] = {"Off", "Auto", "On", "Stove"};
      snprintf(line, sizeof(line), "%s %s", how[z.mode & 3], z.call ? "run" : "stop");
      c = z.call ? C_TEAL : C_DIM;
    } else if (z.emergency) {
      snprintf(line, sizeof(line), "SHUT DOWN");
      c = C_RED;
    } else if (z.fault || !z.sensor) {
      snprintf(line, sizeof(line), "--.-");
      c = C_RED;
    } else {
      snprintf(line, sizeof(line), "%.1f/%.0f", z.temp, z.mode == COOL ? z.coolSet : z.heatSet);
      c = z.call ? (z.mode == COOL ? C_BLUE : C_ORANGE) : z.mode == OFF ? C_DIM : C_TEXT;
    }
    if (i == now.zone) rect(0, y - 2, 3, 18, hx(0x6cc79a));
    text(6, y, NAMES[i], 2, i == now.zone ? C_TEXT : C_DIM);
    rightText(y, line, 2, c);
    y += 19;
  }
}

// The watering timer's two pages (wateringlink.h).
// Air and light: its BME680 (temperature, humidity, pressure, gas), its light and UV, and
// whether its fan, heater and lights are on. Soil: its news, then each zone's moisture.
void timerTitle(const char *title) {
  text(6, 8, title, 2, C_DIM);
  static const char *DROP[] = {"..#..", "..#..", ".###.", "#####", "#####", ".###."};
  for (int j = 0; j < 6; j++)
    for (int i = 0; DROP[j][i]; i++)
      if (DROP[j][i] == '#') rect(208 + i * 4, 4 + j * 4, 4, 4, C_BLUE);
}
// Shows why there are no readings, if so. True when there are readings to show.
bool timerReadingsReady(int y) {
  const WtEnv &e = wtEnv;
  if (!wtKey.length() && !wtWkey.length()) {
    wrapped(y, "Not linked yet", 1, C_YELLOW);
    wrapped(y + 34, "On the web page: Pip friend, Watering timer on the screen", 5, C_TEXT);
    return false;
  }
  if (!wtWkey.length()) { wrapped(y, "Add its widget key on the web page for its readings", 4, C_DIM); return false; }
  if (e.status == WT_DENIED) { wrapped(y, "Widget key refused. Copy it again from its page.", 4, C_ORANGE); return false; }
  if (!e.at) { wrapped(y, e.status == WT_AWAY ? "Can't reach it" : "Reading...", 1, e.status == WT_AWAY ? C_ORANGE : C_DIM); return false; }
  return true;
}
void timerChecked() {
  char line[32];
  bool fresh = wtEnv.at && millis() - wtEnv.at < 5UL * 60000;
  snprintf(line, sizeof(line), fresh ? "Checked %lus ago" : "Old: checked %lu min ago",
           fresh ? (unsigned long)((millis() - wtEnv.at) / 1000) : (unsigned long)((millis() - wtEnv.at) / 60000));
  text(6, 228, line, 1, fresh ? C_DIM : C_ORANGE);
}

void drawTimerAirPage() {
  timerTitle("Timer air");
  if (!timerReadingsReady(46)) return;
  const WtEnv &e = wtEnv;
  bool fresh = millis() - e.at < 5UL * 60000;
  uint16_t c = fresh ? C_TEXT : C_DIM;
  char line[40];
  if (e.airOk) {
    snprintf(line, sizeof(line), "%.1f%c", e.temp, DEG);
    centred(36, line, 5, fresh ? heatColour((e.temp - 15) / 15) : C_DIM);
    snprintf(line, sizeof(line), "Humidity %.0f%%", e.hum);
    text(6, 90, line, 2, c);
    snprintf(line, sizeof(line), "Pressure %.0f hPa", e.press);
    text(6, 112, line, 2, c);
  } else centred(50, "No air reading", 2, C_DIM);
  if (e.lux >= 0) {
    if (e.lux >= 10000) snprintf(line, sizeof(line), "Light %ldk lx", e.lux / 1000);
    else snprintf(line, sizeof(line), "Light %ld lx", e.lux);
    text(6, 134, line, 2, c);
  }
  if (e.uv >= 0) {
    snprintf(line, sizeof(line), "UV %.1f", e.uv);
    text(6, 156, line, 2, !fresh ? C_DIM : e.uv >= 6 ? C_ORANGE : e.uv >= 3 ? C_YELLOW : C_GREEN);
  }
  if (e.airOk && e.gas >= 0) { snprintf(line, sizeof(line), "Gas %.0fk", e.gas); rightText(156, line, 2, C_DIM); }
  // its fan, heater and lights: green when on
  struct { const char *name; bool on; } dev[3] = {{"Fan", e.fanOn}, {"Heat", e.heatOn}, {"Lights", e.lightOn}};
  int x = 6;
  for (auto &d : dev) {
    snprintf(line, sizeof(line), "%s %s", d.name, d.on ? "on" : "off");
    x = text(x, 184, line, 2, !fresh ? C_DIM : d.on ? C_GREEN : C_DIM) + 12;
    if (x > 200) break;
  }
  timerChecked();
}

void drawTimerSoilPage() {
  timerTitle("Timer soil");
  // its news, up to 2 lines
  int y = 32;
  if (wtKey.length()) {
    bool fresh = wtAt && millis() - wtAt < 5UL * 60000;
    String say;
    uint16_t sc = C_GREEN;
    if (wtStatus == WT_OK && fresh) {
      say = wtSay[0] ? String(wtSay) : String("No news");
      String s = say;
      s.toLowerCase();
      sc = s.indexOf("safety") >= 0 || s.indexOf("shut") >= 0 ? C_RED : s.indexOf("thirsty") >= 0 ? C_ORANGE
         : s.indexOf("needs a look") >= 0 ? C_YELLOW : s.indexOf("paused") >= 0 ? C_DIM : s.indexOf("watering") >= 0 ? C_BLUE : C_GREEN;
    } else if (wtStatus == WT_DENIED) { say = "Pip key refused"; sc = C_ORANGE; }
    else if (wtStatus == WT_PAUSED) { say = "Sharing paused"; sc = C_DIM; }
    else if (wtStatus == WT_NONE) { say = "Checking..."; sc = C_DIM; }
    else { say = "Can't reach it"; sc = C_ORANGE; }
    wrapped(y, say, 2, sc);
    y += say.length() > 19 ? 44 : 24;
  }
  if (!timerReadingsReady(y + 4)) return;
  const WtEnv &e = wtEnv;
  bool fresh = millis() - e.at < 5UL * 60000;
  char line[24];
  // each zone: its name and moisture, and a bar (blue while drinking, orange when thirsty)
  int each = e.zones <= 3 ? 40 : 34;
  for (int z = 0; z < e.zones && y + each <= 226; z++, y += each) {
    uint16_t c = !fresh ? C_DIM : e.open[z] ? C_BLUE : e.thirsty[z] ? C_ORANGE : C_TEXT;
    char nm[11];
    strlcpy(nm, e.name[z], sizeof(nm));   // 10 letters fit beside the reading
    text(6, y, nm, 2, c);
    if (e.open[z]) snprintf(line, sizeof(line), "drinking");
    else if (e.pct[z] < 0) snprintf(line, sizeof(line), "--");
    else snprintf(line, sizeof(line), "%d%%", e.pct[z]);
    rightText(y, line, 2, c);
    rect(6, y + 19, 228, 8, rgb(40, 48, 58));
    if (e.pct[z] >= 0) rect(6, y + 19, 228 * constrain(e.pct[z], 0, 100) / 100, 8, !fresh ? C_DIM : e.open[z] ? C_BLUE : e.thirsty[z] ? C_ORANGE : C_GREEN);
  }
  timerChecked();
}
// Call with the state locked: on Pip's page every 0.16 s while he dances and 0.32 s
// otherwise, as on the hub; other pages once a second. The knob page shows while the knob is being turned; otherwise each page gets 42
// seconds in turn: Pip, the room air (if the BME680 is there), the watering timer's air and
// light, the watering timer's soil.
const uint32_t PAGE_MS = 42000;
bool screenFast = false;
// USB test: "lcd" restarts the screen and fills it red, green, blue, white (2 s each),
// "lcd2" fills it red without restarting it. Drawing pauses meanwhile.
uint32_t screenPauseUntil = 0;
void screenFill(uint16_t c) {
  for (int i = 0; i < TFT_W * BAND; i++) band[i] = c;
  for (int b = 0; b < TFT_H / BAND; b++) { bandTop = b * BAND; sendBand(); }
}
void screenTest(bool restart) {
  if (restart) tftStart();
  static const uint16_t C[] = {rgb(255, 0, 0), rgb(0, 255, 0), rgb(0, 0, 255), rgb(255, 255, 255)};
  for (int i = 0; i < (restart ? 4 : 1); i++) { Serial.printf("  colour %d\n", i); screenFill(C[i]); delay(1500); }
  memset(bandHash, 0, sizeof(bandHash));
  screenPauseUntil = millis() + 3000;
}
uint32_t screenMs = 0;   // how long the last picture took, and how many strips it sent
int screenSent = 0, screenPage = -1;
void updateScreen() {
  if ((int32_t)(screenPauseUntil - millis()) > 0) return;
  uint32_t started = millis();
  screenSent = 0;
  static uint32_t lastWake = 0;
  if (millis() - lastWake >= 60000) { lastWake = millis(); tftWake(); }
  int page = 0;
  if ((int32_t)(screenKnobUntil - millis()) <= 0) {
    int order[4], n = 0;
    order[n++] = 2;                    // Pip
    if (sensorGood[3]) order[n++] = 1; // room air
    order[n++] = 3;                    // the watering timer's air and light
    order[n++] = 4;                    // the watering timer's soil
    page = order[(millis() / PAGE_MS) % n];
  }
  screenFast = page == 2;
  if (page == 2) {   // the hub's frames: 0.16 s apart while he dances, 0.32 s otherwise
    pipPrepare();
    pipFrame++;
  }
  for (int b = 0; b < TFT_H / BAND; b++) {
    bandTop = b * BAND;
    for (uint16_t &p : band) p = C_BG;
    if (page == 0) drawKnobPage();
    else if (page == 1) drawAirPage();
    else if (page == 3) drawTimerAirPage();
    else if (page == 4) drawTimerSoilPage();
    else drawPipPage();
    uint32_t h = 2166136261u;  // FNV-1a: has this strip changed?
    const uint8_t *p = (const uint8_t *)band;
    for (size_t k = 0; k < sizeof(band); k++) h = (h ^ p[k]) * 16777619u;
    if (h == bandHash[b]) continue;
    bandHash[b] = h;
    sendBand();
    screenSent++;
  }
  screenMs = millis() - started;
  screenPage = page;
}

void setup() {
  for (int pin : RELAY_PINS) {
    writePin(pin, false);
    pinMode(pin, OUTPUT);
    writePin(pin, false);
  }
  setCpuFrequencyMhz(80);  // plenty for this, and the chip runs much cooler
  Serial.begin(115200);
  stateMutex = xSemaphoreCreateMutex();
  prefs.begin("thermostat", false);
  for (int i = 0; i < 3; i++) setupZone(i);
  loadWirelessSlots();
  rtLoad();
  iaqLoad(prefs.getFloat("iaqbase", 0));
  startI2c();
  tftStart();
  if (KNOB_PIN >= 0) analogSetPinAttenuation(KNOB_PIN, ADC_11db);  // full 0 to 3.3 V range
  enableLoopWDT();
  Serial.printf("3-zone thermostat ready, %d zone version\n", ZONE_COUNT);
  startWeb();
  startBleScan();
#if WIRELESS_BLE
  Gadgets::begin(false);  // quiet: nothing on the screen or the page
#endif
  startWeather();
  startWateringLink();
}

void loop() {
  static uint32_t last = 0;
  static int ticks = 0;
  if (millis() - last >= 1000) {
    last = millis();
    for (int i = 0; i < WIRED_COUNT; i++) readSensor(i);
    readBme();
    keepBleScanning();
    lockState();
    readWireless();
    readKnob();
    for (int i = 0; i < 3; i++) {
      Zone &z = zones[i];
      int n = z.sensor - 1;
      useReading(z, n >= 0 && sensorGood[n], n >= 0 ? sensorTemp[n] : 0.0f);
      controlZone(z, millis(), zones[STOVE].enabled && zones[STOVE].call);
    }
    writeOutputs();
    rtTick();
    tlTick();
    if (++ticks >= 5) {
      ticks = 0;
      Serial.printf("chip=%.1fC  screen: page %d, %lu ms, %d strips sent\n", temperatureRead(), screenPage, (unsigned long)screenMs, screenSent);
      if (sensorGood[3]) Serial.printf("BME680: %.2f C, %.1f %%RH, %.1f hPa, gas %.1f kohm, IAQ %d %s (SDA %d, SCL %d)\n",
                                       bme.c, bme.rh, bme.hpa, bme.kohm, iaqValue, iaqLabel(iaqValue), bmeSda, bmeScl);
      else {
        char seen[2][16];
        for (int i = 0; i < 2; i++)
          if (bmeSeen[i] < 0) strcpy(seen[i], "no answer");
          else snprintf(seen[i], sizeof(seen[i]), "chip ID 0x%02X", bmeSeen[i]);
        Serial.printf("BME680: not found (SDA %d, SCL %d; 0x77: %s, 0x76: %s)\n",
                      bmeSda, bmeScl, seen[0], seen[1]);
      }
      for (int i = 0; i < ZONE_COUNT; i++) {
        Zone &z = zones[i];
        Serial.printf("%s: %s temp=%.2f mode=%d relay=%d%s%s\n", NAMES[i],
                      z.enabled ? "enabled" : "disabled", z.temp, z.mode, z.call,
                      z.fault ? " SENSOR FAULT" : "", z.emergency ? " EMERGENCY SHUTDOWN" : "");
      }
    }
    unlockState();
  }
  static uint32_t lastFrame = 0;
  if (millis() - lastFrame >= (screenFast ? (pipJam ? 160u : 320u) : 1000u)) {
    lastFrame = millis();
    lockState();
    updateScreen();
    unlockState();
  }
  delay(5);
}
