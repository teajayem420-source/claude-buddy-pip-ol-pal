// Four-zone moisture and cycle watering timer for ESP32-S3. Uses only the ESP32 Arduino core.
#include <WiFi.h>
#include <esp_now.h>
#include <Wire.h>
#include <WebServer.h>
#include <ESPmDNS.h>
#include <Preferences.h>
#include <time.h>
#include <sys/time.h>
#include <driver/gpio.h>
#include <esp_task_wdt.h>
#include <esp_timer.h>
#include "config.h"
#include "state.h"
#include "cycle.h"
#include "climate.h"
#include "probes.h"
#include "probe_radio.h"
#include "screen.h"
#include "page.h"
#include "icon.h"
#include "gadget_listen.h"

Settings settings;
Live live[4];
Sensors sensors;
Budget budget;
Meter meter;
Runs runs;
Climate climate;
ClimateLive climateLive;
Air air;
Probes probes;
Landmark landmarks[LANDMARKS + 1];  // by number, 0 unused
bool harshNow = true;     // light or UV too strong for overhead, or assumed so
bool eveningNow = false;  // inside the overhead watering hours

bool sunOk(const Zone &z) { return sunAllows(z.drip, harshNow, eveningNow); }
SemaphoreHandle_t lock_;  // guards settings, live, sensors and budget
Preferences prefs;
WebServer server(80);
bool hotspot = false;

void take() { xSemaphoreTake(lock_, portMAX_DELAY); }
void give() { xSemaphoreGive(lock_); }

void setRelay(int i, bool open) {
  gpio_set_level((gpio_num_t)ZONE_PINS[i], open ? RELAY_ON_LEVEL : !RELAY_ON_LEVEL);
}

int32_t upSeconds() { return esp_timer_get_time() / 1000000; }  // unlike millis(), does not wrap

bool clockValid() { return time(nullptr) > 1735689600; }  // after 1 Jan 2025

// ---- Sensors: low-priority task, so a stuck I2C bus cannot hold a valve open ----

bool readLux(float &lux) {
  Wire.beginTransmission(0x10);
  Wire.write((uint8_t)0x00);  // gain 1/8, 25 ms: widest range. Rewritten every
  Wire.write((uint8_t)0x00);  // time so a reconnected sensor recovers.
  Wire.write((uint8_t)0x13);
  if (Wire.endTransmission() != 0) return false;
  delay(60);
  Wire.beginTransmission(0x10);
  Wire.write((uint8_t)0x04);
  if (Wire.endTransmission(false) != 0) return false;
  if (Wire.requestFrom((uint8_t)0x10, (uint8_t)2) != 2) return false;
  uint8_t lo = Wire.read(), hi = Wire.read();
  float x = ((hi << 8) | lo) * 1.8432f;
  lux = (((6.0135e-13f * x - 9.3924e-9f) * x + 8.1488e-5f) * x + 1.0023f) * x;
  if (lux > 120000) lux = 120000;
  return true;
}

// Optional LTR390 UV sensor on the same two wires.
bool writeUv(uint8_t reg, uint8_t value) {
  Wire.beginTransmission(0x53);
  Wire.write(reg);
  Wire.write(value);
  return Wire.endTransmission() == 0;
}

bool readUv(float &uv10) {
  Wire.beginTransmission(0x53);
  Wire.write((uint8_t)0x06);  // part number
  if (Wire.endTransmission(false) != 0) return false;
  if (Wire.requestFrom((uint8_t)0x53, (uint8_t)1) != 1 || (Wire.read() >> 4) != 0x0B) return false;
  // 20 bit, 500 ms rate, gain 18. Rewritten each time so a reconnected sensor recovers.
  if (!writeUv(0x04, 0x04) || !writeUv(0x05, 0x04) || !writeUv(0x00, 0x0A)) return false;
  delay(600);
  Wire.beginTransmission(0x53);
  Wire.write((uint8_t)0x10);
  if (Wire.endTransmission(false) != 0) return false;
  if (Wire.requestFrom((uint8_t)0x53, (uint8_t)3) != 3) return false;
  uint32_t n = Wire.read();
  n |= (uint32_t)Wire.read() << 8;
  n |= (uint32_t)(Wire.read() & 0x0F) << 16;
  uv10 = n / 230.0f;  // 2300 counts per UV index at this gain and resolution
  return true;
}

// BME680 (or BME688) air sensor, same two wires. The gas reading is a rough sign of
// smells and fumes. It does not measure CO2.
bool readAirRegs(uint8_t addr, uint8_t reg, uint8_t *to, uint8_t n) {
  Wire.beginTransmission(addr);
  Wire.write(reg);
  if (Wire.endTransmission(false) != 0) return false;
  if (Wire.requestFrom(addr, n) != n) return false;
  for (uint8_t i = 0; i < n; i++) to[i] = Wire.read();
  return true;
}

bool writeAir(uint8_t addr, uint8_t reg, uint8_t value) {
  Wire.beginTransmission(addr);
  Wire.write(reg);
  Wire.write(value);
  return Wire.endTransmission() == 0;
}

bool readAir(Air &to) {
  static uint8_t addr = 0;  // 0 = not found yet
  static uint8_t a[24], b[14], m[5], kind;  // factory calibration from 0x89, 0xE1 and 0x00
  static uint32_t gasAt = 0;
  static bool gasDone = false;
  if (!addr) {
    for (uint8_t at = 0x76; at <= 0x77 && !addr; at++) {
      uint8_t id = 0;
      if (readAirRegs(at, 0xD0, &id, 1) && id == 0x61 && readAirRegs(at, 0x89, a, sizeof a) &&
          readAirRegs(at, 0xE1, b, sizeof b) && readAirRegs(at, 0x00, m, sizeof m) &&
          readAirRegs(at, 0xF0, &kind, 1)) addr = at;
    }
    if (!addr) return false;
  }
  uint8_t at = addr, d[8], g[2], status = 0;
  addr = 0;  // found again next time unless this reading works
  bool is688 = kind == 1;
  bool gas = !gasDone || millis() - gasAt >= GAS_EVERY_MS;
  if (gas) {  // 320 C for 148 ms, after the other readings are taken
    int heat = bmeHeat(320, air.seen ? air.temp : 25, (int8_t)b[12], (int16_t)(b[10] | b[11] << 8), (int8_t)b[13],
                       m[2] >> 4 & 3, (int8_t)m[0]);
    if (!writeAir(at, 0x5A, heat) || !writeAir(at, 0x64, 0x65)) return false;
  }
  // Filter off, humidity x1, temperature x2, pressure x1, one reading.
  if (!writeAir(at, 0x71, !gas ? 0 : is688 ? 0x20 : 0x10) || !writeAir(at, 0x75, 0) || !writeAir(at, 0x72, 0x01) ||
      !writeAir(at, 0x74, 0x45)) return false;
  for (int i = 0; i < 40 && !(status & 0x80); i++) {
    delay(10);
    if (!readAirRegs(at, 0x1D, &status, 1)) return false;
  }
  if (!(status & 0x80) || !readAirRegs(at, 0x1F, d, sizeof d)) return false;
  int t1 = b[8] | b[9] << 8, t2 = (int16_t)(a[1] | a[2] << 8), t3 = (int8_t)a[3];
  int h1 = b[2] << 4 | (b[1] & 0x0F), h2 = b[0] << 4 | b[1] >> 4;
  if (t1 == 0 || t1 == 0xFFFF) return false;
  double t = bmeTemp(d[3] << 12 | d[4] << 4 | d[5] >> 4, t1, t2, t3);
  if (!(t > -40 && t < 85)) return false;
  auto s16 = [](const uint8_t *p) { return (int)(int16_t)(p[0] | p[1] << 8); };
  to.temp = t;
  to.hum = bmeHum(d[6] << 8 | d[7], t, h1, h2, (int8_t)b[3], (int8_t)b[4], (int8_t)b[5], b[6], (int8_t)b[7]);
  double p = bmePress(d[0] << 12 | d[1] << 4 | d[2] >> 4, t, a[5] | a[6] << 8, s16(a + 7), (int8_t)a[9], s16(a + 11),
                      s16(a + 13), (int8_t)a[16], (int8_t)a[15], s16(a + 19), s16(a + 21), a[23]);
  to.press = p >= 300 && p <= 1100 ? p : 0;
  if (gas) {
    gasAt = millis();
    gasDone = true;
    to.gas = -1;
    // Bits 5 and 4: the reading is valid and the heater reached its temperature.
    if (readAirRegs(at, is688 ? 0x2C : 0x2A, g, sizeof g) && (g[1] & 0x30) == 0x30)
      to.gas = bmeGas(g[0] << 2 | g[1] >> 6, g[1] & 0x0F, (int8_t)m[4] >> 4, is688);
  }
  to.at = millis();
  to.seen = true;
  addr = at;
  return true;
}

// Which known parts answer on the two sensor wires? Lists them, and scores a sensor above
// the screen.
int busScore(bool swap) {
  static const struct { uint8_t addr, points; const char *name; } PARTS[] = {
      {0x10, 2, "light"}, {0x53, 2, "UV"}, {0x76, 2, "air"}, {0x77, 2, "air"}, {0x3C, 1, "screen"}, {0x3D, 1, "screen"}};
  int score = 0;
  for (auto &p : PARTS) {
    Wire.beginTransmission(p.addr);
    if (Wire.endTransmission() != 0) continue;
    Serial.printf("Found: %s (0x%02X), SDA on %d, SCL on %d\n", p.name, p.addr, swap ? I2C_SCL : I2C_SDA,
                  swap ? I2C_SDA : I2C_SCL);
    score += p.points;
  }
  return score;
}

