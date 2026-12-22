// Pip watch settings. Fill these in before uploading.
// Keep this file private: it holds your Wi-Fi password.
#pragma once

// Your home Wi-Fi (2.4 GHz; the ESP32 can't join 5 GHz-only networks)
#define PIP_WIFI_SSID     "your-wifi-name"
#define PIP_WIFI_PASSWORD "your-wifi-password"

// Your time zone as a POSIX TZ string, for the clock. Examples:
//   "UTC0"                          UTC
//   "EST5EDT,M3.2.0,M11.1.0"        US Eastern
//   "CST6CDT,M3.2.0,M11.1.0"        US Central
//   "MST7MDT,M3.2.0,M11.1.0"        US Mountain
//   "PST8PDT,M3.2.0,M11.1.0"        US Pacific
//   "GMT0BST,M3.5.0/1,M10.5.0"      UK
//   "CET-1CEST,M3.5.0,M10.5.0/3"    Central Europe
#define PIP_TZ "UTC0"

// UDP port the PC's status line sends Pip's mood to (must match statusline.ps1)
#define PIP_PORT 4210

// How long a mood from the PC lasts before Pip goes back to floating on its own
#define PIP_MOOD_TIMEOUT_MS (3UL * 60UL * 1000UL)

// Waveshare ESP32-S3-Touch-LCD-1.28 pins (from the Waveshare wiki)
#define PIN_LCD_BL   2
#define PIN_LCD_DC   8
#define PIN_LCD_CS   9
#define PIN_LCD_SCK  10
#define PIN_LCD_MOSI 11
#define PIN_LCD_MISO 12
#define PIN_LCD_RST  14
