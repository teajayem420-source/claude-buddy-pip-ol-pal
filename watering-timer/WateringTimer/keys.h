#pragma once
// Sign-in, widget and Pip keys, saved together as one record so they can never
// disagree. Storage access is in WateringTimer.ino: tests/run-key-tests.ps1 compiles
// this file on a PC with storage that fails. Keep to this plain style for that.

static String session;       // sign-in token, 32 hex
static String widgetKey;     // read-only: can fetch the state, can change nothing
static String pipKey;        // empty = sharing off. Opens /pip-link and nothing else
static bool keysDirty = false;  // what is saved may be out of date: loop() retries

// Saves, then reads back: only an exact match counts as saved.
static inline bool keysSave() {
  keysDirty = true;
  String record = markText() + session + widgetKey + pipKey;
  if (!storeWrite(record)) return false;
  if (storeRead() != record) return false;
  if (!legacyRemove()) return false;
  keysDirty = false;
  return true;
}

// Saves a removal. If that fails, erasing the whole record also keeps the removed
// key dead: the next start then makes new keys (everyone signs in again).
// False = the removed key is dead now, but could return after a restart.
static inline bool keysRevoke() {
  if (keysSave()) return true;
  storeErase();
  legacyRemove();
  return textLen(storeRead()) == 0 && !legacyExists();
}

// New sign-in and widget keys, Pip link off.
static inline bool keysRenew() {
  session = randomKey();
  widgetKey = randomKey();
  pipKey = "";
  return keysRevoke();
}

static inline bool keysPipOff() {
  pipKey = "";
  return keysRevoke();
}

// Off unless the new key is really saved.
static inline bool keysPipOn() {
  if (textLen(pipKey) != 0) return true;
  pipKey = randomKey();
  if (keysSave()) return true;
  pipKey = "";
  keysRevoke();
  return false;
}

// The record starts with a mark of the page password, so a changed password ends
// every key even if nothing could be saved.
static inline void keysLoad() {
  String record = storeRead();
  int n = textLen(record);
  if ((n == 72 || n == 104) && textPart(record, 0, 8) == markText()) {
    session = textPart(record, 8, 32);
    widgetKey = textPart(record, 40, 32);
    pipKey = textPart(record, 72, n - 72);
    legacyRemove();
    return;
  }
  // Keys saved separately by an earlier build: move them into the record.
  if (n == 0 && legacyLoad()) {
    keysSave();
    return;
  }
  keysRenew();
}
