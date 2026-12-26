#pragma once
// Indoor air quality (IAQ) estimate from the BME680's gas resistance and humidity,
// on the usual 0 to 500 scale: lower is cleaner. This is an open approximation, not
// Bosch's BSEC IAQ, so compare it with itself over time rather than with other devices.
//
// Cleaner air gives a higher gas resistance. The cleanest air seen so far is the
// baseline, so the score needs time to learn and is best after the room has been
// aired out at least once. The baseline is saved, so a restart only needs a short wait.

const int IAQ_LEARN = 30;      // gas readings (one a minute) before the first score
const int IAQ_WARMUP = 5;      // after a start, the heater's first readings are skipped
const float IAQ_FORGET = 0.99995f;  // per reading: forgets about 7% a day, to follow drift

float iaqBaseline = 0;   // kohm, 0 = none yet
int iaqLearned = 0;      // readings counted towards IAQ_LEARN
int iaqSinceStart = 0;
int iaqValue = -1;       // -1 = still learning

void iaqLoad(float savedBaseline) {
  if (savedBaseline > 0) {
    iaqBaseline = savedBaseline;
    iaqLearned = IAQ_LEARN - IAQ_WARMUP;
  }
}

// Minutes until the first score, 0 once there is one.
int iaqWaitMinutes() { return iaqValue >= 0 ? 0 : IAQ_WARMUP + IAQ_LEARN - min(iaqSinceStart, IAQ_WARMUP) - iaqLearned; }

void iaqUpdate(float kohm, float rh) {
  if (!(kohm > 0) || !isfinite(rh)) return;
  if (iaqSinceStart < IAQ_WARMUP) { iaqSinceStart++; return; }
  iaqBaseline = max(kohm, iaqBaseline * IAQ_FORGET);
  if (iaqLearned < IAQ_LEARN) iaqLearned++;
  if (iaqLearned < IAQ_LEARN) { iaqValue = -1; return; }

  // Humidity: 25 points, best at 40 %. Gas: 75 points, best at the baseline.
  const float humBest = 40, humPoints = 25, gasPoints = 75;
  float off = rh - humBest;
  float hum = off > 0 ? (100 - humBest - off) / (100 - humBest) * humPoints
                      : (humBest + off) / humBest * humPoints;
  hum = constrain(hum, 0.0f, humPoints);
  float gas = kohm < iaqBaseline ? kohm / iaqBaseline * gasPoints : gasPoints;
  iaqValue = constrain((int)lroundf((100 - hum - gas) * 5), 0, 500);
}

const char *iaqLabel(int v) {
  if (v < 0) return "Learning";
  if (v <= 50) return "Excellent";
  if (v <= 100) return "Good";
  if (v <= 150) return "Lightly polluted";
  if (v <= 200) return "Moderately polluted";
  if (v <= 250) return "Heavily polluted";
  if (v <= 350) return "Severely polluted";
  return "Extremely polluted";
}
