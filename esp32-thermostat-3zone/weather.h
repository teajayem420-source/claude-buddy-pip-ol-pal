// Weather for Pip's screen, like Pip's widget: the weather now and the next 2 days, from
// Open-Meteo (free, no key). The town is found once from the internet address (ip-api.com),
// the same fallback the widget uses. Checked every 30 minutes in its own task.
#pragma once
#include <HTTPClient.h>

struct Weather {
  bool ok = false;
  float temp = 0;
  int code = 0, isDay = 1;
  float hi[3] = {}, lo[3] = {};
  int dayCode[3] = {};
  char place[24] = "";
  uint32_t at = 0;          // millis() of the last good check
} weather;
float weatherLat = NAN, weatherLon = NAN;

// The first number after "key": in s (from), or NAN
float jsonNum(const String &s, const char *key, int from = 0) {
  int i = s.indexOf(key, from);
  if (i < 0) return NAN;
  i = s.indexOf(':', i);
  return i < 0 ? NAN : s.substring(i + 1).toFloat();
}
// The n-th number in the array "key":[...]
float jsonArr(const String &s, const char *key, int n) {
  int i = s.indexOf(key);
  if (i < 0) return NAN;
  i = s.indexOf('[', i);
  for (int k = 0; k < n && i >= 0; k++) i = s.indexOf(',', i + 1);
  return i < 0 ? NAN : s.substring(i + 1).toFloat();
}

String httpGet(const String &url) {
  HTTPClient http;
  http.setTimeout(10000);
  http.setUserAgent("PipThermostat/1.0");
  if (!http.begin(url)) return "";
  int code = http.GET();
  String body = code == 200 ? http.getString() : "";
  http.end();
  return body;
}

bool weatherFind() {
  String s = httpGet("http://ip-api.com/json/?fields=status,lat,lon,city");
  if (s.indexOf("success") < 0) return false;
  weatherLat = jsonNum(s, "\"lat\"");
  weatherLon = jsonNum(s, "\"lon\"");
  int c = s.indexOf("\"city\":\"");
  if (c >= 0) {
    String city = s.substring(c + 8, s.indexOf('"', c + 8));
    lockState();
    strlcpy(weather.place, city.c_str(), sizeof(weather.place));
    unlockState();
  }
  return !isnan(weatherLat) && !isnan(weatherLon);
}

bool weatherCheck() {
  if (isnan(weatherLat) && !weatherFind()) return false;
  char url[256];
  snprintf(url, sizeof(url),
           "http://api.open-meteo.com/v1/forecast?latitude=%.3f&longitude=%.3f&current=temperature_2m,weather_code,is_day"
           "&daily=weather_code,temperature_2m_max,temperature_2m_min&timezone=auto&forecast_days=3",
           weatherLat, weatherLon);
  String s = httpGet(url);
  int cur = s.indexOf("\"current\":");
  if (cur < 0) return false;
  Weather w = weather;
  w.temp = jsonNum(s, "\"temperature_2m\"", cur);
  w.code = (int)jsonNum(s, "\"weather_code\"", cur);
  w.isDay = (int)jsonNum(s, "\"is_day\"", cur);
  int daily = s.indexOf("\"daily\":");
  if (daily < 0 || isnan(w.temp)) return false;
  String d = s.substring(daily);
  for (int k = 0; k < 3; k++) {
    w.hi[k] = jsonArr(d, "\"temperature_2m_max\"", k);
    w.lo[k] = jsonArr(d, "\"temperature_2m_min\"", k);
    w.dayCode[k] = (int)jsonArr(d, "\"weather_code\"", k);
  }
  w.ok = true;
  w.at = millis();
  lockState();
  weather = w;
  unlockState();
  return true;
}

void weatherTask(void *) {
  for (;;) {
    bool good = WiFi.status() == WL_CONNECTED && weatherCheck();
    Serial.printf("Weather: %s\n", good ? "updated" : "not available yet");
    vTaskDelay(pdMS_TO_TICKS(good ? 30UL * 60000 : 2UL * 60000));
  }
}

void startWeather() { xTaskCreate(weatherTask, "weather", 8192, nullptr, 1, nullptr); }

// Open-Meteo weather codes in words
const char *weatherWord(int code) {
  if (code == 0) return "clear";
  if (code <= 2) return "some cloud";
  if (code == 3) return "cloudy";
  if (code == 45 || code == 48) return "foggy";
  if (code >= 51 && code <= 57) return "drizzle";
  if ((code >= 61 && code <= 67) || (code >= 80 && code <= 82)) return "rain";
  if ((code >= 71 && code <= 77) || code == 85 || code == 86) return "snow";
  if (code >= 95) return "storms";
  return "";
}
