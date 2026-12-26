# Thermostat with 1, 2 or 3 zones (ESP32-S3 Mini)

Controls a wood stove, and optionally a 1-stage heat pump and a fan, from a web page at
`http://thermostat.local/`, with one 4-channel relay board. Closed circuit = heat. Open
circuit = no heat call.

## Status: not ready to connect to real equipment

| Part | Status |
|------|--------|
| Boots, joins home Wi-Fi, sign-in page | Checked on the board |
| User accounts, log out, several people at once | Sign-in page checked on the board |
| Temperature knob on GPIO 3 | Checked on the board: clockwise is warmer |
| 1.54" ST7789 colour screen | Checked on the board: wiring and picture. The newer sky, weather and holiday scenes are installed but not checked one by one |
| Firmware update over Wi-Fi | Checked on the board |
| Relay K1 (wood stove) | Switches on the board. Not tested with a real stove |
| Relays K2 to K4, fan zone, emergency shutdown | Written, not yet tested on the board |
| Control rules | Simulated on a PC only (before the fan zone) |
| Web page buttons and settings | Tested against a stand-in only |
| Temperature graphs and hysteresis helper | Tested with made-up data only |
| Wood and cost graphs | **Open problem:** reported as not counting while the stove calls. Cause not found yet |
| Wired DS18B20 sensor, fan | **Not tested on hardware** |
| Pip friend | Refuses requests without a key. Not tested with the real Pip app |
| BME680 | Checked on the board: temperature, humidity, pressure, gas |
| Wireless sensors | Builds. **Not tested with a real sensor** |
| Heat pump | Disabled in the code |
| Fan (zone 3) | Enabled, starts in Off |

## Safety

- A wood stove can overheat. Fit an **automatic high-limit switch** in series with its
  circuit. Software cannot open a stuck relay, and a manual air switch is not a limit.
- Keep working smoke and carbon monoxide alarms. Pip is not an alarm.
- **Never connect 24 V, or anything but 3.3 V signals, to an ESP32 pin.**
- The 24 V on the stove and heat pump is unconfirmed. Read the labels. If you find
  120/240 V, stop and use an electrician.
- Keep the stove's and heat pump's 24 V circuits separate from each other.
- Remove the old stove thermostat or put it in series. Never in parallel.
- The heat pump's defrost and safety controls stay on its own board. W, AUX and E
  (backup heat) are not controlled.

## Zones and sensors

Set `ZONE_COUNT` at the top of the sketch, then rebuild:

| ZONE_COUNT | Zones |
|------------|-------|
| 1 | Wood stove |
| 2 | Wood stove and heat pump |
| 3 (default) | Wood stove, heat pump and fan |

**One sensor is enough: a BME680 or the wired DS18B20.** There is one wired sensor
input (GPIO 2), the BME680, and up to 4 wireless sensors.
Choose None, Wired, BME680 or W1 to W4 (wireless, see below) for each zone on the page.
Every zone starts on BME680, set by `DEFAULT_SENSOR`. A choice saved earlier is kept (a
zone that was on wired sensor 2 or 3, which no longer exist, goes back to BME680). A zone
set to None, or whose sensor fails, will not heat or cool. There is no automatic switch
to another sensor.

### The fan (zone 3)

Zone 3 is a fan on relay K4, for example one that moves the stove's heat around the
house. Its modes:

| Mode | The fan runs |
|------|--------------|
| Off | Never |
| Auto | While its sensor reads above **Auto: run above** (with the hysteresis) |
| On | All the time |
| With stove | While the wood stove calls for heat, and for **keep running after** (5 min at first) once it stops |

The stove and heat pump have no fan settings of their own: the fan is its own zone.

If the stove and heat pump share a sensor, the heat pump's warmth counts for both. It can
hide a fire that has died down, and can clear Emergency Shutdown, so the stove may call
for air again. Give the stove its own sensor if you use both.

## Parts list

Quantities are the most each version can use. Sensors: one is the minimum for any version.