void beginBus(bool swap) {
  Wire.end();
  Wire.begin(swap ? I2C_SCL : I2C_SDA, swap ? I2C_SDA : I2C_SCL);
  Wire.setTimeOut(50);
}

// SDA and SCL are easy to swap, so both ways round are tried and the better one is kept.
// Everything on these wires must be wired the same way.
void startBus() {
  beginBus(false);
  int normal = busScore(false);
  beginBus(true);
  int swapped = busScore(true);
  if (swapped <= normal) beginBus(false);
  if (normal && swapped) Serial.println("Some parts have SDA and SCL the other way round. Wire them all the same.");
  if (!normal && !swapped) Serial.println("No light, UV or air sensor, and no screen found");
}

void updateScreen();

void sensorTask(void *) {
  for (;;) {
    float mv[4] = {0, 0, 0, 0}, lux = -1, uv10 = -1;
    for (int i = 0; i < ZONE_COUNT; i++) {
      for (int n = 0; n < 16; n++) mv[i] += analogReadMilliVolts(PROBE_PINS[i]);
      mv[i] /= 16;
    }
    bool gotLux = readLux(lux);
    bool gotUv = readUv(uv10);
    static Air now = {false, 0, 0, 0, -1, 0};
    bool gotAir = readAir(now);
    take();
    for (int i = 0; i < ZONE_COUNT; i++)
      sensors.mv[i] = sensors.sampled ? sensors.mv[i] + 0.35f * (mv[i] - sensors.mv[i]) : mv[i];
    if (!gotLux) sensors.lux = -1;
    else if (!sensors.sampled || sensors.lux < 0) sensors.lux = lux;
    else sensors.lux += (lux - sensors.lux) / 30;  // 30 to 60 s: ignore passing clouds
    sensors.harsh = settings.lightHold && nextHarsh(sensors.harsh, (int)sensors.lux, settings.maxLux);
    if (!gotUv) sensors.uv10 = -1;
    else if (!sensors.sampled || sensors.uv10 < 0) sensors.uv10 = uv10;
    else sensors.uv10 += (uv10 - sensors.uv10) / 20;
    sensors.harshUv = settings.lightHold && settings.useUv &&
                      nextHarsh(sensors.harshUv, (int)sensors.uv10, settings.maxUv10);
    sensors.sampled = true;
    sensors.at = millis();
    if (gotAir) air = now;
    give();
    updateScreen();
    vTaskDelay(pdMS_TO_TICKS(1000));
  }
}

// These need the lock held.
bool sensorsFresh() { return sensors.sampled && millis() - sensors.at < 10000; }
int zoneMv(int i) {  // the latest reading, even an old one
  return probes.source[i] ? landmarks[probes.source[i]].mv : (int)sensors.mv[i];
}
bool probeReporting(int i) {
  return probes.source[i] ? probeFresh(upSeconds(), landmarks[probes.source[i]].at) : sensorsFresh();
}
int zonePercent(int i) {
  if (!probeReporting(i)) return -1;
  return moisturePercent(zoneMv(i), settings.zone[i].dryMv, settings.zone[i].wetMv);
}
// Has the probe reported since the last watering soaked in? A wired probe always has.
bool probeReady(int i) {
  if (!probes.source[i]) return true;
  return !live[i].open && probeSettled(landmarks[probes.source[i]].at, live[i].closedAt, settings.zone[i].offSec);
}

// Moisture mode: a pulse of water, then a soak before the probe decides again.
bool moistureWants(int i, bool allowed, bool sunOk, uint32_t ms, int day) {
  Zone &z = settings.zone[i];
  Live &l = live[i];
  l.thirsty = nextThirsty(l.thirsty, zonePercent(i), z.startPct, z.stopPct);
  if (budget.day != day) {
    memset(&budget, 0, sizeof budget);
    budget.day = day;
  }
  l.noBudget = budget.used[i] + z.onSec > z.dailySec;
  bool ok = allowed && l.thirsty && sunOk;

  if (l.pulse && (!ok || ms - l.pulseAt >= (uint32_t)z.onSec * 1000UL)) {
    l.pulse = false;
    l.soaking = true;
    l.soakAt = ms;
  }
  if (l.soaking && ms - l.soakAt >= (uint32_t)z.offSec * 1000UL) l.soaking = false;
  l.awaitProbe = l.thirsty && !l.pulse && !probeReady(i);
  if (!l.pulse && !l.soaking && ok && !l.noBudget && !l.awaitProbe) {
    // Charge the whole pulse before opening. If it cannot be recorded, stay shut.
    Budget next = budget;
    next.used[i] += z.onSec;
    if (prefs.putBytes("bud", &next, sizeof next) == sizeof next) {
      budget = next;
      l.pulse = true;
      l.pulseAt = ms;
    }
  }
  return l.pulse;
}

// ---- Drought restrictions (lock held) ----

Block droughtBlock(int i, bool haveTime, const struct tm &t, int sec) {
  const Drought &d = settings.drought;
  if (!d.on) return BLOCK_NONE;
  if (!haveTime) return BLOCK_CLOCK;  // cannot know whether watering is allowed
  if (!droughtAllows(t.tm_wday, t.tm_mday, sec, d.days, d.parity, d.start, d.end)) return BLOCK_TIME;
  if (d.capSec == 0 || (live[i].creditMs == 0 && meter.used[i] + METER_SECONDS > d.capSec)) return BLOCK_CAP;
  return BLOCK_NONE;
}

// Charge open time in advance, in saved blocks, so a reboot cannot reset it.
bool chargeMeter(int i, uint32_t elapsed) {
  Live &l = live[i];
  if (l.open) l.creditMs = l.creditMs > elapsed ? l.creditMs - elapsed : 0;
  if (l.creditMs > 0) return true;
  Meter next = meter;
  next.used[i] += METER_SECONDS;
  bool saved = prefs.putBytes("mtr", &next, sizeof next) == sizeof next;
  meter = next;
  l.creditMs = METER_SECONDS * 1000UL;
  return saved;
}

// ---- Set times (lock held) ----

// Date number of the day a time came up on.
int32_t slotDate(time_t now, int sec, int ago) {
  struct tm d;
  time_t at = now;
  if (ago > sec) at = now - sec - 43200 - ((ago - sec - 1) / 86400) * 86400;  // noon that day
  localtime_r(&at, &d);
  return d.tm_year * 1000 + d.tm_yday;
}

bool slotDue(int i, int k, time_t now, const struct tm &t, int sec, int &ago, int32_t &date) {
  const Slot &s = settings.zone[i].slot[k];
  if (!s.used) return false;
  ago = secondsSinceStart(t.tm_wday, sec, s.days, s.start);
  if (ago < 0 || ago >= (settings.zone[i].drip ? MAX_WAIT_SECONDS : 86400)) return false;
  date = slotDate(now, sec, ago);
  return runs.day[i][k] != date;
}

// Forget times already past, so enabling, editing or resuming never causes a
// surprise late run. A time less than a minute old still counts.
void dropLate(int i, time_t now, const struct tm &t, int sec, int olderThan) {
  int ago;
  int32_t date;
  for (int k = 0; k < SLOTS; k++)
    if (slotDue(i, k, now, t, sec, ago, date) && ago >= olderThan) runs.day[i][k] = date;
}

bool timesWant(int i, time_t now, const struct tm &t, int sec, uint32_t ms, uint32_t elapsed, int day) {
  Zone &z = settings.zone[i];
  Live &l = live[i];
  int pct = zonePercent(i);
  l.wait = WAIT_NONE;

  if (l.job) {
    const Slot &s = z.slot[l.job - 1];
    if (l.open && l.jobOn) l.jobMs = l.jobMs > elapsed ? l.jobMs - elapsed : 0;
    bool wetEnough = s.skipUnlessDry && pct >= z.stopPct;
    bool tooOld = ms - l.jobAt >= (uint32_t)(MAX_WAIT_SECONDS + s.durSec) * 1000UL;
    if (l.jobMs == 0 || wetEnough || tooOld) l.job = 0;
  }

  bool pending = false;
  for (int k = 0; k < SLOTS && !l.job; k++) {
    int ago;
    int32_t date;
    if (!slotDue(i, k, now, t, sec, ago, date)) continue;
    const Slot &s = z.slot[k];
    int check = dryCheck(s.skipUnlessDry, probeReady(i) ? pct : -1, z.startPct);
    if (check == 1) {  // moist enough: done for this time
      runs.day[i][k] = date;
      prefs.putBytes("run", &runs, sizeof runs);
      continue;
    }
    pending = true;
    if (l.block != BLOCK_NONE) { l.wait = WAIT_DROUGHT; continue; }
    if (check == 2) { l.wait = WAIT_PROBE; continue; }
    if (!sunOk(z)) { l.wait = WAIT_SUN; continue; }
    Runs next = runs;
    next.day[i][k] = date;
    if (prefs.putBytes("run", &next, sizeof next) != sizeof next) continue;  // stay shut
    runs = next;
    l.job = k + 1;
    l.jobMs = (uint32_t)s.durSec * 1000UL;
    l.jobAt = ms;
  }

  l.jobOn = false;
  if (l.job) {
    const Slot &s = z.slot[l.job - 1];
    if (l.block != BLOCK_NONE) l.wait = WAIT_DROUGHT;
    else if (s.skipUnlessDry && pct < 0) l.wait = WAIT_PROBE;
    else if (!sunOk(z)) l.wait = WAIT_SUN;
    else { l.jobOn = true; l.wait = WAIT_NONE; }
  }

  // Extra when dry: the most recent time sets the rules until the next one.
  int last = -1, lastAgo = 0;
  for (int k = 0; k < SLOTS; k++) {
    if (!z.slot[k].used) continue;
    int ago = secondsSinceStart(t.tm_wday, sec, z.slot[k].days, z.slot[k].start);
    if (ago >= 0 && (last < 0 || ago < lastAgo)) { last = k; lastAgo = ago; }
  }
  bool extra = last >= 0 && z.slot[last].extraWhenDry && !l.job && !pending && l.block == BLOCK_NONE;
  bool pulse = moistureWants(i, extra, sunOk(z), ms, day);
  return l.jobOn || pulse;
}

