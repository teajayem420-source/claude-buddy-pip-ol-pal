# Pip-Landmark

A small outdoor property guard that also switches a WiFi extender on and off. It watches for motion, sends alerts to your phone, and drops to Bluetooth only when its battery runs low.

There are two versions of the guard code that do the same main job:

| Folder | Board | Language |
|---|---|---|
| `pico-w` | Raspberry Pi Pico W | MicroPython |
| `Pip_Landmark_Uno` | Arduino Uno **R4 WiFi** (not a classic Uno) | Arduino C++ |

`extender/Pip_Extender` goes on a third board, a classic ESP32, which carries the WiFi for either version.

**Status: experimental.** Nothing here has been run on real hardware yet. The Pico W and extender code has been tested in simulations, and the extender sketch builds for a classic ESP32 (esp32 board package 4.0.0). The Uno sketch has not been compiled yet.

## What it does

| Battery | Motion guard | WiFi extender | Alerts |
|---|---|---|---|
| 60% and up | On | On | Phone, over WiFi |
| 50-60% | On | Stays as it was | Stays as it was |
| Below 50% | On | Off | Bluetooth only |

An INA219 current sensor lights an LED when the solar panel is producing more than 20 mA. A button forces Bluetooth-only mode on or off.

## The WiFi extender

Each Pip-Landmark has its own ESP32, which the guard board switches on and off through a load switch. Put `Pip_Extender.ino` on all of them, with the same settings and a different `EXTENDER_NUMBER` on each.

Together they offer **one network name and password** and arrange themselves:

- Each extender joins your home WiFi if it hears it well, or the strongest other Pip-Landmark if it doesn't. A line of up to four can carry the WiFi outward.
- If one goes below 50% battery, it switches off and the others look for another way around it. That takes a minute or two, and only works if another extender or the router is in range.
- An extender with no way home stops sharing, so phones don't get stuck on it.
- After everything powers up, a line takes about a minute to join up.

**What to expect**

- It is built for reach, not speed. An ESP32 has one 2.4 GHz radio, so each extender in a line roughly halves the speed.
- Phones choose when to move between extenders. Calls and downloads can drop for a few seconds when they do.
- Devices on the outdoor network can use the internet and reach your home network, but home devices can't start a connection to them.
- Up to 8 devices can join each extender, counting other extenders.
- For the longest reach, use ESP32 boards with an outside antenna (such as the ESP32-WROOM-32U), mount them high, and keep each one in clear view of the next.

## The shared 20-minute schedule on soil power

This part is for the Pico W only. On soil power, every Pip-Landmark wakes at the same moment, at 0, 20 and 40 minutes past the hour. Each one sends a Bluetooth burst for about 3 seconds, then switches fully off.

**The soil pots can't run the WiFi extender.** By estimate, six pots make 0.6 to 3 mW. Twenty minutes of extender would use at least 50 times what they make in a 40-minute on/off cycle. So the extenders run on solar, where they stay on together all the time instead of cycling. If your pots can't keep up with 20 minutes, set `WAKE_MINUTES` to 60 on every board.

A DS3231 clock keeps the time, using its own coin cell while the Pico W is off:

| Extra part, one per soil-powered Pico W | Connects to |
|---|---|
| DS3231 clock board with a coin cell | 3V3, GND, GP4 (SDA), GP5 (SCL) |
| P-channel logic-level MOSFET | Source to the soil 3.3 V output, drain to the switch's soil side |
| 1 megohm resistor | From the MOSFET gate to its source |
| Wire | From the clock's INT/SQW pin to the MOSFET gate |

- The clock board must **not** have its own pull-up resistor on INT/SQW, because that would hold the power on. Many cheap boards have one.
- Many cheap boards also try to charge the coin cell. Don't use a normal CR2032 in one that does.
- **Set the clock first.** Run the Pico W once on USB with your WiFi settings and a battery above 60%, until it prints "Clock set". It then corrects itself from the internet every day it has WiFi.
- **How closely they match:** within about a second or two after being set. The DS3231 is rated to drift up to 2 parts per million (3.5 in frost), or about 5 to 9 seconds a month. After six months on soil without WiFi, two boards could be up to about 2 minutes apart.

## Pins

| Part | Pico W | Uno R4 WiFi |
|---|---|---|
| INA219 SDA / SCL | GP4 / GP5 | SDA / SCL |
| DS3231 clock SDA / SCL (soil power only) | GP4 / GP5 | not used |
| Solar LED, with 330 ohm resistor | GP12 | D5 |
| Motion sensor (PIR) | GP16 (3.3 V max) | D2 |
| Mode button, other side to ground | GP14 | D3 |
| ESP32 load switch | GP13 | D4 |
| Battery, through a 100k / 100k divider | GP27 | A0 |
| Soil moisture sensor | GP26 | A1 |

Solar wiring: panel + → switch → INA219 VIN+ → VIN- → charger +.

## Setting it up

1. Fill in the settings at the top of the file: your WiFi name, your WiFi password, and a long, random alert topic.
2. Subscribe to the same topic in the [ntfy](https://ntfy.sh) app. Anyone who knows the topic can read the alerts.
3. **Pico W:** install MicroPython and its `requests` package, then copy `main.py` to the board.
4. **Uno R4 WiFi:** install the Arduino UNO R4 Boards package and the ArduinoBLE and Adafruit INA219 libraries, then upload the sketch.
5. **Extender ESP32:** install the esp32 by Espressif boards package, fill in the settings, choose ESP32 Dev Module, and upload.
6. Start on USB with just the motion sensor and LED before adding batteries or solar.

**Never upload your filled-in copies.** They hold your WiFi password and alert topic.

## Known problems

- **Pico W motion detection stops after about 6 days of non-stop running.** The board's millisecond counter wraps around, so the warm-up check starts ignoring motion for about 6 days at a time. Restarting the board clears it for another 6 days. Not fixed yet.
- Guarding needs solar power. On soil power, the Pico W is off between short Bluetooth bursts and will miss motion.
- The battery percentage is an estimate for a 3.7 V lithium-ion cell. Other battery types will read wrong.

## Safety

Use a protected lithium-ion pack with a matching charger, fit a fuse on the battery's + wire, keep the electronics in a weatherproof box, and don't charge below 0°C.

## Other Pip projects

- [Pip speaker](https://github.com/teajayem420-source/pip-speaker): small ESP32 boards in your speakers that estimate where nearby Bluetooth gadgets are.
- [Pip](https://github.com/teajayem420-source/claude-buddy-pip-ol-pal): the Pip buddy himself.

Each project works on its own.

## License

Pip-Landmark is licensed under [Creative Commons Attribution 4.0 International](https://creativecommons.org/licenses/by/4.0/) (CC BY 4.0). You can share and change it, including commercially, as long as you credit "Pip-Landmark", link back to this project and say what you changed. See `LICENSE`.

The libraries and firmware mentioned above are not part of this repository and keep their own licenses.