| Part | 1 zone | 2 zones | 3 zones | Notes |
|------|--------|---------|---------|-------|
| ESP32-S3 Mini, 4 MB flash | 1 | 1 | 1 | Have it. Solder a header or wires |
| BME680 module, 3.3 V I2C | 0 or 1 | 0 or 1 | 0 or 1 | Replaces or adds to the DS18B20 |
| 1.54" ST7789 IPS colour screen, 240x240, SPI | 0 or 1 | 0 or 1 | 0 or 1 | Optional screen |
| Linear potentiometer (B10K to B100K) and knob | 0 or 1 | 0 or 1 | 0 or 1 | Optional temperature knob |
| DS18B20 temperature sensor | 0 or 1 | 0 or 1 | 0 or 1 | Not needed with a BME680. Waterproof type with a cable is easiest |
| Resistor, 4.7 k ohm | 0 or 1 | 0 or 1 | 0 or 1 | For the DS18B20, data wire to 3.3 V |
| 4-channel relay board | 1 | 1 | 1 | K1 to K4. See below |
| Resistor, 10 k ohm | 4 | 4 | 4 | Each relay input to GND (high trigger) or 3.3 V (low trigger), keeps it off during startup |
| 5 V supply, 2 A | 1 | 1 | 1 | Powers the ESP32 and relay module |
| Stove high-limit switch | 1 | 1 | 1 | **Required.** Opens when hot, manual reset. Ask the stove maker |
| Fuse and holder | 1 | 2 | 3 | One per 24 V circuit, sized by its label or a technician |
| Thermostat wire, 18 AWG | as needed | as needed | as needed | For the 24 V side |
| Sensor wire, 3-conductor | as needed | as needed | as needed | Keep away from mains and motor wiring |
| Enclosure | 1 | 1 | 1 | Ventilated, away from the stove heat |
| Multimeter | 1 | 1 | 1 | For the relay tests |
| USB-C data cable | 1 | 1 | 1 | Have it. For flashing |

Fans on 120/240 V also need an enclosed contactor rated for the motor, fitted by an
electrician.

### Choosing the relays

- **3.3 V trigger** stated, and **high-level trigger** or an H/L jumper set to H
- Mechanical, with COM / NO / NC terminals
- Contacts rated at least 30 V AC/DC, 2 A, and above the circuit's real current
- Not solid-state: many leak or fail closed
- Powered from the 5 V supply, never from the ESP32's 3.3 V pin

Many 5 V modules do not switch reliably from 3.3 V, or are active-low. If yours is
active-low, set `ACTIVE_HIGH` to `false` in the sketch, rebuild, and fit the 10 k
resistors to 3.3 V instead of GND.

### The 4-channel relay board

| Relay | Input | GPIO | Job |
|-------|-------|------|-----|
| K1 | IN1 | 4 | Wood stove: heat call |
| K2 | IN2 | 8 | Heat pump: Y (heat or cool call) |
| K3 | IN3 | 9 | Heat pump: O or B (reversing valve) |
| K4 | IN4 | 10 | Fan (zone 3) |

- VCC to the 5 V supply, GND to the ESP32's GND. Relays draw roughly 70 to 80 mA each.
- Use COM and NO, not NC. The contact ratings above still apply.
- The heat pump has no G (fan) relay: most air handlers run their fan whenever Y is on.
  Check yours does before enabling the heat pump. Fan-only running is the fan zone's job.
- The stove's and heat pump's 24 V share one board here. Keep their wires apart and
  never join the two circuits.

**Check the trigger type.** Many common blue boards are low-level trigger and made for
5 V. With those, `ACTIVE_HIGH` must be `false`, the 10 k resistors go to 3.3 V, and
3.3 V may not switch them off reliably, **which could leave the stove calling for heat**.
The code is set for high-level trigger. Test with a multimeter before connecting the stove.

## Wiring

Work with all power off. Match the numbers printed on your board.

| What | GPIO |
|------|------|
| Relays K1 to K4 (IN1 to IN4) | 4, 8, 9, 10 |
| Wired DS18B20 data | 2 |
| Knob (potentiometer wiper) | 3 |
| BME680 SDA, SCL | 12, 13 (either way round) |
| Screen: SCL, SDA, DC, RES, BLK | 5, 7, 6, 1, 11 (CS to GND) |
| Free | 14, 15, 16, 17, 18 |
| Not used | TX and RX (GPIO 43, 44): leave unconnected |

In pin order: 1 screen RES, 2 DS18B20, 3 knob, 4 K1, 5 screen SCL, 6 screen DC,
7 screen SDA, 8 K2, 9 K3, 10 K4, 11 screen BLK, 12 and 13 BME680.

- **Sensor:** red to 3.3 V, black to GND, data to GPIO 2, 4.7 k from data to 3.3 V.
  Any zone can use it. Colors vary, so check the seller's listing.
- **Relay board:** IN1 to IN4 to the pins above, GND to ESP32 GND, power from 5 V.
- **Stove:** 24 V circuit -> fuse -> high-limit switch -> K1 COM, K1 NO -> stove.
- Use **NO**, not NC, so a dead board means no heat.
- **Heat pump, once confirmed:** R to the COM of K2 and K3. K2 NO to Y, K3 NO to O/B.
  On some brands B is the common wire: connecting it as a valve can short the supply.
- **Fan:** K4 switches the fan's low-voltage control. A 120/240 V fan needs a contactor
  fitted by an electrician: never put mains on the relay board.
- Do not connect the 5 V supply and USB together unless your board allows it.

### BME680