// ---- Valves: own task, so slow web clients cannot delay a shutoff ----

void updateValves() {
  bool haveTime = clockValid();
  time_t now = time(nullptr);
  struct tm t;
  localtime_r(&now, &t);
  int sec = t.tm_hour * 3600 + t.tm_min * 60 + t.tm_sec;
  uint32_t ms = millis();
  static uint32_t lastMs = ms;
  uint32_t elapsed = ms - lastMs;
  lastMs = ms;
  int day = t.tm_year * 1000 + t.tm_yday;
  if (haveTime && meter.day != day) {
    memset(&meter, 0, sizeof meter);
    meter.day = day;
    for (int i = 0; i < 4; i++) live[i].creditMs = 0;
  }

  // No light reading: assume harsh sun in the middle of the day, so a dead
  // sensor cannot cause overhead watering in full sun.
  bool noLight = !sensorsFresh() || sensors.lux < 0 || (settings.useUv && sensors.uv10 < 0);
  bool assumed = noLight && (!haveTime || assumeHarsh(sec));
  harshNow = settings.lightHold && (assumed || (sensorsFresh() && (sensors.harsh || sensors.harshUv)));
  eveningNow = !settings.lightHold ||
               (haveTime && windowPosition(t.tm_wday, sec, 127, settings.eveStart, settings.eveEnd) >= 0);

  for (int i = 0; i < ZONE_COUNT; i++) {
    Zone &z = settings.zone[i];
    Live &l = live[i];
    if (l.manual && ms - l.manualAt >= l.manualMs) l.manual = false;

    l.block = droughtBlock(i, haveTime, t, sec);
    if (l.block != BLOCK_NONE && settings.drought.manualToo) l.manual = false;
    if (!z.drip && harshNow) l.manual = false;
    bool want = l.manual;
    if (haveTime && z.enabled && !settings.paused) {
      bool inside = false;
      for (int w = 0; w < WINDOWS; w++) {
        if (!z.win[w].used) continue;
        int pos = windowPosition(t.tm_wday, sec, z.days, z.win[w].start, z.win[w].end);
        if (pos >= 0) inside = true;
        if (z.mode == MODE_CYCLE && l.block == BLOCK_NONE && sunOk(z) && cycleOpen(pos, z.onSec, z.offSec)) want = true;
      }
      if (z.mode == MODE_MOISTURE && moistureWants(i, inside && l.block == BLOCK_NONE, sunOk(z), ms, day)) want = true;
      if (z.mode == MODE_TIMES && timesWant(i, now, t, sec, ms, elapsed, day)) want = true;
    } else if (l.pulse) {  // switched off mid-pulse: soak before any restart
      l.pulse = false;
      l.soaking = true;
      l.soakAt = ms;
    }
    if (z.mode == MODE_CYCLE) l.pulse = l.awaitProbe = false;
    if (z.mode != MODE_TIMES || !z.enabled || settings.paused) {
      l.job = 0;
      l.jobOn = false;
      l.wait = WAIT_NONE;
      if (haveTime) dropLate(i, now, t, sec, 0);
    }

    // Between blocks the cap may run out: never buy time past it.
    bool enforced = settings.drought.on && (!l.manual || settings.drought.manualToo);
    if (want && haveTime && !l.tripped) {
      bool needsBlock = l.creditMs <= (l.open ? elapsed : 0);
      if (enforced && needsBlock && meter.used[i] + METER_SECONDS > settings.drought.capSec) {
        want = false;
        l.manual = false;
        l.creditMs = 0;
        l.block = BLOCK_CAP;
      } else if (!chargeMeter(i, elapsed) && enforced) {
        want = false;  // unsaved time must not be spent
        l.creditMs = 0;
      }
    }

    if (!want) l.tripped = false;
    if (want && l.open && ms - l.openedAt >= MAX_OPEN_SECONDS * 1000UL) {
      l.tripped = true;
      l.manual = false;
    }
    bool open = want && !l.tripped;
    if (open && !l.open) l.openedAt = ms;
    if (l.open && !open) l.closedAt = upSeconds();
    l.open = open;
    setRelay(i, open);
  }
}

// ---- Fan, heater and grow light (lock held). Independent of watering, pause and drought. ----

bool airFresh() { return air.seen && millis() - air.at < AIR_STALE_MS; }

void updateClimate() {
  const Climate &c = climate;
  ClimateLive &l = climateLive;
  uint32_t ms = millis();

  int t10 = (int)lroundf(air.temp * 10);
  // A failed sensor runs an automatic fan: too much air is safer than cooking the plants.
  static bool started = false;
  if (ms >= AIR_STALE_MS) started = true;
  if (airFresh() || started) {
    bool next = airFresh() ? nextFan(l.fanWant, t10, (int)air.hum, c.fanTemp10, c.fanHum)
                           : fanWithoutSensor(c.heatMode == 1, air.seen && t10 <= c.heatTemp10 + 15);
    if (next != l.fanWant && (!l.fanHeld || ms - l.fanAt >= FAN_HOLD_MS)) {
      l.fanWant = next;
      l.fanHeld = true;
      l.fanAt = ms;
    }
  }
  l.fanOn = outputOn(c.fanMode, l.fanWant);

  // Heater: turning off is immediate, turning on again waits out the rest time.
  bool heat = c.heatMode == 1 && nextHeat(l.heatOn, airFresh(), t10, c.heatTemp10);
  if (heat && !l.heatOn && l.heatRested && ms - l.heatOffAt < HEAT_REST_MS) heat = false;
  if (!heat && l.heatOn) {
    l.heatRested = true;
    l.heatOffAt = ms;
  }
  l.heatOn = heat;

  // The lux limit waits out the hold time, so a passing cloud or the lamp's own light
  // cannot flicker it. The end of the hours and the Off setting act at once.
  time_t now = time(nullptr);
  struct tm t;
  localtime_r(&now, &t);
  int sec = t.tm_hour * 3600 + t.tm_min * 60 + t.tm_sec;
  l.inHours = clockValid() && windowPosition(t.tm_wday, sec, 127, c.lightStart, c.lightEnd) >= 0;
  if (sensors.sampled) {
    bool next = nextBright(l.bright, sensorsFresh() ? (int)sensors.lux : -1, c.lightOffLux, c.lightOnLux);
    if (next != l.bright && (!l.lightHeld || ms - l.lightAt >= LIGHT_HOLD_MS)) {
      l.bright = next;
      l.lightHeld = true;
      l.lightAt = ms;
    }
  }
  bool on = outputOn(c.lightMode, sensors.sampled && l.inHours && !l.bright);
  if (on != l.lightOn) {
    l.lightOn = on;
    l.lightHeld = true;
    l.lightAt = ms;
  }
  gpio_set_level((gpio_num_t)FAN_PIN, l.fanOn ? CLIMATE_ON_LEVEL : !CLIMATE_ON_LEVEL);
  gpio_set_level((gpio_num_t)HEAT_PIN, l.heatOn ? CLIMATE_ON_LEVEL : !CLIMATE_ON_LEVEL);
  gpio_set_level((gpio_num_t)LIGHT_PIN, l.lightOn ? CLIMATE_ON_LEVEL : !CLIMATE_ON_LEVEL);
}

void valveTask(void *) {
  esp_task_wdt_add(NULL);
  for (;;) {
    take();
    updateValves();
    updateClimate();
    give();
    esp_task_wdt_reset();
    vTaskDelay(pdMS_TO_TICKS(100));
  }
}

// ---- Saved settings ----

void loadSettings() {
  prefs.begin("watering", false);
  for (Landmark &m : landmarks) m = {-1, 0, 0, 255, 0};
  for (Live &l : live) l.closedAt = -1;
  if (prefs.getBytes("prb", &probes, sizeof probes) != sizeof probes || probes.version != PROBES_VERSION)
    probes = {PROBES_VERSION, {0, 0, 0, 0}};  // every probe wired
  if (prefs.getBytes("clm", &climate, sizeof climate) != sizeof climate || climate.version != CLIMATE_VERSION) {
    memset(&climate, 0, sizeof climate);  // everything off until set up
    climate.version = CLIMATE_VERSION;
    climate.fanTemp10 = 280;
    climate.fanHum = 70;
    climate.heatTemp10 = 150;
    climate.lightStart = 6 * 60;
    climate.lightEnd = 20 * 60;
    climate.lightOffLux = 20000;
    climate.lightOnLux = 10000;
  }
  if (prefs.getBytes("bud", &budget, sizeof budget) != sizeof budget) memset(&budget, 0, sizeof budget);
  if (prefs.getBytes("mtr", &meter, sizeof meter) != sizeof meter) memset(&meter, 0, sizeof meter);
  if (prefs.getBytes("run", &runs, sizeof runs) != sizeof runs) memset(&runs, 0, sizeof runs);
  if (prefs.getBytes("cfg", &settings, sizeof settings) == sizeof settings &&
      settings.version == SETTINGS_VERSION) return;
  memset(&settings, 0, sizeof settings);
  settings.version = SETTINGS_VERSION;
  settings.lightHold = true;
  settings.maxLux = 30000;
  settings.useUv = false;  // tick it on the page once a UV sensor is fitted
  settings.maxUv10 = 30;
  settings.eveStart = 18 * 60;
  settings.eveEnd = 21 * 60;
  settings.drought.manualToo = true;  // drought starts switched off
  settings.drought.days = (1 << 3) | (1 << 6);  // Wednesday and Saturday
  settings.drought.start = 20 * 60;
  settings.drought.end = 8 * 60;
  settings.drought.capSec = 300;
  for (int i = 0; i < 4; i++) {  // disabled until the user sets them up
    Zone &z = settings.zone[i];
    snprintf(z.name, sizeof z.name, "Zone %d", i + 1);
    z.days = 127;
    z.onSec = 60;
    z.offSec = 900;
    z.mode = MODE_MOISTURE;
    for (int k = 0; k < SLOTS; k++) {
      z.slot[k].days = 127;
      z.slot[k].start = (6 + 4 * k) * 60;
      z.slot[k].durSec = 600;
    }
    z.startPct = 35;
    z.stopPct = 55;
    z.dailySec = 600;
    z.win[0].used = true;  // 00:00 to 00:00 = all day
  }
}

