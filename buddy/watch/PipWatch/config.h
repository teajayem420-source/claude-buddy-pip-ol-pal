// Pip watch settings. Fill these in before uploading.
// Keep this file private: it holds your Wi-Fi password.
#pragma once

// Your own Wi-Fi and time zone can go in wifi-private.h instead (same three #defines);
// that file wins over the ones here and is left out of exports and uploads.
#if __has_include("wifi-private.h")
#include "wifi-private.h"
#endif

// Your home Wi-Fi (2.4 GHz; the ESP32 can't join 5 GHz-only networks)
#ifndef PIP_WIFI_SSID
#define PIP_WIFI_SSID     "your-wifi-name"
#endif
#ifndef PIP_WIFI_PASSWORD
#define PIP_WIFI_PASSWORD "your-wifi-password"
#endif

// Your time zone as a POSIX TZ string, for the clock. Examples:
//   "UTC0"                          UTC
//   "EST5EDT,M3.2.0,M11.1.0"        US Eastern
//   "CST6CDT,M3.2.0,M11.1.0"        US Central
//   "MST7MDT,M3.2.0,M11.1.0"        US Mountain
//   "PST8PDT,M3.2.0,M11.1.0"        US Pacific
//   "GMT0BST,M3.5.0/1,M10.5.0"      UK
//   "CET-1CEST,M3.5.0,M10.5.0/3"    Central Europe
#ifndef PIP_TZ
#define PIP_TZ "UTC0"
#endif

// UDP port the PC's status line sends Pip's mood to (must match statusline.ps1)
#define PIP_PORT 4210

// How long a mood from the PC lasts before Pip goes back to floating on its own
#define PIP_MOOD_TIMEOUT_MS (3UL * 60UL * 1000UL)

// Which watch: 206 = Waveshare ESP32-S3-Touch-AMOLED-2.06, 128 = Waveshare ESP32-S3-Touch-LCD-1.28 (round)
#ifndef PIP_BOARD
#define PIP_BOARD 206
#endif

#if PIP_BOARD == 206
// Pins from Waveshare's pin_config.h
#define PIN_LCD_D0   4
#define PIN_LCD_D1   5
#define PIN_LCD_D2   6
#define PIN_LCD_D3   7
#define PIN_LCD_SCK  11
#define PIN_LCD_CS   12
#define PIN_LCD_RST  8
#define TP_SDA 15
#define TP_SCL 14
#define TP_RST 9
#else
// Waveshare ESP32-S3-Touch-LCD-1.28 pins (from the Waveshare wiki)
#define PIN_LCD_BL   2
#define PIN_LCD_DC   8
#define PIN_LCD_CS   9
#define PIN_LCD_SCK  10
#define PIN_LCD_MOSI 11
#define PIN_LCD_MISO 12
#define PIN_LCD_RST  14
#define TP_SDA 6
#define TP_SCL 7
#define TP_RST 13
#endif
