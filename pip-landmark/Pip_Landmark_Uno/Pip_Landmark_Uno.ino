// Pip-Landmark for Arduino Uno R4 WiFi
// Battery OK:  motion guard + WiFi alerts + ESP32 extender
// Battery low: motion guard over Bluetooth only
// Libraries: ArduinoBLE, Adafruit INA219 (WiFiS3 comes with the board package)
// This board can't run WiFi and Bluetooth together, so the sketch swaps them.

#include <WiFiS3.h>
#include <ArduinoBLE.h>
#include <Wire.h>
#include <Adafruit_INA219.h>

// ---------- Your settings ----------
const char WIFI_NAME[] = "your-wifi-name";
const char WIFI_PASSWORD[] = "your-wifi-password";
// Anyone who knows the topic can read the alerts, so make it long and random.
const char ALERT_TOPIC[] = "change-me-to-something-long-and-random";

const int LOW_PERCENT = 50;      // below this: Bluetooth only
const int RESUME_PERCENT = 60;   // back above this: WiFi and extender return
const unsigned long ALERT_GAP_MS = 60000;
const unsigned long MOTION_HOLD_MS = 30000;
const unsigned long PIR_WARMUP_MS = 60000;
const float SOLAR_ON_MA = 20;

// Raw soil sensor readings (0-16383): measure yours in dry air and in water.
const int SOIL_DRY = 9000;
const int SOIL_WET = 4000;

// ---------- Pins ----------
const int PIR_PIN = 2;
const int BUTTON_PIN = 3;        // forces Bluetooth-only on or off
const int EXTENDER_PIN = 4;      // ESP32 load switch
const int SOLAR_LED_PIN = 5;     // LED through a 330 ohm resistor
const int BATTERY_PIN = A0;      // battery through 100k / 100k divider
const int SOIL_PIN = A1;

Adafruit_INA219 solarSensor;
bool solarSensorFound = false;
volatile bool motionSeen = false;
bool fullPower = false, bluetoothOnly = false, alertWaiting = false;
bool motionActive = false, bleRunning = false, buttonWasDown = false;
bool alertTried = false, connectTried = false;
unsigned long lastMotion = 0, lastAlert = 0, lastConnect = 0, lastCheck = 0;

void onMotion() { motionSeen = true; }

long averageRead(int pin) {
  long total = 0;
  for (int i = 0; i < 32; i++) total += analogRead(pin);
  return total / 32;
}

int batteryPercent() {
  // Approximate resting voltage to percent for a 3.7 V lithium-ion cell
  const float volts[] = {3.00, 3.45, 3.60, 3.68, 3.74, 3.80, 3.87, 3.95, 4.03, 4.10, 4.20};
  const int percent[] = {0, 10, 20, 30, 40, 50, 60, 70, 80, 90, 100};
  float v = averageRead(BATTERY_PIN) * 5.0 / 16383.0 * 2.0;
  if (v <= volts[0]) return 0;
  for (int i = 1; i < 11; i++) {
    if (v <= volts[i]) {
      return percent[i - 1] + (percent[i] - percent[i - 1]) *
             (v - volts[i - 1]) / (volts[i] - volts[i - 1]);
    }
  }
  return 100;
}

int soilPercent() {
  return constrain(map(averageRead(SOIL_PIN), SOIL_DRY, SOIL_WET, 0, 100), 0, 100);
}

float solarMilliamps() {
  if (!solarSensorFound) return 0;
  float ma = solarSensor.getShuntVoltage_mV() / 0.1;  // 0.1 ohm shunt
  return ma > 0 ? ma : 0;
}

void updateBluetooth(int battery, int soil, float solar) {
  if (!bleRunning) {
    bleRunning = BLE.begin();
    if (!bleRunning) { Serial.println("Bluetooth failed to start"); return; }
    BLE.setLocalName("Pip-Landmark");
    BLE.setConnectable(false);
  }
  // battery %, soil %, motion 0/1, solar current in steps of 10 mA
  byte data[4] = {(byte)battery, (byte)soil, (byte)(motionActive ? 1 : 0),
                  (byte)min(255, (int)(solar / 10))};
  BLE.stopAdvertise();
  BLE.setManufacturerData(0xFFFF, data, sizeof(data));
  BLE.advertise();
}