bool saveSettings(const Settings &s) {
  return prefs.putBytes("cfg", &s, sizeof s) == sizeof s;
}

// ---- Web API ----

bool sameText(const String &a, const String &b) {  // time does not depend on content
  if (a.length() != b.length() || b.length() == 0) return false;
  uint8_t diff = 0;
  for (size_t i = 0; i < b.length(); i++) diff |= a[i] ^ b[i];
  return diff == 0;
}

uint32_t passwordMark() {  // changes when PAGE_PASSWORD does, which ends old sign-ins
  uint32_t h = 2166136261u;
  for (const char *p = PAGE_PASSWORD; *p; p++) h = (h ^ (uint8_t)*p) * 16777619u;
  return h;
}

// ---- Key storage, used by keys.h ----

String randomKey() {
  char b[33];
  for (int i = 0; i < 4; i++) snprintf(b + i * 8, 9, "%08lx", (unsigned long)esp_random());
  return String(b);
}

String markText() {
  char b[9];
  snprintf(b, sizeof b, "%08lx", (unsigned long)passwordMark());
  return String(b);
}

int textLen(const String &s) { return s.length(); }
String textPart(const String &s, int at, int n) { return s.substring(at, at + n); }
String storeRead() { return prefs.isKey("keys") ? prefs.getString("keys", "") : String(""); }
bool storeWrite(const String &r) { return prefs.putString("keys", r) == r.length(); }
void storeErase() {
  if (prefs.isKey("keys")) prefs.remove("keys");
}

// Earlier builds saved each key by itself.
const char *const LEGACY[] = {"pip", "ses", "wkey", "pwm"};

bool legacyExists() {
  for (const char *k : LEGACY) if (prefs.isKey(k)) return true;
  return false;
}

bool legacyRemove() {
  for (const char *k : LEGACY) if (prefs.isKey(k)) prefs.remove(k);
  return !legacyExists();
}

bool legacyLoad();
#include "keys.h"

bool legacyLoad() {
  if (!prefs.isKey("ses") || !prefs.isKey("wkey") || prefs.getUInt("pwm", 0) != passwordMark()) return false;
  session = prefs.getString("ses", "");
  widgetKey = prefs.getString("wkey", "");
  pipKey = prefs.isKey("pip") ? prefs.getString("pip", "") : String("");
  return session.length() == 32 && widgetKey.length() == 32;
}
bool loggedIn() {
  String c = server.header("Cookie");
  int at = c.indexOf("wt=");
  if (at >= 0 && sameText(c.substring(at + 3, at + 35), session)) return true;
  server.send(401, "text/plain", "Sign in");
  return false;
}

// The custom header stops other web sites from posting to the timer.
bool mayChange() {
  if (!loggedIn()) return false;
  if (server.header("X-Watering") == "1") return true;
  server.send(403, "text/plain", "Missing header");
  return false;
}

void fail(const char *why) { server.send(400, "text/plain", why); }
void ok() { server.send(200, "text/plain", "ok"); }

// Strict integer argument: anything else is out of range.
bool argInt(const String &name, long lo, long hi, long &out) {
  String v = server.arg(name);
  if (v.length() == 0 || v.length() > 9) return false;
  for (size_t i = 0; i < v.length(); i++) if (!isDigit(v[i])) return false;
  out = v.toInt();
  return out >= lo && out <= hi;
}

void handleLogin() {
  static int wrong = 0;
  static uint32_t lockedAt = 0;
  if (server.header("X-Watering") != "1") { server.send(403, "text/plain", "Missing header"); return; }
  if (wrong >= 5) {
    if (millis() - lockedAt < 30000) { server.send(429, "text/plain", "Too many tries. Wait 30 seconds."); return; }
    wrong = 0;
  }
  if (!sameText(server.arg("password"), PAGE_PASSWORD)) {
    if (++wrong >= 5) lockedAt = millis();
    server.send(401, "text/plain", "Wrong password");
    return;
  }
  wrong = 0;
  server.sendHeader("Set-Cookie", "wt=" + session + "; Path=/; Max-Age=15552000; HttpOnly; SameSite=Strict");
  ok();
}

void handleLogout() {  // signs out every device
  if (!mayChange()) return;
  if (keysRenew()) ok();
  else server.send(500, "text/plain", "Every device is signed out now, but that could not be saved. Keep the timer "
                   "powered: it keeps trying. After a restart, check that old sign-ins no longer work.");
}

void handleWidgetKey() {
  if (!mayChange()) return;
  server.sendHeader("Cache-Control", "no-store");
  server.send(200, "text/plain", widgetKey);
}

// ---- Pip link: one line of news for the Pip desktop buddy. Read only. ----

String jsonText(const char *text, size_t most) {
  String r;
  for (size_t n = 0; *text && n < most; text++, n++) {
    char c = *text;
    if (c < 32 || c > 126) c = ' ';
    if (c == '"' || c == '\\') r += '\\';
    r += c;
  }
  return r;
}

// Changes only when something happens: no percentages or countdowns.
String pipNews(const Settings &s, const Live *l, const int *pct) {
  for (int i = 0; i < ZONE_COUNT; i++)
    if (l[i].tripped) return String(s.zone[i].name) + " was shut by the safety limit";
  for (int i = 0; i < ZONE_COUNT; i++)
    if (l[i].open) return String(s.zone[i].name) + " is watering";
  if (s.paused) return "Watering is paused";
  for (int i = 0; i < ZONE_COUNT; i++) {
    const Zone &z = s.zone[i];
    bool usesProbe = z.mode == MODE_MOISTURE;
    for (int k = 0; k < SLOTS && z.mode == MODE_TIMES; k++)
      if (z.slot[k].used && (z.slot[k].skipUnlessDry || z.slot[k].extraWhenDry)) usesProbe = true;
    if (!z.enabled || !usesProbe) continue;
    if (pct[i] < 0) return String("The probe for ") + z.name + " needs a look";
    if (l[i].thirsty) return String(z.name) + " is thirsty";
  }
  return "All zones are happy";
}

void handlePipLink() {  // the Pip key only: a sign-in or widget key does not open this
  if (!sameText(server.header("X-Pip-Key"), pipKey)) {
    server.send(403, "text/plain", "Not allowed");
    return;
  }
  Live l[4];
  int pct[4] = {-1, -1, -1, -1};
  take();
  Settings s = settings;
  memcpy(l, live, sizeof l);
  for (int i = 0; i < ZONE_COUNT; i++) pct[i] = zonePercent(i);
  give();
  server.sendHeader("Cache-Control", "no-store");
  server.send(200, "application/json",
              "{\"pip\":1,\"on\":true,\"say\":\"" + jsonText(pipNews(s, l, pct).c_str(), 120) + "\"}");
}

// What the quiet gadget detector heard, for the Home hub and Pip's watch. Nothing is shown here. The Pip key only.
void handlePipGadgets() {
  if (!sameText(server.header("X-Pip-Key"), pipKey)) {
    server.send(403, "text/plain", "Not allowed");
    return;
  }
  server.sendHeader("Cache-Control", "no-store");
  server.send(200, "application/json", Gadgets::json());
}

// Every Landmark's reading ends up here, however it was sent. False = another board has this number.
// Call with the lock held.
bool storeProbe(int n, int mv, int battery, int32_t chip, uint32_t count) {
  Landmark &m = landmarks[n];
  int32_t now = upSeconds();
  if (probeClash(probeFresh(now, m.at), m.chip, chip)) return false;
  m = {now, chip, (int16_t)mv, (uint8_t)battery, count};
  return true;
}

// ---- Radio reports from Landmarks that skip joining Wi-Fi ----

QueueHandle_t radioQ;

void onProbeRadio(const esp_now_recv_info_t *, const uint8_t *data, int length) {  // on the Wi-Fi task
  if (length == sizeof(ProbeRadio) && !memcmp(data, "PLP1", 4)) xQueueSend(radioQ, data, 0);
}

void probeRadioBegin() {
  radioQ = xQueueCreate(16, sizeof(ProbeRadio));
  if (radioQ && esp_now_init() == ESP_OK && esp_now_register_recv_cb(onProbeRadio) == ESP_OK) return;
  Serial.println("Landmark radio did not start");
}

