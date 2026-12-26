#pragma once
// ---- Copy this file to config.h and fill it in, or run setup.ps1, which copies the timer's Wi-Fi settings ----

#define WIFI_SSID      "CHANGE-ME"   // your 2.4 GHz Wi-Fi. The repeater offers the same name and password.
#define WIFI_PASSWORD  "CHANGE-ME"   // 8 or more characters

// Sign-in for the repeater's own page (user "admin"). 8 to 63 characters.
#define PAGE_PASSWORD  "CHANGE-ME"

// 1 to 15, different on every repeater. Its page is on port 8080 plus this number.
#define REPEATER_NUMBER 1

// The watering timer's own Wi-Fi (MAC) address. With it, http://watering.local/ keeps working while
// the timer is behind a repeater. "" = only pass on Wi-Fi.
#define TIMER_MAC ""

// Only for a board without a colour light: the pin of its plain one.
// #define LIGHT_PIN 21         // Seeed XIAO ESP32S3, whose light is on when the pin is low:
// #define LIGHT_ON_LEVEL 0

static_assert(__builtin_strcmp(PAGE_PASSWORD, "CHANGE-ME") != 0, "Set PAGE_PASSWORD in config.h");
static_assert(sizeof(PAGE_PASSWORD) >= 9 && sizeof(PAGE_PASSWORD) <= 64, "PAGE_PASSWORD must be 8 to 63 characters");
static_assert(sizeof(WIFI_PASSWORD) >= 9, "WIFI_PASSWORD must be 8 or more characters");
static_assert(REPEATER_NUMBER >= 1 && REPEATER_NUMBER <= 15, "REPEATER_NUMBER must be 1 to 15");