| BME680 pin | Connect to |
|------------|------------|
| VCC / VIN / 3V3 | 3.3 V (not 5 V) |
| GND | GND |
| SDA / SDI | GPIO 12 (or 13: the two are swapped automatically if needed) |
| SCL / SCK | GPIO 13 (or 12) |
| CS, if present | 3.3 V (selects I2C) |
| SDO / ADDR, if present | GND = 0x76, 3.3 V = 0x77. Both are found automatically |

- **Air quality (IAQ)** is worked out from the gas reading and humidity, on the usual
  0 to 500 scale (0-50 excellent, 51-100 good, 101-150 lightly polluted, up to 351+
  extremely polluted). It is an open estimate, not Bosch's BSEC IAQ, so watch how it
  changes rather than comparing it with other devices. The first score takes about
  35 minutes. It learns from the cleanest air it sees, so air the room out once.
  What it has learned is saved every hour, so after a restart the wait is about 10 minutes.
- Most modules have their own I2C pull-up resistors. A bare one needs 4.7 k from SDA and
  from SCL to 3.3 V.
- Keep its cable short, about 1 m or less. I2C is not made for long runs. For a sensor far
  from the board, use a DS18B20.
- Mount it in open room air, away from the ESP32, router, relays and stove. They all warm
  the reading. Use **Sensor correction** for a small steady error.
- The page shows temperature, humidity, pressure (at your altitude, not sea level) and gas
  resistance. Only temperature controls heating. Gas is measured once a minute, so its
  heater barely warms the sensor. It is a raw value, not an air quality score.
- **It is not a smoke or carbon monoxide alarm.**
- A BME688 shows everything except gas.

## Wireless sensors

Up to 4, called W1 to W4. Mix them with wired sensors in any way.

1. Set the sensor up (below) and put it within range.
2. On the thermostat page, open **Wireless sensors > Sensors heard nearby**.
3. Next to your sensor, choose **Use as W1** (or W2 to W4).
4. In the zone, set **Sensor** to that slot.

To keep the chip cool, the thermostat only listens for new sensors for 10 minutes after
it starts, or after a slot is changed or cleared. If yours isn't listed, restart the
thermostat (or press **Clear** on an empty slot) and wait a few minutes. While any slot is
in use it listens all the time, which runs the chip warmer.

A zone **stops heating if its wireless sensor has not reported for 15 minutes**, or if
its slot is empty. Readings are not secured: someone nearby with the right tools could
send false ones. That is one more reason the stove needs its high-limit switch.

Listening for sensor nodes keeps the thermostat's Wi-Fi from power saving, so its chip
runs warmer. In one test, power saving off ran about 20 C hotter. Keep a BME680 away from
the thermostat board. Bluetooth needs **Tools > Partition Scheme > Huge APP**. To leave
Bluetooth out, set `WIRELESS_BLE` to `0`.

### Option 1: Bluetooth thermometers (best for battery and charging)

For example the Xiaomi LYWSD03MMC. It needs free open firmware: **pvvx** (or ATC1441),
flashed from a phone or PC browser with the pvvx "TelinkMiFlasher" page. Choose the
**BTHome v2** (not encrypted), **pvvx** or **ATC1441** format there. Expect months on one
CR2032 coin cell, no charging.

### Option 2: Spare ESP32 boards as sensor nodes

Sketch: `esp32-sensor-node`. Settings are in `node_config.h`:

- `THERMOSTAT_MAC`: copy it from the thermostat page ("Sensor nodes need this address").
- `SLEEP_MINUTES`: 5 by default. Longer lasts longer.
- `DS18B20_PIN`, `BME_SDA_PIN`, `BME_SCL_PIN`: fit one or both, same wiring as above.
- `BATTERY_PIN`: optional. Two 1 M resistors from battery + to GND, middle to the pin,
  100 nF from the pin to GND.
- `DEBUG`: `true` prints to USB while testing. Set `false` for battery use.

It wakes, measures, sends one message, and deep sleeps. If the thermostat does not answer
3 times, it sends only every 20 minutes until it does.

**Why ESP32 boards go flat fast, and what to do:**

- Most development boards keep a power LED, an RGB LED and a USB chip running in deep
  sleep. That can be **more than 1 mA**, which empties a battery in weeks. Measure your
  board's sleep current with a multimeter in series (mA range). Remove or cut the power
  LED if you can.
- The board's 5 V input goes through a regulator, which wastes power at battery voltages.
- **Avoid charging altogether:** power the **3.3 V pin directly** from **2 AA lithium
  cells** (about 3.0 to 3.6 V), or one **LiFePO4** cell (3.2 V, use a LiFePO4 charger).
  **Never** put a normal Li-ion or LiPo cell (4.2 V) on the 3.3 V pin, and **never connect
  USB at the same time** as a battery on the 3.3 V pin.
- A DS18B20 is better than a BME680 inside a node box: the BME680 reads warm if the board
  is close.