void readProbeRadio() {  // one per call, so the page stays quick
  ProbeRadio p;
  if (!radioQ || xQueueReceive(radioQ, &p, 0) != pdTRUE) return;
  if (!probeRadioGenuine(p, PROBE_KEY) || !probeReportValid(p.number, p.mv, p.battery)) return;
  take();
  const Landmark &m = landmarks[p.number];
  if (probeCountNew(m.chip == (int32_t)p.chip, m.count, p.count)) storeProbe(p.number, p.mv, p.battery, p.chip, p.count);
  give();
}

// A soil reading from a Pip-Landmark over Wi-Fi. PROBE_KEY opens this and nothing else.
void handleProbe() {
  if (!sameText(server.header("X-Probe-Key"), PROBE_KEY)) {
    server.send(403, "text/plain", "Not allowed");
    return;
  }
  long n, mv, battery, chip;
  if (!argInt("n", 1, LANDMARKS, n) || !argInt("mv", 0, 3300, mv) || !argInt("batt", 0, 255, battery) ||
      !argInt("chip", 0, 0xFFFFFF, chip) || !probeReportValid(n, mv, battery)) return fail("Bad reading");
  take();
  bool stored = storeProbe(n, mv, battery, chip, landmarks[n].chip == chip ? landmarks[n].count : 0);
  give();
  if (!stored) server.send(409, "text/plain", "Another Landmark is using this number");
  else ok();
}

void handlePipSwitch() {  // on=1 makes (or shows) the key, on=0 erases it
  if (!mayChange()) return;
  long on;
  if (!argInt("on", 0, 1, on)) return fail("Bad value");
  if (on ? !keysPipOn() : !keysPipOff()) {
    server.send(500, "text/plain", on ? "Could not save, so sharing is off"
                                      : "Sharing is off now, but that could not be saved. Keep the timer powered: it keeps "
                                        "trying. After a restart, check that sharing is still off.");
    return;
  }
  server.sendHeader("Cache-Control", "no-store");
  server.send(200, "text/plain", pipKey);
}

const char MANIFEST[] =
    "{\"name\":\"Watering timer\",\"short_name\":\"Watering\",\"start_url\":\"/\",\"display\":\"standalone\","
    "\"background_color\":\"#f3f5f1\",\"theme_color\":\"#17694a\","
    "\"icons\":[{\"src\":\"/icon.png\",\"sizes\":\"192x192\",\"type\":\"image/png\"}]}";

void handleState() {
  if (!sameText(server.header("X-Widget-Key"), widgetKey) && !loggedIn()) return;
  take();
  Settings s = settings;
  Live l[4];
  memcpy(l, live, sizeof l);
  int pct[4], mv[4];
  Meter m = meter;
  Probes pr = probes;
  static Landmark lm[LANDMARKS + 1];  // static: only the web task uses it
  memcpy(lm, landmarks, sizeof lm);
  int32_t up = upSeconds();
  for (int i = 0; i < 4; i++) {
    pct[i] = i < ZONE_COUNT ? zonePercent(i) : -1;
    mv[i] = zoneMv(i);
  }
  int lux = sensorsFresh() ? (int)sensors.lux : -1;
  bool harsh = harshNow, evening = eveningNow;
  float uv = sensorsFresh() ? sensors.uv10 / 10 : -1;
  Climate c = climate;
  ClimateLive cl = climateLive;
  Air a = air;
  bool airOk = airFresh();
  give();
  uint32_t ms = millis();
  time_t now = time(nullptr);
  struct tm t;
  localtime_r(&now, &t);
  char clock[24] = "";
  if (clockValid()) strftime(clock, sizeof clock, "%a %H:%M:%S", &t);

  String j = "{\"clock\":\"" + String(clock) + "\",\"paused\":" + (s.paused ? "true" : "false") +
             ",\"lux\":" + String(lux) + ",\"maxLux\":" + String((int)s.maxLux) +
             ",\"uv\":" + String(uv < 0 ? -1.0f : uv, 1) + ",\"useUv\":" + (s.useUv ? "true" : "false") +
             ",\"maxUv10\":" + String((int)s.maxUv10) + ",\"eveStart\":" + String((int)s.eveStart) +
             ",\"eveEnd\":" + String((int)s.eveEnd) + ",\"evening\":" + (evening ? "true" : "false") +
             ",\"pipLink\":" + (pipKey.length() ? "true" : "false") + ",\"lightHold\":" + (s.lightHold ? "true" : "false") + ",\"harsh\":" + (harsh ? "true" : "false") + ",\"drought\":{\"on\":" + (s.drought.on ? "true" : "false") +
             ",\"manual\":" + (s.drought.manualToo ? "true" : "false") + ",\"days\":" + String((int)s.drought.days) +
             ",\"parity\":" + String((int)s.drought.parity) + ",\"start\":" + String((int)s.drought.start) +
             ",\"end\":" + String((int)s.drought.end) + ",\"cap\":" + String((int)s.drought.capSec) + "},\"climate\":";
  char cb[600];
  snprintf(cb, sizeof cb,
           "{\"ok\":%s,\"temp\":%.1f,\"hum\":%.0f,\"press\":%.1f,\"gas\":%.1f,\"fanMode\":%d,\"fanTemp10\":%d,\"fanHum\":%d,\"fanOn\":%s,"
           "\"heatMode\":%d,\"heatTemp10\":%d,\"heatOn\":%s,\"lightMode\":%d,\"lightStart\":%d,\"lightEnd\":%d,\"lightOff\":%ld,\"lightBack\":%ld,\"lightOn\":%s,"
           "\"inHours\":%s,\"bright\":%s}",
           airOk ? "true" : "false", airOk ? a.temp : 0.0f, airOk ? a.hum : 0.0f, airOk ? a.press : 0.0f, airOk ? a.gas : -1.0f, c.fanMode, c.fanTemp10, c.fanHum,
           cl.fanOn ? "true" : "false", c.heatMode, c.heatTemp10, cl.heatOn ? "true" : "false", c.lightMode, c.lightStart, c.lightEnd, (long)c.lightOffLux, (long)c.lightOnLux,
           cl.lightOn ? "true" : "false", cl.inHours ? "true" : "false", cl.bright ? "true" : "false");
  j += cb;
  j += ",\"zones\":[";
  for (int i = 0; i < ZONE_COUNT; i++) {
    Zone &z = s.zone[i];
    uint32_t gone = ms - l[i].manualAt;
    uint32_t left = l[i].manual && gone < l[i].manualMs ? (l[i].manualMs - gone) / 1000 : 0;
    char b[520];
    snprintf(b, sizeof b,
             "%s{\"name\":\"%s\",\"enabled\":%s,\"days\":%d,\"on\":%ld,\"off\":%ld,"
             "\"open\":%s,\"tripped\":%s,\"manual\":%s,\"left\":%lu,"
             "\"mode\":%d,\"drip\":%s,\"start\":%ld,\"stop\":%ld,\"daily\":%ld,\"dry\":%ld,\"wet\":%ld,"
             "\"pct\":%d,\"mv\":%d,\"thirsty\":%s,\"soaking\":%s,\"noBudget\":%s,\"used\":%ld,\"block\":%d,\"job\":%d,\"wait\":%d,\"jobLeft\":%lu,\"win\":[",
             i ? "," : "", z.name, z.enabled ? "true" : "false", z.days, (long)z.onSec,
             (long)z.offSec, l[i].open ? "true" : "false", l[i].tripped ? "true" : "false",
             l[i].manual ? "true" : "false", (unsigned long)left,
             z.mode, z.drip ? "true" : "false", (long)z.startPct, (long)z.stopPct, (long)z.dailySec,
             (long)z.dryMv, (long)z.wetMv, pct[i], mv[i], l[i].thirsty ? "true" : "false",
             l[i].soaking ? "true" : "false", l[i].noBudget ? "true" : "false",
             (long)m.used[i], (int)l[i].block, l[i].job, (int)l[i].wait, (unsigned long)(l[i].jobMs / 1000));
    j += b;
    for (int w = 0; w < WINDOWS; w++) {
      snprintf(b, sizeof b, "%s{\"used\":%s,\"start\":%d,\"end\":%d}", w ? "," : "",
               z.win[w].used ? "true" : "false", z.win[w].start, z.win[w].end);
      j += b;
    }
    j += "],\"slots\":[";
    for (int k = 0; k < SLOTS; k++) {
      const Slot &sl = z.slot[k];
      snprintf(b, sizeof b,
               "%s{\"used\":%d,\"start\":%d,\"dur\":%ld,\"days\":%d,\"skip\":%d,\"extra\":%d}",
               k ? "," : "", sl.used, sl.start, (long)sl.durSec, sl.days, sl.skipUnlessDry,
               sl.extraWhenDry);
      j += b;
    }
    snprintf(b, sizeof b, "],\"probe\":%d,\"await\":%s}", pr.source[i], l[i].awaitProbe ? "true" : "false");
    j += b;
  }
  j += String("],\"probeKey\":") + (sizeof(PROBE_KEY) > 1 ? "true" : "false") + ",\"radio\":\"" +
       (sizeof(PROBE_KEY) > 1 ? WiFi.macAddress() : String()) + "\",\"landmarks\":[";
  bool first = true;
  for (int n = 1; n <= LANDMARKS; n++) {
    if (lm[n].at < 0) continue;
    char b[80];
    snprintf(b, sizeof b, "%s{\"n\":%d,\"age\":%ld,\"batt\":%d,\"ok\":%s}", first ? "" : ",", n, (long)(up - lm[n].at),
             lm[n].battery == 255 ? -1 : lm[n].battery, probeFresh(up, lm[n].at) ? "true" : "false");
    j += b;
    first = false;
  }
  j += "]}";
  server.sendHeader("Cache-Control", "no-store");
  server.send(200, "application/json", j);
}

