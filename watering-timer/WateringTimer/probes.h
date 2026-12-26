#pragma once
// Rules for soil probes on Pip-Landmark boards, which report over Wi-Fi or straight by radio. No hardware access.
// Keep this file to plain int/bool functions: tests/run-probe-tests.ps1 compiles it on a PC.
// All times are seconds since the timer started.

// Landmarks report every minute while they are on. On a low battery they sleep for 20 minutes at
// a time, or 30 when it is very low. A reading may be this old: longer than either gap, but a
// Landmark that misses a whole turn stops counting until it is back.
static inline int probeStaleSec() { return 3000; }

// Is a report believable? battery: percent, or 255 when no battery is fitted.
static inline bool probeReportValid(int number, int mv, int battery) {
  return number >= 1 && number <= 40 && mv >= 0 && mv <= 3300 && ((battery >= 0 && battery <= 100) || battery == 255);
}

// readAt -1 = never reported. An old reading counts as no reading, so it cannot start watering.
static inline bool probeFresh(int now, int readAt) {
  return readAt >= 0 && now >= readAt && now - readAt <= probeStaleSec();
}

// A reading from before the last watering soaked in would ask for the same water again.
// closedAt: when the valve last closed, -1 = not since the timer started.
static inline bool probeSettled(int readAt, int closedAt, int soakSec) {
  return readAt >= 0 && (closedAt < 0 || readAt - closedAt >= soakSec);
}

// Two boards given the same number: keep the first one while it is still reporting.
static inline bool probeClash(bool fresh, int chip, int newChip) {
  return fresh && chip != newChip;
}

// Radio reports are numbered. One that isn't newer than the last from that board is a recording.
static inline bool probeCountNew(bool sameChip, long last, long count) {
  return !sameChip || count > last;
}
