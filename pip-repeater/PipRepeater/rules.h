#pragma once
// Rules for how repeaters choose what to join. No hardware access.
// Keep this file to plain int/bool functions: tests/run-tests.ps1 compiles it on a PC.

// Repeaters in a row, counted from the house. Each one roughly halves the speed.
static inline int maxHops() { return 4; }

// A house signal this strong (dBm) is used even if another repeater is louder.
static inline int goodHouseSignal() { return -72; }

// Is network A a better one to join than network B? pip = it belongs to another repeater.
static inline bool betterParent(bool aPip, int aSignal, bool bPip, int bSignal) {
  bool aGood = !aPip && aSignal >= goodHouseSignal(), bGood = !bPip && bSignal >= goodHouseSignal();
  if (aGood != bGood) return aGood;
  return aSignal > bSignal;
}

// Repeaters hand out 10.77.<hop>.x, so our own address says how many are between us and the house.
static inline int hopOf(int a, int b, int c) { return a == 10 && b == 77 ? c : 0; }

// Having lost its link, a repeater stops sharing, and joins another repeater only after this many seconds.
// By then any that depended on it have stopped too, so two can't end up joined to each other with no way home.
static inline int quietSec() { return 60; }
static inline int lostSec() { return 12; }

static inline bool mayJoinPip(int quietFor) { return quietFor >= quietSec(); }

// 1 to 4, like the bars on a phone.
static inline int signalBars(int dbm) { return dbm >= -60 ? 4 : dbm >= -67 ? 3 : dbm >= -75 ? 2 : 1; }

// Repeaters tell the one above them, every 10 seconds, what can be reached through them.
static inline bool newsFresh(int now, int heardAt) { return heardAt >= 0 && now >= heardAt && now - heardAt <= 35; }

// Place 0 is the watering timer's page. Places 1 to 15 are the repeaters' own pages.
static inline int portOf(int place) { return place == 0 ? 80 : 8080 + place; }