void handleZone() {
  if (!mayChange()) return;
  long id, enabled, days, on, off, used, start, end, mode, drip, startPct, stopPct, daily, dur;
  if (!argInt("id", 0, ZONE_COUNT - 1, id)) return fail("Unknown zone");
  take();
  Settings next = settings;
  give();
  Zone &z = next.zone[id];

  // Names are kept to characters that are safe in JSON.
  String raw = server.arg("name");
  size_t n = 0;
  memset(z.name, 0, sizeof z.name);
  for (size_t i = 0; i < raw.length() && n < sizeof z.name - 1; i++) {
    char c = raw[i];
    if (c >= 32 && c < 127 && c != '"' && c != '\\') z.name[n++] = c;
  }
  if (n == 0) return fail("Enter a name (plain letters and numbers)");

  if (!argInt("enabled", 0, 1, enabled) || !argInt("days", 0, 127, days)) return fail("Bad value");
  if (!argInt("on", 0, 999999, on) || !argInt("off", 0, 999999, off) ||
      !cycleValid(on, off, MAX_OPEN_SECONDS))
    return fail("On time must be 1 second to the safety limit, off time up to 24 hours");
  if (!argInt("mode", 0, 2, mode) || !argInt("drip", 0, 1, drip) || !argInt("startPct", 0, 100, startPct) ||
      !argInt("stopPct", 0, 100, stopPct) || !argInt("daily", 0, 999999, daily))
    return fail("Bad moisture value");
  bool usesProbe = mode == MODE_MOISTURE;
  for (int k = 0; k < SLOTS; k++) {
    String p = "t" + String(k);
    long skip, extra, sdays;
    if (!argInt(p + "used", 0, 1, used) || !argInt(p + "start", 0, 1439, start) ||
        !argInt(p + "dur", 0, 99999, dur) || !argInt(p + "days", 0, 127, sdays) ||
        !argInt(p + "skip", 0, 1, skip) || !argInt(p + "extra", 0, 1, extra)) return fail("Bad watering time");
    if (used && (dur < 1 || dur > MAX_OPEN_SECONDS)) return fail("Each watering must be 1 second to 4 hours");
    Slot &sl = z.slot[k];
    sl.used = used;
    sl.start = start;
    sl.durSec = dur;
    sl.days = sdays;
    sl.skipUnlessDry = skip;
    sl.extraWhenDry = extra;
    if (mode == MODE_TIMES && used && (skip || extra)) usesProbe = true;
  }
  if (usesProbe && !moistureValid(startPct, stopPct, on, off, daily, MAX_OPEN_SECONDS))
    return fail("Moisture: stop at least 3% above start (max 95%), water up to 30 min, soak at least "
                "1 min, daily limit from one watering up to 4 hours");
  z.mode = mode;
  z.drip = drip;
  z.startPct = startPct;
  z.stopPct = stopPct;
  z.dailySec = daily;
  z.enabled = enabled;
  z.days = days;
  z.onSec = on;
  z.offSec = off;
  for (int w = 0; w < WINDOWS; w++) {
    String k(w);
    if (!argInt("used" + k, 0, 1, used) || !argInt("start" + k, 0, 1439, start) ||
        !argInt("end" + k, 0, 1439, end)) return fail("Bad window time");
    if (mode != MODE_TIMES && used && !windowValid(start, end, off, MAX_OPEN_SECONDS))
      return fail("With no off time, a window cannot exceed the safety limit");
    z.win[w].used = used;
    z.win[w].start = start;
    z.win[w].end = end;
  }
  long source = probes.source[id];
  if (server.hasArg("probe") && !argInt("probe", 0, LANDMARKS, source)) return fail("Bad probe");
  bool moved = source != probes.source[id];
  if (moved) z.dryMv = z.wetMv = 0;  // each probe needs its own calibration
  if (!saveSettings(next)) { server.send(500, "text/plain", "Could not save"); return; }
  if (moved) {
    Probes to = probes;
    to.source[id] = source;
    // The zone is uncalibrated from here on, so a failure below cannot make it water.
    take();
    settings = next;
    give();
    if (prefs.putBytes("prb", &to, sizeof to) != sizeof to) {
      server.send(500, "text/plain", "Could not save which probe to use");
      return;
    }
    take();
    probes = to;
    give();
  }
  time_t now = time(nullptr);
  struct tm t;
  localtime_r(&now, &t);
  take();
  settings = next;
  live[id].job = 0;  // an edit ends the running or waiting set time
  live[id].jobOn = false;
  if (clockValid()) {
    dropLate(id, now, t, t.tm_hour * 3600 + t.tm_min * 60 + t.tm_sec, 60);
    prefs.putBytes("run", &runs, sizeof runs);
  }
  give();
  ok();
}

void handleCalibrate() {  // store the probe's present reading as dry or wet
  if (!mayChange()) return;
  long id, wet;
  if (!argInt("id", 0, ZONE_COUNT - 1, id) || !argInt("wet", 0, 1, wet)) return fail("Bad value");
  take();
  Settings next = settings;
  int from = probes.source[id];
  // A Landmark's reading must be new, or it could be from before the probe was moved.
  bool now = from ? landmarks[from].at >= 0 && upSeconds() - landmarks[from].at <= 15 : sensorsFresh();
  int mv = now ? zoneMv(id) : 0;
  give();
  if (from && !now) return fail("Press reset on the Landmark first. It then reports every 5 seconds for 10 minutes.");
  if (mv < 100) return fail("No signal from that probe");
  Zone &z = next.zone[id];
  if (wet && z.dryMv == 0) return fail("Set dry first");
  if (wet && z.dryMv - mv < 300) return fail("Wet reading is too close to dry. Check the probe.");
  if (wet) z.wetMv = mv;
  else { z.dryMv = mv; z.wetMv = 0; }  // a new dry point needs a new wet point
  if (!saveSettings(next)) { server.send(500, "text/plain", "Could not save"); return; }
  take();
  settings = next;
  give();
  ok();
}

void handleDrought() {
  if (!mayChange()) return;
  long on, manual, days, parity, start, end, cap;
  if (!argInt("on", 0, 1, on) || !argInt("manual", 0, 1, manual) || !argInt("days", 0, 127, days) ||
      !argInt("parity", 0, 2, parity) || !argInt("start", 0, 1439, start) || !argInt("end", 0, 1439, end))
    return fail("Bad drought setting");
  if (!argInt("cap", 0, 14400, cap) || (cap > 0 && cap < METER_SECONDS))
    return fail("Daily allowance must be 0, or 0.5 to 240 minutes");
  take();
  Settings next = settings;
  give();
  next.drought.on = on;
  next.drought.manualToo = manual;
  next.drought.days = days;
  next.drought.parity = parity;
  next.drought.start = start;
  next.drought.end = end;
  next.drought.capSec = cap;
  if (!saveSettings(next)) { server.send(500, "text/plain", "Could not save"); return; }
  take();
  settings = next;
  updateValves();  // apply now, not on the next tick
  give();
  ok();
}

void handleLight() {
  if (!mayChange()) return;
  long hold, maxLux, useUv, maxUv, eveStart, eveEnd;
  if (!argInt("hold", 0, 1, hold) || !argInt("maxLux", 100, 100000, maxLux))
    return fail("Light limit must be 100 to 100000 lux");
  if (!argInt("useUv", 0, 1, useUv) || !argInt("maxUv10", 5, 150, maxUv))
    return fail("UV limit must be 0.5 to 15");
  if (!argInt("eveStart", 0, 1439, eveStart) || !argInt("eveEnd", 0, 1439, eveEnd) || eveStart == eveEnd)
    return fail("Overhead hours need a different start and end");
  take();
  Settings next = settings;
  give();
  next.useUv = useUv;
  next.maxUv10 = maxUv;
  next.eveStart = eveStart;
  next.eveEnd = eveEnd;
  next.lightHold = hold;
  next.maxLux = maxLux;
  if (!saveSettings(next)) { server.send(500, "text/plain", "Could not save"); return; }
  take();
  settings = next;
  give();
  ok();
}

void handleClimate() {
  if (!mayChange()) return;
  long fan, temp, hum, light, start, end, off, back, heat, cold;
  if (!argInt("fanMode", 0, 2, fan) || !argInt("lightMode", 0, 2, light)) return fail("Bad value");
  if (!argInt("fanTemp10", 50, 500, temp) || !argInt("fanHum", 20, 95, hum))
    return fail("Fan limits must be 5 to 50 C (41 to 122 F) and 20 to 95% humidity");
  if (!argInt("heatMode", 0, 1, heat) || !argInt("heatTemp10", 10, 300, cold))
    return fail("Heater limit must be 1 to 30 C (34 to 86 F)");
  if (heat && !heatValid(cold, temp)) return fail("Set the fan at least 3 C (5.4 F) warmer than the heater");
  if (!argInt("lightStart", 0, 1439, start) || !argInt("lightEnd", 0, 1439, end)) return fail("Bad light hours");
  if (!argInt("lightOff", 100, 100000, off) || !argInt("lightBack", 0, 100000, back) ||
      !climateValid(temp, hum, start, end, off, back))
    return fail("Light: turn off at 100 to 100000 lux, and back on at least 20% lower");
  Climate next = {};
  next.version = CLIMATE_VERSION;
  next.fanMode = fan;
  next.lightMode = light;
  next.heatMode = heat;
  next.heatTemp10 = cold;
  next.fanTemp10 = temp;
  next.fanHum = hum;
  next.lightStart = start;
  next.lightEnd = end;
  next.lightOffLux = off;
  next.lightOnLux = back;
  if (prefs.putBytes("clm", &next, sizeof next) != sizeof next) {
    server.send(500, "text/plain", "Could not save");
    return;
  }
  take();
  climate = next;
  climateLive.fanHeld = climateLive.lightHeld = false;  // new limits apply at once
  updateClimate();
  give();
  ok();
}

