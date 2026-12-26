// Roughly where something is, from how strongly three or more listeners in known spots hear it. The same method as
// locate() in pip-speaker's pip_locate.py. Plain C++, so it can be tested on a PC.
#pragma once
#include <algorithm>
#include <math.h>
#include <utility>
#include <vector>
struct Ear { float x, y, rssi; };                // metres right and up from the middle, and signal in dBm
struct Spot { bool placed; int near; float x, y, within; };   // near: the loudest ear, or -1. within: holds it 2 times out of 3
const float FADE = 2.5f, WOBBLE = 6, AT_1M_SPREAD = 8, STEP = .25f, MARGIN = 2;   // 25 dB for every 10 times the distance
const int MOST_STEPS = 48;                       // in a big house the steps grow instead, so a search stays quick
Spot locate(const std::vector<Ear> &e, float at1m = -62) {
  Spot o = {false, -1, 0, 0, 0}; int k = e.size(); if (!k) return o;
  o.near = 0; for (int i = 1; i < k; i++) if (e[i].rssi > e[o.near].rssi) o.near = i;
  if (k < 3) return o;
  float x0 = e[0].x, x1 = x0, y0 = e[0].y, y1 = y0;
  for (auto &p : e) { x0 = std::min(x0, p.x); x1 = std::max(x1, p.x); y0 = std::min(y0, p.y); y1 = std::max(y1, p.y); }
  x0 -= MARGIN; x1 += MARGIN; y0 -= MARGIN; y1 += MARGIN;
  float step = std::max(STEP, std::max(x1 - x0, y1 - y0) / MOST_STEPS), shrink = AT_1M_SPREAD * AT_1M_SPREAD / (WOBBLE * WOBBLE + k * AT_1M_SPREAD * AT_1M_SPREAD);
  int nx = (int)((x1 - x0) / step) + 1, ny = (int)((y1 - y0) / step) + 1; std::vector<float> w(nx * ny); float best = 1e30f;
  for (int i = 0; i < nx; i++) for (int j = 0; j < ny; j++) {
    float x = x0 + i * step, y = y0 + j * step, sum = 0, sq = 0;
    // what each reading says beyond "at1m, faded by distance"; its real strength is unknown, so the part all ears share counts for little
    for (auto &p : e) { float dx = x - p.x, dy = y - p.y, d = p.rssi - at1m + 5 * FADE * log10f(std::max(.09f, dx * dx + dy * dy)); sum += d; sq += d * d; }
    best = std::min(best, w[i * ny + j] = sq - shrink * sum * sum);
  }
  float total = 0, sx = 0, sy = 0;
  for (int i = 0; i < nx; i++) for (int j = 0; j < ny; j++) { float &v = w[i * ny + j]; v = expf((best - v) / (2 * WOBBLE * WOBBLE)); total += v; sx += v * (x0 + i * step); sy += v * (y0 + j * step); }
  o.x = sx / total; o.y = sy / total;
  std::vector<std::pair<float, float>> far(nx * ny);
  for (int i = 0; i < nx; i++) for (int j = 0; j < ny; j++) far[i * ny + j] = {hypotf(x0 + i * step - o.x, y0 + j * step - o.y), w[i * ny + j]};
  std::sort(far.begin(), far.end()); float held = 0, r = 0;
  for (auto &f : far) { r = f.first; held += f.second; if (held >= .68f * total) break; }
  o.within = std::max(r, STEP); o.placed = true; return o;
}