## Build the 2-zone hardware with the earlier flash

**The pins changed on Dec 11** to match the wiring: K1 is still GPIO 4, K2 to K4 are now
GPIO 8, 9 and 10, the screen is on 1, 5, 6, 7 and 11, and the wired DS18B20 is on GPIO 2. Serial Monitor says
`3 zone version` at startup. **Bench only: connect nothing to the stove or heat pump.**

With this program:

- **Stove:** works with the BME680, the wired DS18B20 on GPIO 2, or a wireless sensor.
- **Heat pump:** disabled, so K2 and K3 stay off until its wiring is confirmed.
- **Fan:** starts in Off, so K4 stays off until you choose a mode.

You need a sensor, the 4-channel relay board, a 10 k resistor per relay input, and a
5 V supply.

Build order:

1. Unplug everything. Solder the header or wires.
2. Add the sensor and power up by USB only. The stove should show room temperature, and
   rise when you hold the sensor.
3. Unplug. Add the relay module and its 5 V supply, and join the grounds. Do not power
   the board from USB and 5 V together unless your board allows it.
4. With a multimeter on COM and NO, check that every relay is open when unpowered, during
   startup and in Off.
5. Set the stove to Heat with a target above the reading. It closes after up to 5
   minutes, and opens at once in Off.
6. Unplug the sensor while it is closed. It opens within a few seconds.

**Stop if a relay is closed during startup or in Off.** It is probably active-low: see
"Choosing the relays". Do not connect the stove until all six steps pass, 24 V is
confirmed and the high-limit switch is fitted.

## Install

1. In Arduino, install "esp32 by Espressif Systems". Built with 4.0.0.
2. Open `esp32-thermostat-3zone.ino`. Board: **ESP32S3 Dev Module**,
   **USB CDC On Boot: Enabled**, 4 MB flash, Partition Scheme: **Minimal SPIFFS (1.9MB
   APP with OTA)**.
3. Upload. If it is not found, hold BOOT while plugging in USB.
4. Open Serial Monitor at 115200 and press reset. Note the `Setup network password`.

No extra libraries are needed. Ready-made firmware is not included, so build it first
(**Sketch > Export Compiled Binary**). To flash without compiling: bootloader `0x0`, partitions
`0x8000`, boot_app0 `0xe000`, main program `0x10000`. The first flash with the Minimal
SPIFFS layout must be by USB with all four files; settings and users are kept.

### Updating over Wi-Fi

After that first USB flash, admins can update without a cable: **Update firmware** on
the page, choose the main program file (`esp32-thermostat-3zone.ino.bin`), and press
**Install and restart**. It goes into a spare slot while the thermostat keeps running,
and only switches over once the whole file has arrived and checks out, so a dropped
upload changes nothing. Every relay switches off for the few seconds of the restart.

## Wi-Fi and the web page

1. Join the `ESP32-Thermostat` hotspot using the `Setup network password`.
2. Open `http://192.168.4.1` and sign in as an admin (see Users below).
3. Open **Wi-Fi setup**, enter your home Wi-Fi (2.4 GHz only), save.
4. Back on home Wi-Fi, open `http://thermostat.local/`. If it does not open, use the
   number address from Serial Monitor, and reserve it in your router.

"Reason 15" in Serial Monitor usually means the wrong Wi-Fi password. The page uses
plain HTTP: keep it on your home network and do not port-forward it. The Wi-Fi
password is stored on the board unencrypted. User passwords are stored hashed.

### Users

Everyone signs in with their own name. Several people can use the page at once, and
**Log out** is at the top right.

| User | Starts as | Can do |
|------|-----------|--------|
| Dad, Mom | Admin | Everything, including Wi-Fi, wireless sensors, Pip and users |
| Kid1, Kid2 | Normal | Temperatures, modes, fans and sensors |

- **First sign-in:** nobody has a password at first. Type your name, leave the password
  empty, and you are asked to choose one (8 characters or more) before anything else.
  Until someone has done this, anyone on your Wi-Fi could sign in as them, so do it soon.
- **Admins** (under **Users**) can add people (up to 8), remove them, make them admin
  or normal, or **Reset password**, which makes that person choose a new one.
- **My password** changes your own and signs you out on your other devices.
- Signed-in devices stay signed in for 30 days of not being used. A restart of the
  thermostat signs everyone out.
- 5 wrong passwords in a row block signing in for a minute.
- **Locked out?** Connect USB, open Serial Monitor at 115200, type `reset logins` and
  press Enter. Dad, Mom, Kid1 and Kid2 come back, all without passwords.

## Screen

A 1.54" ST7789 IPS colour screen (240 x 240, SPI). No library is needed.

