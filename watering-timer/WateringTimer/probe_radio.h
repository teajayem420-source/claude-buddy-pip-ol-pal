#pragma once
// The radio message from a Pip-Landmark soil probe that skips joining Wi-Fi (its option 4).
// It goes straight to the timer over ESP-NOW, which needs far less power.
// Keep this file the same in WateringTimer and in Pip_Landmark_S3.
#include <Arduino.h>
#include <SHA2Builder.h>

struct __attribute__((packed)) ProbeRadio {
  char tag[4];        // "PLP1"
  uint8_t number;     // the Landmark's number
  uint8_t battery;    // percent
  uint16_t mv;        // soil sensor
  uint32_t chip;      // last three bytes of the chip's own address
  uint32_t count;     // goes up with every report, so a recorded one can't be used again
  uint8_t proof[16];  // made with PROBE_KEY, which itself is never sent
};
static_assert(sizeof(ProbeRadio) == 32, "ProbeRadio must be 32 bytes");

// HMAC-SHA256 of everything before the proof, cut to 16 bytes. The key is at most 64 characters.
static inline void probeRadioProof(const ProbeRadio &m, const char *key, uint8_t *out) {
  uint8_t inner[64] = {}, outer[64], hash[32];
  memcpy(inner, key, min(strlen(key), sizeof inner));
  for (int i = 0; i < 64; i++) {
    outer[i] = inner[i] ^ 0x5C;
    inner[i] ^= 0x36;
  }
  SHA256Builder first, second;
  first.begin();
  first.add(inner, sizeof inner);
  first.add((const uint8_t *)&m, offsetof(ProbeRadio, proof));
  first.calculate();
  first.getBytes(hash);
  second.begin();
  second.add(outer, sizeof outer);
  second.add(hash, sizeof hash);
  second.calculate();
  second.getBytes(hash);
  memcpy(out, hash, 16);
}

static inline bool probeRadioGenuine(const ProbeRadio &m, const char *key) {
  uint8_t want[16], wrong = 0;
  probeRadioProof(m, key, want);
  for (int i = 0; i < 16; i++) wrong |= want[i] ^ m.proof[i];
  return !wrong && !memcmp(m.tag, "PLP1", 4);
}
