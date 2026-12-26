// Temperatures for the page's graphs and the hysteresis helper: every 2 minutes for the
// last 24 hours, each zone's average temperature, its target and how many of the 120
// seconds it was calling. Kept in memory only, so it starts again after a restart.
#pragma once

const int TL_STEP = 120, TL_N = 720;
const int16_t TL_NONE = INT16_MIN;
struct TlPoint { int16_t t, set; uint8_t on; };   // t and set in tenths of a degree
TlPoint tlog[3][TL_N];
int tlNext = 0, tlCount = 0, tlSec = 0;
float tlSum[3];
int tlReads[3], tlOn[3];
uint32_t tlLastMs = 0;

// Call once a second with the state locked.
void tlTick() {
  for (int i = 0; i < 3; i++) {
    const Zone &z = zones[i];
    if (!z.fault && z.sensor) { tlSum[i] += z.temp; tlReads[i]++; }
    if (z.call) tlOn[i]++;
  }
  if (++tlSec < TL_STEP) return;
  tlSec = 0;
  for (int i = 0; i < 3; i++) {
    const Zone &z = zones[i];
    TlPoint &p = tlog[i][tlNext];
    p.t = tlReads[i] ? (int16_t)lroundf(tlSum[i] / tlReads[i] * 10) : TL_NONE;
    bool off = !z.enabled || (z.type == FANZONE ? z.mode != FZ_AUTO : z.mode == OFF);
    p.set = off ? TL_NONE : (int16_t)lroundf((z.mode == COOL ? z.coolSet : z.heatSet) * 10);
    p.on = (uint8_t)min(tlOn[i], TL_STEP);
    tlSum[i] = 0;
    tlReads[i] = tlOn[i] = 0;
  }
  tlNext = (tlNext + 1) % TL_N;
  if (tlCount < TL_N) tlCount++;
  tlLastMs = millis();
}