| Screen pin | ESP32-S3 |
|------------|----------|
| VCC | 3V3 |
| GND | GND |
| SCL | GPIO 5 |
| SDA | GPIO 7 |
| RES | GPIO 1 |
| DC | GPIO 6 |
| CS | GND (the screen is always selected; screens without a CS pin work too) |
| BLK | GPIO 11 |

(The screen's SCL and SDA are SPI clock and data, not I2C: they do not go to the BME680.)

What it shows:

The screen shows four pages, **42 seconds each in turn**: Pip, the room air, the watering
timer's air and light, and the watering timer's soil. Turning the knob shows the knob page straight away.

- **Pip's page**: the same Pip as the Home hub's (`home-hub\web\pip.js`), but always in
  desktop Pip's **Zip** colour (lemon gold). While a zone is **heating**, or on a family
  **birthday**, he powers up into a **Super Saiyan**: the red Goku Day headband and a big
  flickering energy aura, with flames licking up over his head. When everything is comfy he
  is plain Zip Pip. Real holidays (Christmas and so on) bring their own outfit instead. In a
  storm he turns grey.
  pixel-art Pip in a wide sky with five snowy mountains, a speech bubble, and every zone
  below. Pip says something new every 6 seconds, in the hub's words (a green mark shows
  which zone). Trouble stays on screen until it clears.
  - Pip dances while desktop Pip dances to Spotify, exactly like the hub's Pip: a stage with
    spotlights, an equaliser each side, headphones and music notes, about 6 frames a second.
    Desktop Pip tells the thermostat when it collects its news, so in desktop Pip tick
    **Share Pip's mood** for the thermostat (Friends). He stops a minute after the music
    does, and trouble (the storm) always comes first.
  - Otherwise his sky follows the house. Heating: sunny, happy eyes and rosy cheeks ("Wood stove is heating to 23.0°").
    Cooling: snowing. Comfy: a calm smile ("... is comfy at 21.5°"). All zones off: night,
    sleepy ("All the heating is off"). Sensor problem: a puzzled "?". Emergency or a very
    hot stove sensor: storm, grey Pip and lightning.
  - Calm skies show the real weather outside when it is known, otherwise day, or night
    from 9 pm to 6 am. The forecast is one of the things Pip says.
  - Weather: Open-Meteo, free and with no key, checked every 30 minutes. The town is
    found once from the internet address (ip-api.com).
  - Holidays: the same outfits as Pip's watch and the hub, from `festive.h` (made by
    `buddy\make-watch-festive.ps1` from `pip-festive.json`; copy it here after changes).
  - Birthdays: on someone's birthday Pip wears his Goku Day look (red headband, golden
    aura) and says "Happy birthday, Kid2! Power up!" first. Everyone sets their own
    under **My birthday**; admins can set anyone's under **Users**. `family.h` (not in
    the zip) gives the family their birthdays the first time.
  - Watering timer: Pip passes on its news, by the hub's rules (drinking: rain, thirsty:
    puzzled, safety stop: storm). Turn on sharing with Pip on the watering timer's page,
    then on the thermostat open **Pip friend** and enter its address (`watering.local`)
    and key. It asks once a minute, read only, home network only.
  - Unlike the hub, it does not copy desktop Pip's colour, outfit or background.
  - The address is in small print at the top.
- **Room air**: the BME680's temperature (coloured blue to red),
  humidity, pressure and air quality (green, yellow, orange or red). Skipped if the BME680
  isn't found.
- **Timer air**: the watering timer's BME680 temperature (big), humidity and pressure, its
  light (lux) and UV, gas, and whether its fan, heater and lights are on.
- **Timer soil**: the watering timer's news (blue watering, orange thirsty, red safety stop),
  then each zone's soil moisture with a bar (blue while drinking, orange when thirsty).