bool sendAlert(const char *text) {
  if (strstr(ALERT_TOPIC, "change-me")) {
    Serial.println("Alert not sent: choose your own ALERT_TOPIC first");
    return false;
  }
  WiFiSSLClient client;
  if (!client.connect("ntfy.sh", 443)) return false;
  client.print("POST /"); client.print(ALERT_TOPIC); client.println(" HTTP/1.1");
  client.println("Host: ntfy.sh");
  client.print("Content-Length: "); client.println(strlen(text));
  client.println("Connection: close");
  client.println();
  client.print(text);
  client.setTimeout(5000);
  String status = client.readStringUntil('\n');
  client.stop();
  return status.indexOf(" 200") > 0;
}

void setFullPower(bool on) {
  fullPower = on;
  digitalWrite(EXTENDER_PIN, on ? HIGH : LOW);
  if (on) {
    if (bleRunning) { BLE.stopAdvertise(); BLE.end(); bleRunning = false; }
    connectTried = false;
  } else {
    WiFi.disconnect();
    WiFi.end();
    alertWaiting = false;
  }
  Serial.println(on ? "WiFi and extender on" : "Bluetooth only");
}

void setup() {
  Serial.begin(115200);
  analogReadResolution(14);
  pinMode(PIR_PIN, INPUT);
  pinMode(BUTTON_PIN, INPUT_PULLUP);
  pinMode(EXTENDER_PIN, OUTPUT);
  pinMode(SOLAR_LED_PIN, OUTPUT);
  digitalWrite(EXTENDER_PIN, LOW);
  solarSensorFound = solarSensor.begin();
  if (!solarSensorFound) Serial.println("Solar sensor not found");
  attachInterrupt(digitalPinToInterrupt(PIR_PIN), onMotion, RISING);
}

void loop() {
  unsigned long now = millis();

  bool down = digitalRead(BUTTON_PIN) == LOW;
  if (down && !buttonWasDown) bluetoothOnly = !bluetoothOnly;
  buttonWasDown = down;

  bool checkNow = lastCheck == 0 || now - lastCheck >= 5000;
  if (motionSeen) {
    motionSeen = false;
    if (now > PIR_WARMUP_MS) {
      motionActive = true;
      lastMotion = now;
      alertWaiting = true;
      checkNow = true;
    }
  }
  if (motionActive && now - lastMotion > MOTION_HOLD_MS) motionActive = false;

  if (checkNow) {
    lastCheck = now;
    int battery = batteryPercent();
    int soil = soilPercent();
    float solar = solarMilliamps();
    digitalWrite(SOLAR_LED_PIN, solar >= SOLAR_ON_MA ? HIGH : LOW);

    bool wanted = fullPower;                       // 50-60%: stay as we are
    if (bluetoothOnly || battery < LOW_PERCENT) wanted = false;
    else if (battery >= RESUME_PERCENT) wanted = true;
    if (wanted != fullPower) setFullPower(wanted);

    if (!fullPower) updateBluetooth(battery, soil, solar);
    Serial.print("Battery "); Serial.print(battery);
    Serial.print("% soil "); Serial.print(soil);
    Serial.print("% motion "); Serial.print(motionActive);
    Serial.print(" solar mA "); Serial.println(solar);
  }

  if (fullPower) {
    if (WiFi.status() != WL_CONNECTED) {
      if (!connectTried || now - lastConnect >= 30000) {
        WiFi.begin(WIFI_NAME, WIFI_PASSWORD);
        connectTried = true;
        lastConnect = millis();
      }
    } else if (alertWaiting && (!alertTried || now - lastAlert >= ALERT_GAP_MS)) {
      if (sendAlert("Pip-Landmark: motion detected")) alertWaiting = false;
      alertTried = true;
      lastAlert = millis();
    }
  }
  if (bleRunning) BLE.poll();
  delay(50);
}
