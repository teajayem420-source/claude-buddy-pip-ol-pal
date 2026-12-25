// The full Pip for the AMOLED 2.06 watch: everything desktop Pip does, on your wrist.
//   ui.h      touch, menus, on-screen keyboard, his reactions
//   link.h    Wi-Fi, the paired link to Pip on the PC, saved files, sound and battery
//   games.h   Q20, Hangman, one-word story, poems, dice, letters, magic, Yacht and 10,000
//   radar.h   where the gadgets ahead of you might be: rough distance, and direction after turning side to side
//   screens.h home, menus, outfits, backgrounds, food and gas, friends, Guard, gadgets, settings
#pragma once
#if __has_include("selftest-on.h")
#define PIP_SELFTEST 1   // test builds only
#endif
#include <FFat.h>
#include <ESP_I2S.h>
#include <qrcode.h>
#include <atomic>
#include <algorithm>
#include <array>
#include <functional>
#include <vector>
#include "ui.h"
#include "link.h"
#include "games.h"
#include "radar.h"
#include "screens.h"
