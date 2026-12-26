#pragma once
// Minimal DS18B20 driver: exactly one sensor per pin, 4.7k resistor to 3.3 V.
portMUX_TYPE wireMux = portMUX_INITIALIZER_UNLOCKED;

bool wireReset(int pin) {
  pinMode(pin, INPUT_PULLUP);
  digitalWrite(pin, LOW);
  pinMode(pin, OUTPUT_OPEN_DRAIN);
  digitalWrite(pin, LOW);
  delayMicroseconds(500);
  portENTER_CRITICAL(&wireMux);
  digitalWrite(pin, HIGH);
  delayMicroseconds(70);
  bool present = digitalRead(pin) == LOW;
  portEXIT_CRITICAL(&wireMux);
  delayMicroseconds(430);
  return present && digitalRead(pin) == HIGH;  // a shorted wire stays low
}

void wireWrite(int pin, uint8_t value) {
  for (int i = 0; i < 8; i++) {
    bool one = value & (1 << i);
    portENTER_CRITICAL(&wireMux);
    digitalWrite(pin, LOW);
    delayMicroseconds(one ? 5 : 65);
    digitalWrite(pin, HIGH);
    portEXIT_CRITICAL(&wireMux);
    delayMicroseconds(one ? 65 : 5);
  }
}

uint8_t wireRead(int pin) {
  uint8_t value = 0;
  for (int i = 0; i < 8; i++) {
    portENTER_CRITICAL(&wireMux);
    digitalWrite(pin, LOW);
    delayMicroseconds(2);
    digitalWrite(pin, HIGH);
    delayMicroseconds(9);
    if (digitalRead(pin)) value |= 1 << i;
    portEXIT_CRITICAL(&wireMux);
    delayMicroseconds(60);
  }
  return value;
}

void sensorStart(int pin) {
  if (!wireReset(pin)) return;
  wireWrite(pin, 0xCC);  // the only sensor on this wire
  wireWrite(pin, 0x44);  // start measuring, takes up to 750 ms
}

bool sensorRead(int pin, float &c) {
  if (!wireReset(pin)) return false;
  wireWrite(pin, 0xCC);
  wireWrite(pin, 0xBE);
  uint8_t d[9], crc = 0;
  for (int i = 0; i < 9; i++) d[i] = wireRead(pin);
  for (int i = 0; i < 8; i++) {
    uint8_t b = d[i];
    for (int k = 0; k < 8; k++) {
      uint8_t mix = (crc ^ b) & 1;
      crc >>= 1;
      if (mix) crc ^= 0x8C;
      b >>= 1;
    }
  }
  // The config check rejects all-zero data, which would pass the CRC.
  if (crc != d[8] || (d[4] & 0x1F) != 0x1F) return false;
  int16_t raw = (int16_t)((d[1] << 8) | d[0]);
  if (raw == 0x0550) return false;  // 85 C = sensor just lost power
  c = raw / 16.0f;
  return c >= -30.0f && c <= 80.0f;
}
