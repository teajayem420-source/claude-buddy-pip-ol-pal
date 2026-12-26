#pragma once
// Timing rules, with no hardware access. Keep this file to plain int/bool
// functions: tests/run-tests.ps1 compiles it on a PC without a C++ toolchain.

// Window length in seconds. Start and end are minutes after midnight.
// Equal start and end means the full 24 hours.
static inline int windowLength(int startMin, int endMin) {
  int len = endMin - startMin;
  if (len <= 0) len += 1440;
  return len * 60;
}

// Seconds since the window opened, or -1 when outside it. dow: 0 = Sunday.
// A window that passes midnight belongs to the day it started on.
static inline int windowPosition(int dow, int secOfDay, int days, int startMin, int endMin) {
  int pos = secOfDay - startMin * 60;
  int day = dow;
  if (pos < 0) {
    pos += 86400;
    day = (dow + 6) % 7;
  }
  if (pos >= windowLength(startMin, endMin)) return -1;
  if ((days & (1 << day)) == 0) return -1;
  return pos;
}

// Is the valve open at this point in the window? offSec 0 = open throughout.
static inline bool cycleOpen(int pos, int onSec, int offSec) {
  if (pos < 0 || onSec <= 0) return false;
  if (offSec <= 0) return true;
  return pos % (onSec + offSec) < onSec;
}

static inline bool cycleValid(int onSec, int offSec, int maxOpen) {
  return onSec >= 1 && onSec <= maxOpen && offSec >= 0 && offSec <= 86400;
}

// ---- Set times ----

// Seconds since this time of day last came up on one of its days, or -1.
static inline int secondsSinceStart(int dow, int secOfDay, int days, int startMin) {
  for (int back = 0; back <= 7; back++) {
    int ago = back * 86400 + secOfDay - startMin * 60;
    if (ago >= 0 && (days & (1 << ((dow + 7 - back) % 7))) != 0) return ago;
  }
  return -1;
}

// Drip (soaker hose) wets no leaves, so sun never holds it. Overhead watering
// needs both the evening hours and light and UV that are low enough.
static inline bool sunAllows(bool drip, bool harsh, bool evening) {
  return drip || (!harsh && evening);
}

// Skip-unless-dry decision before starting: 0 water, 1 skip, 2 wait for the probe.
static inline int dryCheck(bool skipUnlessDry, int pct, int startPct) {
  if (!skipUnlessDry) return 0;
  if (pct < 0) return 2;
  if (pct <= startPct) return 0;
  return 1;
}

// With no light reading, assume harsh sun from 9:00 to 20:00.
static inline bool assumeHarsh(int secOfDay) {
  return secOfDay >= 32400 && secOfDay < 72000;
}

// ---- Drought restrictions ----

// May water at this moment? Days and odd/even use today's calendar date, also
// after midnight in an overnight window. parity: 0 any, 1 odd, 2 even dates.
static inline bool droughtAllows(int dow, int dayOfMonth, int secOfDay, int days, int parity, int startMin, int endMin) {
  if ((days & (1 << dow)) == 0) return false;
  if (parity == 1 && dayOfMonth % 2 == 0) return false;
  if (parity == 2 && dayOfMonth % 2 == 1) return false;
  return windowPosition(dow, secOfDay, 127, startMin, endMin) >= 0;
}

// ---- Moisture and light ----

// Percent from millivolts (dry reads higher than wet), or -1 when the probe is
// not calibrated or reads far outside its calibration (unplugged, shorted).
static inline int moisturePercent(int mv, int dryMv, int wetMv) {
  int span = dryMv - wetMv;
  if (wetMv <= 0 || span < 300) return -1;
  if (mv > dryMv + span / 5 || mv < wetMv - span / 5) return -1;
  int pct = (dryMv - mv) * 100 / span;
  if (pct < 0) return 0;
  if (pct > 100) return 100;
  return pct;
}

// Thirsty from startPct until stopPct. An unusable probe never asks for water.
static inline bool nextThirsty(bool was, int pct, int startPct, int stopPct) {
  if (pct < 0 || pct >= stopPct) return false;
  if (pct <= startPct) return true;
  return was;
}

// Too bright above maxLux, until it falls below 80% of that. A failed light
// sensor (-1) is handled by assumeHarsh instead.
static inline bool nextHarsh(bool was, int lux, int maxLux) {
  if (lux < 0) return false;
  if (lux > maxLux) return true;
  if (lux < maxLux / 5 * 4) return false;
  return was;
}

static inline bool moistureValid(int startPct, int stopPct, int onSec, int offSec, int dailySec, int maxOpen) {
  return startPct >= 1 && stopPct <= 95 && startPct + 3 <= stopPct && onSec >= 1 && onSec <= 1800 &&
         offSec >= 60 && offSec <= 86400 && dailySec >= onSec && dailySec <= maxOpen;
}

static inline bool windowValid(int startMin, int endMin, int offSec, int maxOpen) {
  if (startMin < 0 || startMin > 1439 || endMin < 0 || endMin > 1439) return false;
  // With no off time the valve stays open for the whole window.
  return offSec > 0 || windowLength(startMin, endMin) <= maxOpen;
}
