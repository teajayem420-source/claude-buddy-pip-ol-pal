// Quiet gadget detector for the boards around the house. It notes which cameras, trackers and
// other gadgets are broadcasting nearby, and shows nothing itself: desktop Pip collects the list
// (GET /pip-gadgets, with the Pip key) for the Home hub and the watch.
// It only listens. This file is the same in the thermostat and the watering timer.
// What each gadget looks like comes from SquachWatch-CYD (GPL-3.0, see LICENSE-GPL-3.0.txt).
#pragma once
#include <Arduino.h>
#include <BLE.h>

#ifndef GADGET_LISTEN
#define GADGET_LISTEN 1   // 0 = leave the detector out
#endif

namespace Gadgets {
  // Starts the detector a minute after power-on, so the board's real work is up first. If the
  // board's last restart was a crash it stays off until the next normal restart.
  // ownBluetooth: true = also run the Bluetooth scans here; false = the sketch already scans and calls hear().
  void begin(bool ownBluetooth);
  void hear(const BLEAdvertisedDevice &d);   // one Bluetooth advert; safe in the Bluetooth task
  bool on();
  String json();                             // everything heard in the last hour
}