void handleRun() {  // minutes 0 = stop the manual run
  if (!mayChange()) return;
  long id, minutes;
  if (!argInt("id", 0, ZONE_COUNT - 1, id) || !argInt("minutes", 0, 60, minutes))
    return fail("Run time must be 1 to 60 minutes");
  take();
  if (minutes > 0 && settings.drought.on && settings.drought.manualToo && live[id].block != BLOCK_NONE) {
    give();
    return fail("Blocked by drought restrictions");
  }
  if (minutes == 0) live[id].job = 0;  // Stop also ends a running set time
  if (minutes > 0 && !settings.zone[id].drip && harshNow) {
    give();
    return fail("Overhead zone: the sun is too harsh to water safely");
  }
  live[id].manual = minutes > 0;
  live[id].manualAt = millis();
  live[id].manualMs = minutes * 60000UL;
  give();
  ok();
}

void handlePause() {  // pausing also stops manual runs
  if (!mayChange()) return;
  long on;
  if (!argInt("on", 0, 1, on)) return fail("Bad value");
  take();
  settings.paused = on;
  if (on) for (int i = 0; i < 4; i++) live[i].manual = false;
  prefs.putBytes("run", &runs, sizeof runs);  // keep times dropped while paused
  Settings copy = settings;
  give();
  if (saveSettings(copy)) ok();
  else server.send(500, "text/plain", "Changed, but could not save");
}

void handleTime() {  // phone supplies the time only when there is none
  if (!mayChange()) return;
  if (!clockValid()) {
    String v = server.arg("epoch");
    long long epoch = atoll(v.c_str());
    if (epoch < 1735689600LL || epoch > 4102444800LL) return fail("Bad time");
    struct timeval tv = {};
    tv.tv_sec = (time_t)epoch;
    settimeofday(&tv, nullptr);
  }
  ok();
}

// ---- Screen: 0.96" blue and yellow SSD1306, on the sensor wires. Only the sensor task uses it. ----

uint8_t screenBuf[1024], screenShown[1024];

// What a zone is doing, in 21 letters. Same order of importance as the web page.
void zoneNews(char *to, size_t n, const Zone &z, const Live &l, int pct, bool paused, bool sun, uint32_t ms) {
  uint32_t left = l.manual ? (l.manualMs - (ms - l.manualAt)) / 1000 : l.job ? l.jobMs / 1000 : 0;
  const char *t = "Ready";
  if (l.tripped) t = "SAFETY STOP";
  else if (l.open && left && left < 100000) {
    snprintf(to, n, "Watering %lum %02lus", (unsigned long)(left / 60), (unsigned long)(left % 60));
    return;
  } else if (l.open) t = "Watering";
  else if (paused) t = "Schedules paused";
  else if (l.block == BLOCK_CAP) t = "Drought limit used";
  else if (l.block != BLOCK_NONE) t = "Drought: not now";
  else if (pct < 0 && (!z.dryMv || !z.wetMv) && z.mode == MODE_MOISTURE) t = "Calibrate the probe";
  else if (pct < 0 && z.dryMv && z.wetMv) t = "Probe fault";
  else if (!z.enabled) t = "Automatic is off";
  else if (l.wait == WAIT_SUN) t = "Waiting: sun";
  else if (l.wait == WAIT_DROUGHT) t = "Waiting: drought";
  else if (l.wait == WAIT_PROBE) t = "Waiting: probe";
  else if (l.thirsty && l.noBudget) t = "Dry: daily limit hit";
  else if (l.soaking) t = "Soaking in";
  else if (l.awaitProbe) t = "Waiting: probe";
  else if (l.thirsty) t = sun ? "Dry" : "Dry, waits for dusk";
  snprintf(to, n, "%s", t);
}

// Fills screenBuf with the page for now.
void drawPage() {
  static Settings s;  // static: too big for this task's stack
  static Live l[4];
  int pct[4], mv[4];
  uint32_t ms = millis();
  take();
  s = settings;
  memcpy(l, live, sizeof l);
  for (int i = 0; i < ZONE_COUNT; i++) {
    pct[i] = zonePercent(i);
    mv[i] = zoneMv(i);
  }
  Meter m = meter;
  Climate c = climate;
  ClimateLive cl = climateLive;
  Air a = air;
  bool ok = airFresh(), harsh = harshNow, evening = eveningNow;
  float lux = sensors.lux, uv = sensors.uv10 / 10;
  give();

  memset(screenBuf, 0, sizeof screenBuf);
  char clock[8] = "--:--", title[24] = "", news[32] = "", v[3][16] = {"--", "--", "--"};
  const char *label[3] = {"", "", ""}, *unit[3] = {"", "", ""};
  time_t now = time(nullptr);
  struct tm t;
  localtime_r(&now, &t);
  if (clockValid()) strftime(clock, sizeof clock, "%H:%M", &t);
  auto deg = [](double x) { return SCREEN_FAHRENHEIT ? x * 9 / 5 + 32 : x; };
  const char *degUnit = SCREEN_FAHRENHEIT ? DEGREE "F" : DEGREE "C";

  int page = ms / SCREEN_PAGE_MS % (6 + ZONE_COUNT);
  int zone = page >= 3 && page < 3 + ZONE_COUNT ? page - 3 : -1;
  if (page == 0) {
    strcpy(title, "AIR");
    label[0] = "Temp", label[1] = "Humid", label[2] = "Dew pt";
    unit[0] = unit[2] = degUnit, unit[1] = "%";
    if (ok) {
      double g = log(fmax(a.hum, 1) / 100) + 17.27 * a.temp / (a.temp + 237.3);
      snprintf(v[0], sizeof v[0], "%.1f", deg(a.temp));
      snprintf(v[1], sizeof v[1], "%.0f", a.hum);
      snprintf(v[2], sizeof v[2], "%.1f", deg(237.3 * g / (17.27 - g)));
    } else strcpy(news, "Air sensor no reading");
  } else if (page == 1) {
    strcpy(title, "AIR 2");
    label[0] = "Press", label[1] = "VPD", label[2] = "Gas";
    unit[0] = SCREEN_FAHRENHEIT ? "inHg" : "hPa", unit[1] = "kPa", unit[2] = "kOhm";
    if (ok) {
      if (a.press > 0 && SCREEN_FAHRENHEIT) snprintf(v[0], sizeof v[0], "%.2f", a.press * 0.02953);
      else if (a.press > 0) snprintf(v[0], sizeof v[0], "%.0f", a.press);
      snprintf(v[1], sizeof v[1], "%.2f", 0.6108 * exp(17.27 * a.temp / (a.temp + 237.3)) * (1 - a.hum / 100));
      if (a.gas >= 0) snprintf(v[2], sizeof v[2], "%.0f", a.gas);
      strcpy(news, "Gas: higher = cleaner");
    } else strcpy(news, "Air sensor no reading");
  } else if (page == 2) {
    strcpy(title, "LIGHT");
    label[0] = "Light", label[1] = "UV", label[2] = "Sun";
    unit[0] = "lux";
    if (lux >= 0) snprintf(v[0], sizeof v[0], "%d", (int)lux);
    if (uv >= 0) snprintf(v[1], sizeof v[1], "%.1f", uv);
    strcpy(v[2], !s.lightHold ? "OFF" : harsh ? "HARSH" : "OK");
    strcpy(news, lux < 0 ? "Light sensor: none" : !s.lightHold ? "Sun protection is off" : harsh ? "Overhead is waiting"
                 : evening ? "Overhead may water" : "Overhead: evening");
  } else if (zone >= 0) {
    snprintf(title, sizeof title, "%s", s.zone[zone].name);
    label[0] = "Moist", label[1] = "Today", label[2] = "Probe";
    unit[0] = "%", unit[1] = "min", unit[2] = "mV";
    if (pct[zone] >= 0) snprintf(v[0], sizeof v[0], "%d", pct[zone]);
    snprintf(v[1], sizeof v[1], "%.1f", m.used[zone] / 60.0);
    snprintf(v[2], sizeof v[2], "%d", mv[zone]);
    zoneNews(news, sizeof news, s.zone[zone], l[zone], pct[zone], s.paused, sunAllows(s.zone[zone].drip, harsh, evening), ms);
  } else if (page == 3 + ZONE_COUNT) {
    strcpy(title, "GROW SPACE");
    label[0] = "Fan", label[1] = "Heater", label[2] = "Lamp";
    strcpy(v[0], cl.fanOn ? "ON" : "OFF");
    strcpy(v[1], cl.heatOn ? "ON" : "OFF");
    strcpy(v[2], cl.lightOn ? "ON" : "OFF");
    static const char *MODE[] = {"off", "auto", "on"};
    unit[0] = MODE[c.fanMode % 3], unit[1] = MODE[c.heatMode % 3], unit[2] = MODE[c.lightMode % 3];
  } else if (page == 4 + ZONE_COUNT) {
    strcpy(title, "WATER TODAY");
    label[0] = "Total", label[1] = "Plan", label[2] = "Drought";
    unit[0] = "min";
    long total = 0;
    for (int i = 0; i < ZONE_COUNT; i++) total += m.used[i];
    snprintf(v[0], sizeof v[0], "%.1f", total / 60.0);
    strcpy(v[1], s.paused ? "PAUSED" : "ON");
    strcpy(v[2], s.drought.on ? "ON" : "OFF");
  } else {
    strcpy(title, "SYSTEM");
    label[0] = "Wi-Fi", label[1] = "Up for", label[2] = "Memory";
    unit[2] = "KB";
    if (WiFi.status() == WL_CONNECTED) {
      snprintf(v[0], sizeof v[0], "%d", (int)WiFi.RSSI());
      unit[0] = "dBm";
      snprintf(news, sizeof news, "%s", WiFi.localIP().toString().c_str());
    } else strcpy(news, "Not on Wi-Fi");
    unsigned long mins = ms / 60000;
    if (mins >= 1440) snprintf(v[1], sizeof v[1], "%lud %luh", mins / 1440, mins / 60 % 24);
    else snprintf(v[1], sizeof v[1], "%luh %lum", mins / 60, mins % 60);
    snprintf(v[2], sizeof v[2], "%lu", (unsigned long)(ESP.getFreeHeap() / 1024));
  }
  // On every other page, trouble and running water take over the news line.
  if (zone < 0) {
    int open = -1, trip = -1;
    for (int i = ZONE_COUNT - 1; i >= 0; i--) {
      if (l[i].open) open = i;
      if (l[i].tripped) trip = i;
    }
    if (trip >= 0) snprintf(news, sizeof news, "STOPPED: %s", s.zone[trip].name);
    else if (open >= 0) snprintf(news, sizeof news, "Water: %s", s.zone[open].name);
  }
  drawHead(screenBuf, title, clock, news);
  for (int i = 0; i < 3; i++) drawRow(screenBuf, i, label[i], v[i], unit[i]);
}

