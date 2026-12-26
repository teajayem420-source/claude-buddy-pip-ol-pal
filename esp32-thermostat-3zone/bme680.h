#pragma once
// Minimal BME680 driver over I2C: temperature, humidity, pressure, gas resistance.
// On a BME688 the gas value is left out, because it measures gas differently.
#include <Wire.h>

struct BmeCal {
  double t1, t2, t3, h1, h2, h3, h4, h5, h6, h7;
  double p1, p2, p3, p4, p5, p6, p7, p8, p9, p10;
  double g1, g2, g3, heatRange, heatVal, rangeErr;
};

// ---- Bosch's compensation formulas ----
double bmeTemperature(const BmeCal &k, double adc) {
  double a = (adc / 16384.0 - k.t1 / 1024.0) * k.t2;
  double b = adc / 131072.0 - k.t1 / 8192.0;
  return (a + b * b * k.t3 * 16.0) / 5120.0;
}

double bmeHumidity(const BmeCal &k, double adc, double c) {
  double a = adc - (k.h1 * 16.0 + k.h3 / 2.0 * c);
  double b = a * (k.h2 / 262144.0 * (1.0 + k.h4 / 16384.0 * c + k.h5 / 1048576.0 * c * c));
  double h = b + (k.h6 / 16384.0 + k.h7 / 2097152.0 * c) * b * b;
  return h < 0.0 ? 0.0 : h > 100.0 ? 100.0 : h;
}

// Pascals
double bmePressure(const BmeCal &k, double adc, double c) {
  double a = c * 2560.0 - 64000.0;
  double b = (a * a * (k.p6 / 131072.0) + a * k.p5 * 2.0) / 4.0 + k.p4 * 65536.0;
  double d = (1.0 + (k.p3 * a * a / 16384.0 + k.p2 * a) / 524288.0 / 32768.0) * k.p1;
  if (d == 0.0) return 0.0;
  double p = (1048576.0 - adc - b / 4096.0) * 6250.0 / d;
  double q = p / 256.0;
  return p + (k.p9 * p * p / 2147483648.0 + p * k.p8 / 32768.0 +
              q * q * q * k.p10 / 131072.0 + k.p7 * 128.0) / 16.0;
}

// Ohms
double bmeGas(const BmeCal &k, int adc, int range) {
  const double K1[16] = {0, 0, 0, 0, 0, -1, 0, -0.8, 0, 0, -0.2, -0.5, 0, -1, 0, 0};
  const double K2[16] = {0, 0, 0, 0, 0.1, 0.7, 0, -0.8, -0.1, 0, 0, 0, 0, 0, 0, 0};
  double a = (1340.0 + 5.0 * k.rangeErr) * (1.0 + K1[range] / 100.0);
  double b = 1.0 + K2[range] / 100.0;
  return 1.0 / (b * 0.000000125 * (double)(1 << range) * ((adc - 512.0) / a + 1.0));
}

// Register value that heats the gas plate to the target temperature
int bmeHeater(const BmeCal &k, double target, double ambient) {
  double a = (k.g1 / 16.0 + 49.0) * (1.0 + (k.g2 / 32768.0 * 0.0005 + 0.00235) * target);
  double b = a + k.g3 / 1024.0 * ambient;
  double r = 3.4 * (b * (4.0 / (4.0 + k.heatRange)) / (1.0 + k.heatVal * 0.002) - 25.0);
  return r < 0.0 ? 0 : r > 255.0 ? 255 : (int)r;
}

// ---- I2C ----
BmeCal bmeCal;
uint8_t bmeAddress = 0;     // 0 = not found
bool bmeStarted = false;    // a measurement is under way
bool bmeGasRun = false;     // ...and it includes gas
bool bmeHasGas = false;
int bmeSinceGas = 0;
uint32_t bmeGasCount = 0;   // goes up by one with each new gas reading
double bmeLastC = 20.0;

struct BmeData { float c, rh, hpa, kohm; };  // kohm < 0 = no gas value yet

bool bmeWrite(uint8_t reg, uint8_t value) {
  Wire.beginTransmission(bmeAddress);
  Wire.write(reg);
  Wire.write(value);
  return Wire.endTransmission() == 0;
}

bool bmeRead(uint8_t reg, uint8_t *d, int n) {
  Wire.beginTransmission(bmeAddress);
  Wire.write(reg);
  if (Wire.endTransmission() != 0) return false;
  if ((int)Wire.requestFrom((int)bmeAddress, n) != n) return false;
  for (int i = 0; i < n; i++) d[i] = Wire.read();
  return true;
}

int16_t s16(const uint8_t *d) { return (int16_t)(d[1] << 8 | d[0]); }

// What the last search saw at 0x77 and 0x76: -1 = no answer, else the chip ID
// (0x61 BME680, 0x60 BME280, 0x58 BMP280).
int bmeSeen[2] = {-1, -1};

