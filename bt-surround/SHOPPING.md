# Shopping list (cheapest build)

Prices checked December 2026; they change often. Search links are used for generic parts
because individual listings come and go. Pick any listing that matches the description.

Build: **Raspberry Pi Zero 2 W** + 5 dongles on a plain USB hub, all from one power bank.
Your existing **Pico** becomes the volume knob, plugged into the hub (USB mode).

| # | Part | Qty | Approx. | Where |
|---|---|---|---|---|
| 1 | Raspberry Pi Zero 2 W (no headers needed) | 1 | $17 | [PiShop](https://www.pishop.us/product/raspberry-pi-zero-2-w/). Don't pay Amazon reseller prices ($50+) |
| 2 | Micro-USB OTG adapter (micro-USB male → USB-A female) | 1 | $3 | [Adafruit](https://www.adafruit.com/product/1099) |
| 3 | 7-port USB 2.0 hub (a plain bus-powered one is fine) | 1 | $13 | [Amazon search](https://www.amazon.com/s?k=7+port+usb+2.0+hub) |
| 4 | USB Bluetooth 5.0 dongle, **RTL8761B chip** | 5 | $3–4 each | [AliExpress](https://www.aliexpress.us/item/3256803541272518.html) (2–4 weeks shipping) |
| 5 | microSD card, 32 GB | 1 | $7 | [Amazon search](https://www.amazon.com/s?k=sandisk+32gb+microsd) |
| 6 | Micro-USB cable (power bank → Pi) | 1 | $4 | [Amazon search](https://www.amazon.com/s?k=short+micro+usb+cable), or use one you have |
| 7 | 20,000 mAh power bank with a 2.4 A USB-A port | 1 | $20 | [Walmart](https://www.walmart.com/c/kp/20000mAh-power-banks), or use one you have |
| 8 | KY-040 rotary encoder (for the Pico knob) | 1 | $6 | [Amazon search](https://www.amazon.com/s?k=ky-040+rotary+encoder) |
| 9 | Female-to-female jumper wires | 1 pack | $5 | [Amazon search](https://www.amazon.com/s?k=female+to+female+jumper+wires) (only if your Pico has header pins) |

**Total: about $90**, or about **$70** if you already have a power bank and cables.

## Options

- **Faster or more reliable dongles:** TP-Link UB500 (same RTL8761B chip, about $12 each,
  in most US stores). Five of them is about $60 instead of $15–20, but they arrive in days.
  Avoid "CSR 4.0" dongles.
- **Pico without header pins:** solder pins on, or solder the 5 encoder wires straight to the
  Pico's pads.
- **Pico W instead of a plain Pico:** it can also work as a wireless remote over the box's
  own Wi-Fi (MODE = "wifi" in `pico-remote/config.py`). A plain Pico uses USB mode,
  plugged into the hub.

## Why no powered hub

Five Bluetooth dongles plus the Pico draw well under 1 A. With the whole box
(Pi Zero 2 W included) at roughly 1 A, a single 2.4 A power bank port covers it, so a plain hub
plugged into the Pi works. Expect roughly 18–22 hours on a 20,000 mAh bank.
