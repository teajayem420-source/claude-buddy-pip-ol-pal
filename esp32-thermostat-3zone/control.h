#pragma once
// Decides what each zone's relays do. No hardware access in this file.

const int STOVE = 0, HEATPUMP = 1, FANZONE = 2;
const int OFF = 0, HEAT = 1, COOL = 2;
const int FAN_OFF = 0, FAN_AUTO = 1, FAN_ON = 2;
// The fan zone's modes: Off, Auto (runs while the room is above its target), On, and
// With stove (runs while the wood stove heats, and a while after).
const int FZ_OFF = 0, FZ_AUTO = 1, FZ_ON = 2, FZ_STOVE = 3;

const uint32_t MIN_ON_MS = 180000;    // 3 min
const uint32_t MIN_OFF_MS = 300000;   // 5 min, also applies after power-up
const uint32_t VALVE_MS = 10000;      // reversing valve settles before the compressor starts
const float OVERTEMP_C = 45.0f;

struct Zone {
  int type;
  bool enabled;
  // Settings
  int mode, fanMode;
  int sensor;               // 0 = none, 1 = wired DS18B20, 4 = BME680, 5 to 8 = wireless
  float heatSet, coolSet, hyst, offset;  // the fan zone: heatSet = "run above"
  float fanRunSec;          // the fan zone keeps running this long after the stove
  bool emergOn;             // stove emergency shutdown switched on
  float dropC, holdHours;   // stove emergency shutdown
  // State
  float temp;
  bool fault, call, fan, valveCool, emergency, atTemp;
  uint32_t lastChange, lastRun, valveChange, atTempSince;
  bool hasRun;
  float heldSet;
};

void saveEmergency(Zone &z);

void setCall(Zone &z, bool on, uint32_t now, bool force) {
  if (on == z.call) return;
  uint32_t minimum = z.call ? MIN_ON_MS : MIN_OFF_MS;
  if (!force && now - z.lastChange < minimum) return;
  z.call = on;
  z.lastChange = now;
}

void setEmergency(Zone &z, bool on, uint32_t now) {
  if (z.emergency == on) return;
  z.emergency = on;
  z.atTemp = false;
  if (on) setCall(z, false, now, true);
  saveEmergency(z);
}

// A zone with no sensor, or a failed one, is in fault and its circuit opens.
void useReading(Zone &z, bool good, float c) {
  z.fault = z.sensor == 0 || !good;
  if (!z.fault) z.temp = c + z.offset;
}

// A different sensor means a different reading, so start from a safe state.
void chooseSensor(Zone &z, int sensor, uint32_t now) {
  if (sensor == z.sensor) return;
  z.sensor = sensor;
  z.fault = true;
  z.atTemp = false;
  setCall(z, false, now, true);
}

void checkEmergency(Zone &z, uint32_t now) {
  if (z.type != STOVE) return;
  if (!z.emergOn) {  // switched off: never shuts down, and clears a shutdown
    z.atTemp = false;
    if (z.emergency) setEmergency(z, false, now);
    return;
  }
  if (z.fault) { z.atTemp = false; return; }
  if (z.emergency) {
    if (z.temp >= z.heatSet) setEmergency(z, false, now);
    return;
  }
  if (z.mode != HEAT || z.heatSet != z.heldSet) { z.atTemp = false; z.heldSet = z.heatSet; }
  if (z.mode != HEAT) return;
  if (z.temp >= z.heatSet && !z.atTemp) { z.atTemp = true; z.atTempSince = now; }
  if (z.atTemp && z.temp <= z.heatSet - z.dropC) {
    bool held = now - z.atTempSince >= (uint32_t)(z.holdHours * 3600000.0f);
    z.atTemp = false;
    if (held) setEmergency(z, true, now);
  }
}

void controlCall(Zone &z, uint32_t now) {
  if (!z.enabled || z.mode == OFF || z.fault || z.emergency ||
      (z.mode == COOL && z.type != HEATPUMP) ||
      (z.mode == HEAT && z.temp >= OVERTEMP_C)) {
    setCall(z, false, now, true);
    return;
  }
  bool cool = z.mode == COOL;
  if (z.type == HEATPUMP && z.valveCool != cool) {
    // Stop, wait out the minimum off time, then move the reversing valve.
    setCall(z, false, now, true);
    if (now - z.lastChange < MIN_OFF_MS) return;
    z.valveCool = cool;
    z.valveChange = now;
    return;
  }
  float set = cool ? z.coolSet : z.heatSet;
  float below = cool ? z.temp - set : set - z.temp;  // how far from target
  float half = z.hyst / 2.0f;
  if (below <= -half) setCall(z, false, now, false);
  else if (below >= half) {
    if (z.type == HEATPUMP && !z.call && now - z.valveChange < VALVE_MS) return;
    setCall(z, true, now, false);
  }
}

void controlFan(Zone &z, uint32_t now) {
  if (z.call) { z.lastRun = now; z.hasRun = true; }
  if (!z.enabled) { z.fan = false; z.hasRun = false; return; }
  // The stove fan may feed the fire, so it only ever runs with a heat call.
  if (z.type == STOVE) { z.fan = z.call && z.fanMode != FAN_OFF; return; }
  bool overrun = z.hasRun && now - z.lastRun < (uint32_t)(z.fanRunSec * 1000.0f);
  if (!overrun && !z.call) z.hasRun = false;
  // A heat pump compressor must never run without its indoor fan.
  if (z.type == HEATPUMP && z.call) z.fan = true;
  else if (z.fanMode == FAN_ON) z.fan = true;
  else z.fan = z.fanMode == FAN_AUTO && (z.call || overrun);
}

// The fan zone: its relay is z.call. stoveCall = the wood stove is heating now.
void controlFanZone(Zone &z, bool stoveCall, uint32_t now) {
  z.fan = false;
  if (stoveCall) { z.lastRun = now; z.hasRun = true; }
  bool overrun = z.hasRun && now - z.lastRun < (uint32_t)(z.fanRunSec * 1000.0f);
  if (!overrun && !stoveCall) z.hasRun = false;
  if (!z.enabled || z.mode == FZ_OFF) { setCall(z, false, now, true); return; }
  if (z.mode == FZ_ON) { setCall(z, true, now, true); return; }
  if (z.mode == FZ_STOVE) { setCall(z, stoveCall || overrun, now, true); return; }
  // Auto: runs while the room is above its target, with hysteresis
  if (z.fault) { setCall(z, false, now, true); return; }
  float half = z.hyst / 2.0f;
  if (z.temp >= z.heatSet + half) setCall(z, true, now, false);
  else if (z.temp <= z.heatSet - half) setCall(z, false, now, false);
}

void controlZone(Zone &z, uint32_t now, bool stoveCall = false) {
  if (z.type == FANZONE) { controlFanZone(z, stoveCall, now); return; }
  checkEmergency(z, now);
  controlCall(z, now);
  controlFan(z, now);
}