bool bmeSetup() {
  int slot = 0;
  for (uint8_t address : {(uint8_t)0x77, (uint8_t)0x76}) {
    bmeAddress = address;
    uint8_t id = 0, variant = 0, r[5], a[23], e[14];
    bool answered = bmeRead(0xD0, &id, 1);
    bmeSeen[slot++] = answered ? id : -1;
    if (!answered || id != 0x61) continue;
    if (!bmeWrite(0xE0, 0xB6)) continue;  // reset
    delay(10);
    if (!bmeRead(0x8A, a, 23) || !bmeRead(0xE1, e, 14) || !bmeRead(0x00, r, 5) ||
        !bmeRead(0xF0, &variant, 1)) continue;
    BmeCal &k = bmeCal;
    k.t1 = (uint16_t)s16(e + 8); k.t2 = s16(a);         k.t3 = (int8_t)a[2];
    k.p1 = (uint16_t)s16(a + 4); k.p2 = s16(a + 6);     k.p3 = (int8_t)a[8];
    k.p4 = s16(a + 10);          k.p5 = s16(a + 12);    k.p7 = (int8_t)a[14];
    k.p6 = (int8_t)a[15];        k.p8 = s16(a + 18);    k.p9 = s16(a + 20);
    k.p10 = a[22];
    k.h1 = e[2] << 4 | (e[1] & 0x0F);
    k.h2 = e[0] << 4 | e[1] >> 4;
    k.h3 = (int8_t)e[3]; k.h4 = (int8_t)e[4]; k.h5 = (int8_t)e[5];
    k.h6 = e[6];         k.h7 = (int8_t)e[7];
    k.g2 = s16(e + 10);  k.g1 = (int8_t)e[12]; k.g3 = (int8_t)e[13];
    k.heatVal = (int8_t)r[0];
    k.heatRange = (r[2] >> 4) & 3;
    k.rangeErr = (int8_t)(r[4] & 0xF0) / 16;
    // Blank calibration means a bad or fake part
    if (k.t1 == 0 || k.t1 == 65535 || k.t2 == 0 || k.t2 == -1) continue;
    bmeHasGas = variant == 0;
    bmeSinceGas = 0;
    // humidity x1, no filter, gas off
    if (!bmeWrite(0x72, 0x01) || !bmeWrite(0x75, 0x00) || !bmeWrite(0x71, 0x00)) continue;
    return true;
  }
  bmeAddress = 0;
  return false;
}

bool bmeStart() {
  // The chip measures temperature before it heats the gas plate. Gas runs once a
  // minute, so the plate has time to cool and barely affects the temperature.
  bmeGasRun = bmeHasGas && ++bmeSinceGas >= 60;
  if (bmeGasRun) {
    bmeSinceGas = 0;
    if (!bmeWrite(0x5A, bmeHeater(bmeCal, 320.0, bmeLastC)) ||
        !bmeWrite(0x64, 0x65)) return false;  // 148 ms
  }
  return bmeWrite(0x70, bmeGasRun ? 0x00 : 0x08) &&  // heater allowed or off
         bmeWrite(0x71, bmeGasRun ? 0x10 : 0x00) &&
         bmeWrite(0x74, 0x8D);  // temperature x8, pressure x4, measure once
}

// Call once a second: collects the last measurement, then starts the next.
// Any failure sets the sensor up again, so an old reading is never reused.
bool bmePoll(BmeData &out) {
  bool good = false;
  if (bmeAddress && bmeStarted) {
    uint8_t d[15];  // registers 0x1D to 0x2B
    if (bmeRead(0x1D, d, 15) && (d[0] & 0x80) && !(d[0] & 0x60)) {
      uint32_t rawP = (uint32_t)d[2] << 12 | (uint32_t)d[3] << 4 | d[4] >> 4;
      uint32_t rawT = (uint32_t)d[5] << 12 | (uint32_t)d[6] << 4 | d[7] >> 4;
      uint32_t rawH = (uint32_t)d[8] << 8 | d[9];
      double c = bmeTemperature(bmeCal, rawT);
      double rh = bmeHumidity(bmeCal, rawH, c);
      double pa = bmePressure(bmeCal, rawP, c);
      // 0x80000 and 0x8000 mean "not measured", for example after a power dip
      good = rawT != 0x80000 && rawT != 0 && rawT != 0xFFFFF && rawP != 0x80000 && rawH != 0x8000 &&
             isfinite(c) && isfinite(rh) && isfinite(pa) && c >= -30.0 && c <= 80.0 &&
             pa >= 30000.0 && pa <= 110000.0;
      if (good) {
        bmeLastC = c;
        out.c = c;
        out.rh = rh;
        out.hpa = pa / 100.0;
        if (bmeGasRun) {
          bool valid = (d[14] & 0x30) == 0x30;  // valid, and the heater got hot enough
          out.kohm = valid ? bmeGas(bmeCal, d[13] << 2 | d[14] >> 6, d[14] & 0x0F) / 1000.0 : -1.0;
          if (valid) bmeGasCount++;
        }
      }
    }
    if (!good) bmeAddress = 0;
  }
  if (!good) out.kohm = -1.0f;
  if (!bmeAddress) bmeSetup();
  bmeStarted = bmeAddress && bmeStart();
  if (!bmeStarted) bmeAddress = 0;
  return good;
}
