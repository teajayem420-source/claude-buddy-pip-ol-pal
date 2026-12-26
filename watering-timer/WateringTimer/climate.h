#pragma once
// Fan, heater, grow light and BME680 rules, with no hardware access. Keep this file to plain
// int/bool/double functions: tests/run-climate-tests.ps1 compiles it on a PC.

// ---- Fan ----

// On when it is too warm OR too humid. Off only when it is 1.5 C cooler AND 5% drier
// than the limits, so it does not chatter. t10 = degrees C x 10.
static inline bool nextFan(bool was, int t10, int hum, int onT10, int onHum) {
  if (t10 >= onT10 || hum >= onHum) return true;
  if (t10 <= onT10 - 15 && hum <= onHum - 5) return false;
  return was;
}

// With no air reading: run the fan, unless it was cold at the last reading and the
// heater is in use. The heater is off without a reading, so a fan would only chill.
static inline bool fanWithoutSensor(bool heaterInUse, bool wasCold) {
  return !(heaterInUse && wasCold);
}

// ---- Heater ----

// On at or below the limit, off 1.5 C above it. No reading always means off.
static inline bool nextHeat(bool was, bool haveReading, int t10, int onT10) {
  if (!haveReading || t10 >= onT10 + 15) return false;
  if (t10 <= onT10) return true;
  return was;
}

// The fan limit must be 3 C above the heater limit, so temperature never runs both.
static inline bool heatValid(int heatT10, int fanT10) {
  return heatT10 >= 10 && heatT10 <= 300 && heatT10 + 30 <= fanT10;
}

// ---- Grow light ----

// Bright enough without the lamp? True from offLux until the light falls to onLux.
// No light reading (-1) counts as dark: the lamp then simply follows its hours.
static inline bool nextBright(bool was, int lux, int offLux, int onLux) {
  if (lux < 0) return false;
  if (lux >= offLux) return true;
  if (lux <= onLux) return false;
  return was;
}

// ---- Both ----

// mode: 0 off, 1 automatic, 2 always on.
static inline bool outputOn(int mode, bool autoWants) {
  return mode == 2 || (mode == 1 && autoWants);
}

static inline bool climateValid(int onT10, int onHum, int startMin, int endMin, int offLux, int onLux) {
  return onT10 >= 50 && onT10 <= 500 && onHum >= 20 && onHum <= 95 && startMin >= 0 && startMin <= 1439 &&
         endMin >= 0 && endMin <= 1439 && offLux >= 100 && offLux <= 100000 && onLux >= 0 &&
         onLux <= offLux / 5 * 4;
}

// ---- BME680: Bosch's published compensation formulas ----

static inline double bmeTemp(int adc, int t1, int t2, int t3) {
  double a = (adc / 16384.0 - t1 / 1024.0) * t2;
  double b = adc / 131072.0 - t1 / 8192.0;
  return (a + b * b * t3 * 16.0) / 5120.0;
}

static inline double bmeHum(int adc, double temp, int h1, int h2, int h3, int h4, int h5, int h6, int h7) {
  double a = adc - (h1 * 16.0 + h3 / 2.0 * temp);
  double b = a * (h2 / 262144.0 * (1.0 + h4 / 16384.0 * temp + h5 / 1048576.0 * temp * temp));
  double r = b + (h6 / 16384.0 + h7 / 2097152.0 * temp) * b * b;
  if (r < 0) return 0;
  if (r > 100) return 100;
  return r;
}

// Pressure in hPa as measured here, not adjusted to sea level. 0 = bad calibration.
static inline double bmePress(int adc, double temp, int p1, int p2, int p3, int p4, int p5, int p6, int p7, int p8,
                              int p9, int p10) {
  double a = temp * 2560.0 - 64000.0;
  double b = a * a * (p6 / 131072.0) + a * p5 * 2.0;
  b = b / 4.0 + p4 * 65536.0;
  a = (1.0 + (p3 * a * a / 16384.0 + p2 * a) / 524288.0 / 32768.0) * p1;
  if (a == 0) return 0;
  double p = (1048576.0 - adc - b / 4096.0) * 6250.0 / a;
  double q = p / 256.0;
  p += (p9 * p * p / 2147483648.0 + p * (p8 / 32768.0) + q * q * q * (p10 / 131072.0) + p7 * 128.0) / 16.0;
  return p / 100.0;
}

// Gas resistance in kOhm. The BME680 and BME688 need different formulas.
static inline double bmeGas(int adc, int range, int swErr, bool is688) {
  if (is688) return 1000.0 * (262144 >> range) / (4096.0 + 3.0 * (adc - 512));
  double k1 = range == 5 || range == 13 ? -1 : range == 7 ? -0.8 : range == 10 ? -0.2 : range == 11 ? -0.5 : 0;
  double k2 = range == 4 ? 0.1 : range == 5 ? 0.7 : range == 7 ? -0.8 : range == 8 ? -0.1 : 0;
  double a = (1340.0 + 5.0 * swErr) * (1.0 + k1 / 100.0);
  return 0.001 / ((1.0 + k2 / 100.0) * 0.000000125 * (1 << range) * ((adc - 512.0) / a + 1.0));
}

// Register value that heats the gas sensor to the target temperature.
static inline int bmeHeat(double target, double ambient, int g1, int g2, int g3, int range, int val) {
  double a = (g1 / 16.0 + 49.0) * (1.0 + (g2 / 32768.0 * 0.0005 + 0.00235) * target) + g3 / 1024.0 * ambient;
  double r = 3.4 * (a * (4.0 / (4.0 + range)) * (1.0 / (1.0 + val * 0.002)) - 25.0);
  return r < 0 ? 0 : r > 255 ? 255 : (int)r;
}