bool screenCommand(uint8_t addr, const uint8_t *c, size_t n) {
  Wire.beginTransmission(addr);
  Wire.write((uint8_t)0x00);
  Wire.write(c, n);
  return Wire.endTransmission() == 0;
}

// Sends only the 8-dot strips that changed. Set up again each minute, so a screen that was
// unplugged or upset by a relay comes back by itself.
void updateScreen() {
  static uint8_t addr = 0;
  static uint32_t setAt = 0;
  if (!addr || millis() - setAt > 60000) {
    static const uint8_t SETUP[] = {0xD5, 0x80, 0xA8, 0x3F, 0xD3, 0x00, 0x40, 0x8D, 0x14, 0x20, 0x02, 0xA1, 0xC8,
                                    0xDA, 0x12, 0x81, SCREEN_BRIGHT, 0xD9, 0xF1, 0xDB, 0x40, 0xA4, 0xA6};
    bool fresh = !addr;
    addr = screenCommand(0x3C, SETUP, sizeof SETUP) ? 0x3C : screenCommand(0x3D, SETUP, sizeof SETUP) ? 0x3D : 0;
    if (!addr) return;
    if (fresh) Serial.printf("Screen ready (0x%02X)\n", addr);
    setAt = millis();
    memset(screenShown, 0xFF, sizeof screenShown);  // send everything
  }
  drawPage();
  for (int strip = 0; strip < 8; strip++) {
    const uint8_t *from = screenBuf + strip * 128;
    if (memcmp(from, screenShown + strip * 128, 128) == 0) continue;
    const uint8_t at[] = {(uint8_t)(0xB0 | strip), 0x00, 0x10};
    bool sent = screenCommand(addr, at, sizeof at);
    for (int x = 0; sent && x < 128; x += 32) {
      Wire.beginTransmission(addr);
      Wire.write((uint8_t)0x40);
      Wire.write(from + x, 32);
      sent = Wire.endTransmission() == 0;
    }
    if (!sent) {
      addr = 0;
      return;
    }
    memcpy(screenShown + strip * 128, from, 128);
  }
  const uint8_t on = 0xAF;  // after the picture is in, so it never shows random dots
  if (!screenCommand(addr, &on, 1)) addr = 0;
}

// ---- Wi-Fi: never blocks, and retries while the hotspot is unused ----

void updateWifi() {
  static uint32_t lastTry = 0, lostAt = 0;
  static bool wasUp = false;
  uint32_t ms = millis();
  bool up = WiFi.status() == WL_CONNECTED;
  if (up) {
    if (!wasUp) {
      Serial.printf("App: http://watering.local/ or http://%s/\n", WiFi.localIP().toString().c_str());
      MDNS.end();
      if (MDNS.begin("watering")) MDNS.addService("http", "tcp", 80);
    }
    if (hotspot) {
      WiFi.softAPdisconnect(true);
      hotspot = false;
    }
  } else {
    if (wasUp) lostAt = ms;
    if (!hotspot && ms - lostAt > 30000) {
      WiFi.mode(WIFI_AP_STA);
      WiFi.softAP("WateringTimer", PAGE_PASSWORD);
      hotspot = true;
      Serial.println("No Wi-Fi. Join hotspot WateringTimer, open http://192.168.4.1/");
    }
    if (ms - lastTry > 60000 && (!hotspot || WiFi.softAPgetStationNum() == 0)) {
      lastTry = ms;
      WiFi.disconnect();
      WiFi.begin(WIFI_SSID, WIFI_PASSWORD);
    }
  }
  wasUp = up;

  static uint32_t lastNote = 0;
  if (ms - lastNote > 10000) {
    lastNote = ms;
    Serial.printf("wifi %s, signal %d dBm, channel %d, internet time %s, uptime %lu s, free %lu\n",
                  up ? "up" : "down", up ? (int)WiFi.RSSI() : 0, (int)WiFi.channel(),
                  clockValid() ? "ok" : "not yet", (unsigned long)(ms / 1000), (unsigned long)ESP.getFreeHeap());
  }
}

void setup() {
  for (int i = 0; i < ZONE_COUNT; i++) {  // valves shut before anything else
    setRelay(i, false);
    gpio_reset_pin((gpio_num_t)ZONE_PINS[i]);
    setRelay(i, false);
    gpio_set_direction((gpio_num_t)ZONE_PINS[i], GPIO_MODE_OUTPUT);
  }
  for (int pin : {FAN_PIN, HEAT_PIN, LIGHT_PIN}) {
    gpio_reset_pin((gpio_num_t)pin);
    gpio_set_level((gpio_num_t)pin, !CLIMATE_ON_LEVEL);
    gpio_set_direction((gpio_num_t)pin, GPIO_MODE_OUTPUT);
  }
  Serial.begin(115200);
  lock_ = xSemaphoreCreateMutex();
  loadSettings();

  WiFi.setHostname("watering");
  WiFi.mode(WIFI_STA);
  WiFi.setAutoReconnect(false);
  WiFi.setSleep(false);  // power saving makes some routers drop traffic to the timer
  WiFi.begin(WIFI_SSID, WIFI_PASSWORD);

  // Time zone before the valve task: the clock can survive a soft reset.
  configTzTime(TIME_ZONE, "pool.ntp.org", "time.nist.gov");
  startBus();
  xTaskCreate(sensorTask, "sensors", 6144, nullptr, 1, nullptr);
  xTaskCreate(valveTask, "valves", 4096, nullptr, 3, nullptr);

  keysLoad();
  static const char *headers[] = {"X-Watering", "Cookie", "X-Widget-Key", "X-Pip-Key", "X-Probe-Key"};
  server.collectHeaders(headers, 5);
  server.on("/", HTTP_GET, []() {
    // The page itself holds no data; everything in it needs the sign-in.
    server.sendHeader("Cache-Control", "no-cache");
    server.sendHeader("X-Frame-Options", "DENY");
    server.send_P(200, "text/html; charset=utf-8", PAGE);
  });
  server.on("/manifest.json", HTTP_GET, []() { server.send(200, "application/manifest+json", MANIFEST); });
  server.on("/icon.png", HTTP_GET, []() { server.send_P(200, "image/png", (const char *)ICON, sizeof ICON); });
  server.on("/api/login", HTTP_POST, handleLogin);
  server.on("/pip-link", HTTP_GET, handlePipLink);
  server.on("/pip-gadgets", HTTP_GET, handlePipGadgets);
  if (sizeof(PROBE_KEY) > 1) {
    server.on("/probe", HTTP_POST, handleProbe);
    probeRadioBegin();
  }
  server.on("/api/pip", HTTP_POST, handlePipSwitch);
  server.on("/api/widgetkey", HTTP_POST, handleWidgetKey);
  server.on("/api/logout", HTTP_POST, handleLogout);
  server.on("/api/state", HTTP_GET, handleState);
  server.on("/api/zone", HTTP_POST, handleZone);
  server.on("/api/calibrate", HTTP_POST, handleCalibrate);
  server.on("/api/drought", HTTP_POST, handleDrought);
  server.on("/api/light", HTTP_POST, handleLight);
  server.on("/api/climate", HTTP_POST, handleClimate);
  server.on("/api/run", HTTP_POST, handleRun);
  server.on("/api/pause", HTTP_POST, handlePause);
  server.on("/api/time", HTTP_POST, handleTime);
  server.begin();
  Gadgets::begin(true);  // starts a minute from now, at the lowest priority: valves come first
}

void loop() {
  updateWifi();
  server.handleClient();
  readProbeRadio();
  static uint32_t lastKeyTry = 0;
  if (keysDirty && millis() - lastKeyTry > 10000) {
    lastKeyTry = millis();
    keysRevoke();
  }
  delay(2);
}
