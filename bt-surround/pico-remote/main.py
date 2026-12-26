# Pico remote for the Bluetooth surround box (MicroPython).
# Knob = master volume, short press = mute, hold 2 s = open phone pairing.
import time

import machine
from machine import Pin

import config

a = Pin(config.PIN_A, Pin.IN, Pin.PULL_UP)
b = Pin(config.PIN_B, Pin.IN, Pin.PULL_UP)
button = Pin(config.PIN_BUTTON, Pin.IN, Pin.PULL_UP)
try:
    led = Pin("LED", Pin.OUT)
except (TypeError, ValueError):
    led = Pin(25, Pin.OUT)

# Quadrature decoder: valid transitions give +1/-1, bounces give 0.
_TABLE = (0, -1, 1, 0, 1, 0, 0, -1, -1, 0, 0, 1, 0, 1, -1, 0)
_state = (a.value() << 1) | b.value()
_quarters = 0


def _on_turn(_pin):
    global _state, _quarters
    s = (a.value() << 1) | b.value()
    _quarters += _TABLE[(_state << 2) | s]
    _state = s


a.irq(_on_turn, Pin.IRQ_RISING | Pin.IRQ_FALLING)
b.irq(_on_turn, Pin.IRQ_RISING | Pin.IRQ_FALLING)


def blink(times, ms=80):
    for _ in range(times):
        led.on()
        time.sleep_ms(ms)
        led.off()
        time.sleep_ms(ms)


if config.MODE == "wifi":
    import network
    try:
        import requests
    except ImportError:
        import urequests as requests

    wlan = network.WLAN(network.STA_IF)

    def wifi_up():
        if wlan.isconnected():
            return True
        wlan.active(True)
        wlan.connect(config.WIFI_SSID, config.WIFI_PASSWORD)
        for _ in range(40):
            if wlan.isconnected():
                led.off()
                return True
            led.toggle()
            time.sleep_ms(250)
        led.off()
        return False

    def send(path, body):
        if not wifi_up():
            print("No Wi-Fi")
            blink(5)
            return
        try:
            try:
                r = requests.post(config.SURROUND_URL + path, json=body, timeout=3)
            except TypeError:          # older urequests has no timeout
                r = requests.post(config.SURROUND_URL + path, json=body)
            r.close()
        except Exception as e:
            print("Send failed:", e)
            blink(3)

    def volume(delta):
        send("/api/master", {"delta": delta})

    def mute():
        send("/api/master", {"toggle_mute": True})

    def pair():
        send("/api/pair_phone", {})

    wifi_up()
else:
    # USB mode: the box reads these lines from the Pico's USB serial port.
    def volume(delta):
        print("SURROUND vol %+.3f" % delta)

    def mute():
        print("SURROUND mute")

    def pair():
        print("SURROUND pair")


blink(2)
pending = 0
last_send = time.ticks_ms()
pressed_at = None
long_done = False

while True:
    now = time.ticks_ms()

    irq = machine.disable_irq()
    detents = int(_quarters / config.STEPS_PER_DETENT)
    _quarters -= detents * config.STEPS_PER_DETENT
    machine.enable_irq(irq)
    pending += -detents if config.REVERSE else detents

    # Send at most ~7 times a second so fast turns don't flood the box.
    if pending and time.ticks_diff(now, last_send) >= 150:
        volume(pending * config.VOLUME_STEP)
        pending = 0
        last_send = now

    down = button.value() == 0
    if down and pressed_at is None:
        pressed_at, long_done = now, False
    elif down and not long_done and time.ticks_diff(now, pressed_at) > 2000:
        long_done = True
        pair()
        blink(6, 150)
    elif not down and pressed_at is not None:
        if not long_done and time.ticks_diff(now, pressed_at) > 30:
            mute()
            blink(1)
        pressed_at = None

    time.sleep_ms(10)