- To link the timer: on the thermostat's page open **Pip friend**, enter its address
  (`watering.local`), its **Pip key** (for the news) and its **widget key** (for the readings:
  **Show widget key** on the timer's page). Both keys only read; it asks once a minute.
- **Knob page** whenever the knob is turned, for 5 seconds: the new target, a colour bar
  from 10 C (blue) to 30 C (red), and which zones follow the knob.

Brightness is `TFT_BRIGHT` in the sketch (0 to 255). It is woken and set up again each
minute, so a screen plugged in later comes on within a minute. If the picture is upside
down or mirrored, mount the screen the other way up.

## Enclosure

`enclosure/thermostat-enclosure.scad` is a 3D-printable wall case, 132 x 118 x 38 mm, in
two parts: a base that screws to the wall and a front lid.

- **Front:** a bevelled window for the screen, the knob, and air slots for the sensor.
- **Inside:** the ESP32 in a cradle (USB-C out the left side), the relay board on
  standoffs (screw terminals facing down), and the BME680 in its own walled-off, vented
  pocket so the board's heat doesn't reach it. Warm air leaves through slots in the top.
- **Wires:** a slot in the bottom for wires along the wall, or a hole in the back over a
  wall box.
- **Fixing:** two keyholes for the wall, 4 x M3 x 35 screws from the back hold the lid,
  M3 screws for the relay board, M2 screws for the screen. The pot nuts onto the lid.
- **Less plastic:** the back plate is a grid of 12 mm openings with 3 mm ribs, solid only
  around the keyholes, screws, relay standoffs, ESP32 cradle, sensor pocket and labels.
  The battery sleeve's back (inside the wall) is the same. Set `lightBack = false` for
  solid backs.

To print: install OpenSCAD (free), open the file, **measure your parts and change the
numbers under "Parts"**, set `part = "base"`, press F6 and export an STL, then the same
for `"lid"`. PETG near a stove (PLA softens above about 50 C), 0.2 mm layers, no
supports: the base prints back down, the lid face down. Print a test of the lid first
to check that the screen and knob line up.

### Battery dock

A sleeve (`part = "dock"` and `"docklid"`) that sits in a hole in the wall, right under
the thermostat. The 77 x 66 x 149 mm power bank stands in it, USB end up, with its 77 mm
face (light and battery meter) facing the room.

- **In the wall:** cut a **96 x 202 mm** hole in the drywall, centred under the
  thermostat, between two studs. The sleeve goes about 41 mm into the wall (a 2x4 wall
  has about 89 mm). A flat rim, 124 x 230 mm, sits on the wall and takes four 4 mm
  countersunk screws into wall anchors.
- **Flush front:** the front stands 38 mm out of the wall, the same as the thermostat,
  so the two fronts line up.
- **Window:** a bevelled 73 x 66 mm window in the lid over the top of the bank's face, so
  the light and meter (10 mm down from the top) show. It is a little narrower than the
  bank, so the lid holds the bank in.
- **Cable:** 35 mm of room above the bank for the USB plug to bend. The cable goes out a
  30 x 24 mm hole in the sleeve's back and up inside the wall into the hole in the
  thermostat's back, so no cable shows.
- **Lid:** its 5 mm lip drops in and is held by two M2 x 8 screws, one in each side.
- **Air:** slots in both sides of the part that stands out of the wall.

Print the sleeve back down with supports under the rim only; the lid face down.

The dock is sized for a 77 mm wide bank (you measured 72 once and 77 once). If it is
72, set `bankW = 72` for a snug fit.

Keep the bank away from the stove's heat. A lithium bank charging inside a wall should
be easy to reach and check: if it ever gets hot or swells, take it out.

### Labels

Every part has engraved labels (set `labels = false` to leave them off):

- **Thermostat front:** the knob scale (10, 20 halfway, 30), TEMP, and AIR by the sensor slots.
- **Thermostat inside:** ESP32 / < USB, RELAY BOARD / TERMINALS DOWN, WIRES at the back
  slot, BME680 in its pocket.
- **Thermostat back:** THERMOSTAT and TOP.
- **Dock lid:** POWER under the window.
- **Dock inside:** POWER BANK, USB UP, KEEP AWAY FROM STOVE HEAT.
- **Dock back (in the wall):** BATTERY DOCK and TOP.

To make them stand out, wipe paint into them and wipe the face clean. On the lids and
backs (they print face down) you can instead change filament colour at 0.6 mm: the new
colour shows through the letters.

## Temperature knob

A potentiometer sets the target temperature by hand: fully one way is 10 C, the middle
is 20 C, fully the other way is 30 C, in 0.5 C steps.

- **Which zones:** each zone on the page has **Knob: Off / On**. Every zone set to On
  follows the knob, so one knob can set several zones. It starts on the wood stove only.
  Switching a zone to On gives it the knob's setting straight away.
- A heat pump in **Cool** mode takes the knob as its cool target (16 C at least).
- Turning the knob or changing the target on the page both work; whichever was done last
  wins.

| Potentiometer | ESP32-S3 |
|---------------|----------|
| One outer leg | 3V3 |
| Middle leg (wiper) | GPIO 3 |
| Other outer leg | GND |

- Use a **linear** pot (marked **B**, for example B10K), 10 k to 100 k.
- Clockwise is warmer. If yours goes the wrong way, change `KNOB_REVERSED` at the top of
  the knob section in the sketch, or swap the two outer legs. Do one, not both.
- No knob fitted? Set `KNOB_PIN` to `-1` in the sketch, because a loose pin reads random
  values. GPIO 3 is used because it is the only free analog pin that works with Wi-Fi on.

## Settings

| Setting | Default | Range |
|---------|---------|-------|
| Heat to: stove | 20 C | 5 to 35 C |
| Heat to: heat pump | 20 C | 10 to 30 C, separate from the stove |
| Cool to: heat pump only | 24 C | 16 to 32 C |
| Fan: Auto, run above | 24 C | 5 to 40 C |
| Fan: With stove, keep running after | 300 s | 0 to 1800 s |
| Hysteresis | 1.0 C | 0.5 to 2.5 C (stove: also limited by the drop) |
| Sensor correction | 0 C | -5 to 5 C |
| Emergency shutdown (stove) | On | On or Off |
| Shut down after a drop of (stove) | 1.42 C | 0.5 to 5 C, at least half the hysteresis + 0.25 |
| Once held at temperature for (stove) | 4 h | 0.5 to 24 h |

On the page the stove's **Emergency shutdown** group holds, in order: the On/Off switch,
the temperature drop, the hours, and Reset when it has shut down.

## How it behaves

- Heat starts half the hysteresis below the target and stops half above it.
- At least 5 minutes off between runs, also after a power loss. At least 3 minutes on,
  except for Off, a fault, 45 C or Emergency Shutdown, which open the circuit at once.
- **Emergency Shutdown (stove):** after the set hours at temperature, a drop of the set
  amount opens the circuit. It stays open until the target is reached again, you lower
  the target to the current temperature, or you press reset. It survives a power loss.
  Adding wood lets the temperature rise so it can clear. Switching it **Off** clears a
  shutdown and stops it from happening: only do that while you are watching the stove.
- **Fan (zone 3):** On, Off and With stove act at once. Auto keeps the 3-minute on and
  5-minute off minimums.
- **Heat pump:** changing between heat and cool stops the compressor and waits 5 minutes
  before the valve moves.
- A missing or bad sensor opens that zone's circuit.
- Zones are independent: the heat pump does not back up the stove.

## Temperatures and hysteresis

On the web page, below the run-time graphs. A reading every 2 minutes for the last
24 hours (kept in memory, so a restart or update starts it again). Choose 2, 6 or 24 hours.

- **A graph for each zone:** the temperature, the target (dashed), the hysteresis band
  (shaded) and, underneath, when it was calling. Tap for the readings at that time.
- **Calling ratio:** the share of each 15 minutes, 30 minutes or hour each zone called.
- **Hysteresis helper:** the band is centred on the target: a zone starts calling at the
  bottom and stops at the top (1 C at 23 C: on at 22.5, off at 23.5). The thermostat also
  keeps each zone on at least 3 minutes and off at least 5. For each zone the helper counts
  starts an hour, run and rest lengths, the swing and how far it goes past the band, then:
  - **Short cycling** (runs shorter than 15 min for the stove, 10 for the heat pump, 5 for
    the fan, or more than 2, 3 or 4 starts an hour): a band 0.5 C wider.
  - **Long runs that overshoot** (slow, heavy heat): a band 0.5 C narrower.
  - Otherwise: no change. **Use** applies the suggestion.
  - The stove's band can be at most twice (emergency drop - 0.25 C), and 0.5 to 2.5 C.
  Calibrate after a few hours of heating, ideally overnight, then check again a day later.

## When it runs, and for how long

Near the bottom of the page, **When it runs, and for how long** shows:

- **Running now:** which zone is on, for how long and since when.
- **Graphs**, one each for the wood stove, the heat pump and the fan. Choose **Today**
  (minutes in each hour), **7 days** or **30 days** (time each day). The heat pump's
  graph has two columns: heating (orange) and cooling (blue). The fan is aqua. Touch or
  hover a column for the exact times.
- **Recent runs:** the last 40 runs, with when each started and how long it lasted.
- **Since counting began:** the total for each.

It counts the time each relay is closed: K1 for the stove, K2 for the heat pump
(heating or cooling, by its mode), K4 for the fan. Runs under 5 seconds are not logged.

The wood stove's graph has two columns: **air open (heating)**, orange, while K1 is on, and
**air closed**, violet, while the stove zone is on but not calling, so the fire is burning
slowly. Air-closed time is not counted while the stove zone is off or after an emergency
shutdown (the fire is out), and it is not listed under Recent runs. If emergency shutdown
is switched off, the thermostat can't tell when the fire has gone out. Switch the stove
zone off then, or the air-closed time and wood will read high.

- **Clock:** the time comes from the internet (Canada's NRC time server, then
  pool.ntp.org). Until it arrives after a restart, time is still counted and is dated
  once the clock is set.
- **Time zone:** admins choose it under the graphs (Newfoundland to Pacific). The first
  time an admin opens the page, it is set from their phone or computer's time zone.
- **Saving:** the counts are saved every 10 minutes, at midnight and before a restart
  from the page; each finished run is saved straight away. A power cut loses at most
  the last 10 minutes of the graphs.
- 30 days of history are kept.

### Cost and wood used

**Rates**, at the very bottom of the page (after Wi-Fi setup), turns run time into money
and wood. An admin enters the numbers once:

| Rate | Where to find it |
|---|---|
| Electricity price ($ per kWh) | Your power bill. Include delivery charges per kWh if you want the full cost. |
| Heat pump heating (kW) | The outdoor unit's nameplate or manual (rated input power for heating). |
| Heat pump cooling (kW) | The same, for cooling. |
| Fan (kW) | The fan's nameplate: watts ÷ 1000 (for example 120 W = 0.12). |
| Wood stove blower, if any (kW) | Leave at 0 if the stove has no electric blower. |
| A load of wood lasts, air open (hours) | How long a full load burns while the stove is calling for heat, for example 4. |
| A load of wood lasts, air closed (hours) | How long a full load lasts damped down, for example 10 to 12. |
| Loads in a cord | Roughly how many full loads you get from a cord. |
| Price of a cord ($) | What you pay for a cord. |

Under the rates, **Cost and wood used** has two graphs. They follow the **Today / 7 days
/ 30 days** choice of the run-time graphs:

- **Electricity cost** (yellow): dollars per hour or per day, with the total in kWh. Touch a
  column to see the cost of each zone.
- **Wood burned** (pink): loads per hour or per day. Air-open hours count at the open
  rate and air-closed hours at the closed rate. With loads per cord and the cord price
  filled in, it also gives cords and dollars.

**Calibrate the wood** (inside Rates): pick a start date (up to 30 days back) and enter
how much wood you really burned since then, in loads or cords. The page compares that
with the stove's air-open and air-closed hours since that date. It scales both "a load
lasts" times by the same amount, so their ratio stays the same, and asks before saving.
Calibrating over a week or more, from a known pile, gives the best numbers.

These are estimates: they assume each zone draws its rated power the whole time its relay
is closed. Leave a rate empty (or 0) to hide what depends on it. Changing a rate redraws
the past too, because the thermostat keeps run time, not cost.

## Pip friend

Press **Pip friend > Share with Pip**. In Pip, choose Friends > Add a friend and enter the
thermostat's number address and the key. The key only reads one line of news. **Stop
sharing** erases it.

## Two access points with one Wi-Fi name

If an extender or second router uses your Wi-Fi name but hands out its own addresses (for
example 192.168.0.x while the main router is 192.168.1.x), the thermostat could join it, and then
`thermostat.local`, the Home hub and the watering timer can't find it. The thermostat joins
the main router's access point first (its address, like `AA:BB:CC:DD:EE:FF`, is set in `web_control.h`); if that fails
twice, it joins any access point with the name, so it is never left offline. An admin can
change it: `POST /api/wifi-ap` with `v=here` (the one in use), `v=any`, or an address. The
better fix is to put the extender in access point (bridge) mode.

## Quiet gadget detector

The board also listens for cameras, trackers and similar gadgets broadcasting nearby. Nothing about it shows on the
screen or the page. Desktop Pip reads the last hour with the Pip key (`GET /pip-gadgets`) for the Home hub and the watch.

- It only listens: Bluetooth 20 s a minute (a tenth of that time), and the home Wi-Fi's own channel 5 s in every 30.
- It starts a minute after power-on. If the last restart was a crash it stays off until the next normal restart.
- To leave it out, build with `GADGET_LISTEN` set to 0 in `gadget_listen.h`.
- `signatures.*` and `gadget_types.h` come from SquachWatch-CYD by skizzophrenic, GPL-3.0 (`LICENSE-GPL-3.0.txt`).
  Anyone given this firmware is owed its source under that licence.

## Home hub

A separate project (`home-hub`) puts the thermostat and the watering timer on one page at
`http://hub.local/`. It needs no changes here: people sign in with their thermostat account,
and it can change only each zone's mode and targets. Everything else stays on this page.
Not yet tested signed in to the real thermostat.

## Checking the counters over USB

Type `runtime` in Serial Monitor (115200) to print each run-time counter, the rates and
whether the stove is calling.

## Test before connecting anything

1. Relays powered, nothing on COM and NO but a multimeter. All must be open when
   unpowered, during startup and in Off.
2. Connect one sensor. The reading should match a room thermometer and rise when held.
3. Set the stove to Heat with a target above the reading. The relay closes within about
   5 minutes. Off opens it at once.
4. Unplug the sensor. The page shows a fault and the relay opens within a few seconds.
5. Cut the power. The relay opens.
6. Have the high-limit switch and the final wiring checked by a technician.

## Enabling the heat pump

Needs: confirmed 24 V, which of R, C, Y, G, O, B, W have wires, and the model number.
Then set `VALVE_ON_FOR_COOL` (O = true, B = false) and `HEATPUMP_CONFIRMED` to true in
the sketch, and rebuild. It does not suit mini-splits with a remote or brand-specific
wall panels. The fan zone is switched on or off in the code with `FAN_ENABLED`.
