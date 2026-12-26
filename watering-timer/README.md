# Moisture and cycle watering timer (ESP32-S3)

Waters up to four zones. Each zone has its own moisture probe and valve. A zone
opens at a low moisture percentage, waters in short pulses with soak time between,
stops at a higher percentage, and keeps overhead watering out of harsh sun. Any zone can
use four set times or a repeating cycle instead. It can also switch a fan by temperature and
humidity, a heater when it is cold, and a grow light by hours and lux. Everything is set from a phone browser.

## Parts

You have or are getting:

- 1 Waveshare ESP32-S3 Mini, ESP32-S3FH4R2 (the pack has 2 spares)
- 2 packs of Gikfun EK1940 capacitive moisture sensors (2 per pack, 4 needed)
- 1 ELEGOO 4-channel 5 V relay module
- 1 VEML7700 light sensor. Use only one: they share one fixed address.
- Optional: 1 LTR390 UV sensor breakout. **The VEML7700 cannot measure UV.**
- Optional: 1 screen, 0.96" 128 x 64 I2C OLED, blue and yellow, SSD1306 chip, 4 pins. The 1.3" ones use another chip and will not work.
- Optional: 1 BME680 (or BME688) air sensor: temperature, humidity, pressure and gas. A BME280 will not work.

Also needed:

- 4 **normally closed** solenoid valves, so a power failure shuts off the water
- Fused low-voltage supply matching the valves (usually 12 V DC or 24 V AC)
- 5 V supply, 2 A, for the ESP32 and relays
- 4 resistors of 1 M ohm (unplugged-probe detection)
- 4 resistors of 10 k ohm (keep relays off during startup)
- For DC valves only: 4 diodes such as 1N4007, one across each coil, stripe to +

## Wiring

Work with all power off. Match the labels printed on your boards.

| Connect | To ESP32-S3 |
|---------|-------------|
| Probe 1 AOUT | GPIO 1 |
| Probe 2 AOUT | GPIO 2 |
| Probe 3 AOUT | GPIO 4 |
| Probe 4 AOUT | GPIO 5 |
| SDA of VEML7700, BME680 and LTR390 | GPIO 8 |
| SCL of VEML7700, BME680 and LTR390 | GPIO 9 |
| Screen SDA and SCL | the same two pins as the sensors |
| Screen VCC and GND | **3V3** and GND |
| Fan switch control input | GPIO 6 |
| Grow light switch control input | GPIO 7 |
| Heater switch control input | GPIO 3 |
| Relay IN1, IN2, IN3, IN4 | GPIO 10, 11, 12, 13 |
| All probe VCC, VEML7700 VCC, BME680 VCC/VIN, LTR390 VIN | **3V3**, not 5 V |
| All probe GND, VEML7700 GND, BME680 GND, LTR390 GND | GND |
| 5 V supply + and - | 5V and GND |

- At startup the timer tries SDA and SCL both ways round and keeps the one where more answers.
  Wire every sensor and the screen the same way, and restart after connecting one.
  **This build is wired SDA to GPIO 9 and SCL to GPIO 8**, so wire any added sensor that way.
- Fit a 1 M resistor from each AOUT to GND, at the ESP32. Without it, an unplugged
  probe may read as a believable percentage.
- Fit a 10 k resistor from each relay input to 3V3.
- Do not connect the 5 V supply and USB at the same time unless you have checked
  that your board allows it.

### Relay module: 3.3 V signals

The ELEGOO module is made for 5 V logic. Do not let 5 V reach an ESP32 pin.

1. Remove the JD-VCC/VCC jumper.
2. JD-VCC to the 5 V supply. The relay GND to supply ground.
3. VCC to ESP32 **3V3**.

Some modules switch weakly this way. Test every relay repeatedly, valves
unpowered. If any fails to click or release, put a 3.3 V-compatible driver such as
a ULN2803 between the ESP32 and the module, with VCC at 5 V. That inverts the
signal: set `RELAY_ON_LEVEL` to 1 and move the 10 k resistors to GND.

### Valves

Supply -> fuse -> relay COM, relay NO -> valve -> supply return. Size the supply
for all valves open at once. Keep valve power away from the sensor wiring.

### 110 V fan, heater and grow light

**Mains voltage can kill and start fires. Do not wire 110 V to the ELEGOO relay board or
any bare board in a damp grow space.** Use a factory-enclosed, safety-certified (UL, ETL
or CSA) switched outlet with a low-voltage control input that accepts 3.3 V. Each
device plugs into one, and you only connect two low-voltage wires:

- Fan outlet: control + to GPIO 6, control - to GND.
- Light outlet: control + to GPIO 7, control - to GND.
- Heater outlet: control + to GPIO 3, control - to GND.

Use a separate one for each. Check before buying:

- Its control input works from 3.3 V and needs no more than about 10 mA.
- Its rating covers the load, including the startup surge. Motors, ballasts and LED
  drivers pull several times their running current for a moment. Keep a continuous load
  under 80% of the rating.
- It switches **off** when the control wire is off or disconnected.

Plug everything into a GFCI-protected outlet, and keep mains parts above and away from water with a
drip loop in each cord. Permanent 110 V wiring is a job for an electrician. Fit a 10 k
resistor from each of GPIO 3, 6 and 7 to GND to keep them off during startup.

**The heater is the biggest fire risk here.** A 1500 W heater draws 12.5 A at 120 V for hours.

- Its switched outlet must be listed for at least 15 A **resistive/heater** load. A "10 A" hobby
  relay is not enough. Smaller is safer: pick the lowest wattage that does the job.
- Use a heater with its own thermostat, overheat cutoff and tip-over switch, suited to damp
  places and allowed by its manual to run from an external switch. It must come back on by
  itself when power returns (mechanical controls usually do, push-button ones often do not).
- Set its own thermostat a little above this limit, as a second shutoff if a relay sticks.
- No extension cords or power strips. Put it on a circuit of its own: the heater,
  lamp and fan together can overload one 15 A circuit.
- Keep it 1 m (3 ft) from plants, plastic and hoses, clear of spray, and fit a smoke alarm.
- It switches on unattended, also after a power cut. If that is not safe, leave it off.

A device that turns on with a low signal needs `#define CLIMATE_ON_LEVEL 0` in
`config.h`, and its resistor to 3V3 instead. `FAN_PIN`, `LIGHT_PIN` and `HEAT_PIN` can be set there too.

### Outdoors

Put the electronics in a weatherproof box. Seal the probe's top edge and circuit:
only the part below its line may get wet. Keep probe wires short (a meter or so).
Mount the light and UV sensors in the same sun as the plants: for a greenhouse,
inside it. Many clear covers and greenhouse panels block UV, so a UV sensor behind
one reads low. Lux still has to be low as well.

## Install

1. If there is no `config.h`, copy `WateringTimer/config.example.h` to `WateringTimer/config.h`.
   Then edit `WateringTimer/config.h`: Wi-Fi, page password and time zone.
2. In Arduino IDE, install "esp32 by Espressif Systems" in Boards Manager.
3. Open `WateringTimer/WateringTimer.ino`. Select the Waveshare ESP32-S3-Zero board
   (or "ESP32S3 Dev Module") and set **USB CDC On Boot: Enabled**, 4 MB flash.
4. Hold BOOT while plugging in USB, then upload. Press reset afterwards.
5. Serial Monitor at 115200 shows the page address. Sign in with your page password. Without
   Wi-Fi, join the `WateringTimer` hotspot and open http://192.168.4.1/.

**Test with the water and valve supply off first.** Run each zone and check that
the right relay turns on and off.

## Quiet gadget detector

The timer also listens for cameras, trackers and similar gadgets broadcasting nearby. Nothing about it shows on the
timer's screen or page. While **Share with Pip** is on, desktop Pip reads the last hour (`GET /pip-gadgets`, Pip key
only) for the Home hub and Pip's watch.

- Set **Partition Scheme: Minimal SPIFFS (1.9MB APP with OTA)**. The first upload with it must be by USB, including the
  partition table. Settings and probe calibration are kept, as long as the flash is not erased.
- It only listens: Bluetooth 20 s a minute (a fifth of that time), and the home Wi-Fi's own channel 5 s in every 30.
- It starts a minute after power-on, below the valves in priority. If the last restart was a crash it stays off
  until the next normal restart.
- Bluetooth needs Wi-Fi power saving, so the page may answer a little slower. If it becomes unreliable, build with
  `GADGET_LISTEN` set to 0 in `gadget_listen.h`.
- `signatures.*` and `gadget_types.h` come from SquachWatch-CYD by skizzophrenic, GPL-3.0 (`LICENSE-GPL-3.0.txt`).

## Get the app on your devices

Your device must be on the same home Wi-Fi as the timer. Open http://watering.local/
(type the `http://`). If it does not open, use the number address from Serial Monitor, and
reserve that address for the timer in your router so it does not change.

- **iPhone / iPad:** Safari > Share > Add to Home Screen. Allow local network access
  if asked.
- **Android:** Chrome > menu > Add to Home screen. Because the timer uses plain HTTP,
  it may open as a browser tab. Older versions may need the number address.
- **Linux:** run `sh apps/linux/install.sh`. Adds Watering timer to your app menu.
  `.local` names need Avahi (avahi-daemon and libnss-mdns), usually preinstalled.
- **Windows:** double-click `apps/windows/Watering Timer.cmd`.
- **Mac:** Safari > File > Add to Dock, or double-click `apps/mac/Watering Timer.webloc`.

To use a number address: `sh install.sh http://192.168.1.50/` on Linux, or edit the
address inside the Windows or Mac file. The app works only at home, on the timer's Wi-Fi.
For use away from home, connect to your home network with a VPN.

### Widgets

The top of the app is a board of widgets: one per zone (moisture, status, run and
stop), plus sunlight, UV, drought and minutes watered today. Press **Edit widgets**
to move, hide or show them. Each device keeps its own layout. Marks on a zone's bar
are its start and stop percentages; the mark on sunlight and UV is the limit.

### Phone home-screen widgets

Both show readings only, and tapping opens the app. They use a read-only **widget key**:
in the app press **Show widget key**. "Sign out all devices" cancels it. Phones decide
when to refresh, often every 15 to 60 minutes, so check the time shown on the widget.

- **iPhone:** install the free Scriptable app, add a script with the contents of
  `apps/iphone/WateringWidget.js`, and run it once to enter the address and key. Allow
  local network access. Then add a Scriptable widget and choose the script.
- **Android:** copy `apps/android/WateringTimer.apk` to the phone and open it. Android
  asks before installing apps from outside the Play Store. Enter the address and key,
  then long-press the home screen and add the Watering timer widget. The app also has
  its own floating window with Run / Stop. Rebuild with `apps/android/build.ps1`.

### Floating window (picture-in-picture)

Press **Floating window** in the app, where the browser supports it. It can read and
control: next / previous pick a zone, play runs it for 5 minutes, pause stops it.
Which buttons appear depends on the browser. The app's tab has to stay open.

### Share with Pip

Pip, the desktop buddy, can announce one line of news, such as "Zone 1 is watering".
It is off by default. Press **Share with Pip**, then in Pip choose Friends > Add a
friend and enter the timer's number address and the key shown. The key only reads that line:
it cannot read settings or control anything. **Stop sharing with Pip** erases it, and so does
"Sign out all devices". It travels over plain HTTP on your home network.

### Python app (pip)

For Linux, Windows or Mac with Python 3.9 or newer:

    pip install ./apps/python
    watering-timer login              sign in once
    watering-timer                    control window
    watering-timer float              small window that stays on top
    watering-timer status
    watering-timer run 1 10           zone 1 for 10 minutes
    watering-timer stop 1
    watering-timer stop-all           also: resume, drought on, drought off, open

It has full read and write control. The sign-in token (not the password) is kept in a
file only your account can read; on Windows it is in your user profile. `logout` signs out
every device. On Linux the windows may need the `python3-tk` package.

## Calibrate each probe (required)

On the page, open Calibrate probe for the zone:

1. Clean, dry probe in air. Wait 15 seconds, press Set dry.
2. Probe in water up to its line. Wait 15 seconds, press Set wet.

A zone will not water by moisture until both are set. Percent here is a scale
between your dry and wet points, not true soil water content. Put the probe in the
soil, note the reading when the plant needs water and after a good soak, and use
those as your start and stop percentages. Soil types differ.

## Landmark soil probes over Wi-Fi

A zone can use the soil sensor on a [Pip-Landmark](https://github.com/teajayem420-source/pip-landmark) (ESP32-S3 Mini
version) instead of a wired probe.

1. In `config.h`, add `#define PROBE_KEY "..."` with 16 or more random letters and numbers, then upload. It is off
   without this. Use the same key on every Landmark, and not your page password: it crosses your Wi-Fi unencrypted.
2. In the zone's settings, choose the Landmark's number as its **Moisture probe** and save. This clears the zone's
   calibration, because every probe needs its own.
3. Press reset on the Landmark. For 10 minutes it reports every 5 seconds: calibrate it dry, then wet, as above.

- **No reading for 50 minutes counts as no probe:** the zone does not water by moisture, and a pulse that is running stops.
  After the timer restarts, the zone waits for a new reading.
- After each pulse, the zone also waits for a reading taken after the "then wait" time. With a Landmark that is saving
  its battery, that can add up to 30 minutes.
- For the same reason, "Skip unless dry" may notice Stop % up to 30 minutes late. The set time's own length still ends it.
- **Up to 40 Landmarks, of any mix.** Most report over Wi-Fi. Option 4 boards report straight to the timer by radio
  (ESP-NOW) and need the `TIMER_RADIO` address shown under **Moisture probe**. All obey the same rules. Each zone uses one.
- Two Landmarks with the same number: the timer keeps the first and refuses the other until the first goes quiet.
- The page shows each Landmark's last report and battery. The daily limit, drought rules and 4-hour shutoff work as before.

## Starting settings

| Setting | Default | Meaning |
|---------|---------|---------|
| Start / stop | 35% / 55% | Begin and end watering |
| Water / wait | 1 min / 15 min | Pulse, then soak before checking again |
| Daily limit | 10 min | Most automatic watering for that zone per day |
| Window | 00:00 to 00:00 | Hours it may water (this means all day) |
| Watering type | Overhead | Overhead or drip / soaker hose, per zone |
| Overhead hours | 18:00 to 21:00 | The only hours overhead zones water automatically |
| Too harsh above | 30,000 lux | Resumes below 24,000 lux |
| Max UV index | 3.0 | Resumes below 2.4. Used once "UV sensor fitted" is ticked |

Full sun is roughly 100,000 lux and an overcast day often 1,000 to 25,000. Watch
the live reading and adjust. Night is dark, so it counts as gentle light: limit
the window (for example 05:00 to 10:00) if you do not want watering at night.

## Set times

Set "Water by" to **set times** for up to four waterings per zone. Each has its own
start, length, days, and any mix of these options:

| Option | Effect |
|--------|--------|
| (none ticked) | Waters at its time (overhead: at the next allowed evening) |
| Skip unless dry | Waters only if moisture is at or below Start %, and ends early at Stop % |
| Water extra when dry | After this time and until the next one, adds pulses when the soil is dry, using the Cycle and Daily limit settings |

**Drip or overhead:** set "Watering type" for each zone.

- **Drip / soaker hose:** sun and evening hours never apply.
- **Overhead:** all automatic watering waits for the overhead hours *and* for lux (and
  UV, if fitted) to be low enough. It starts as soon as both are true, and stops
  at the end of those hours. Dry soil does not change this. Run now is
  refused only while the sun is harsh, so it works on a dull morning.

How set times wait:

- A drip time held up (by drought rules or the probe) starts up to 4 hours late. An
  overhead time waits up to 24 hours, so a 06:00 time runs that evening.
- An interrupted time resumes with the time left, and gives up 4 hours plus its
  length after it began. Overhead watering still running at 21:00 loses the rest.
- Allow enough evening for all of a zone's overhead times.
- Times in the same zone never overlap: the later one waits its turn.
- After a power cut, a missed time still runs if within its waiting time above. One cut off partway
  does not restart.
- Editing a zone, or pausing, drops any time that is running or waiting. Stop ends
  a running one.
- Skip unless dry needs a working, calibrated probe.
- The daily limit covers extra watering only. The drought allowance covers it all.

## Drought restrictions

Turn them on and off from the top of the page; set the rules once under
"Restriction rules" to match your local ones. They override every zone's own settings
but do not change them.

- **Allowed days, odd/even dates and hours** (default Wed and Sat, 20:00 to 08:00).
  They go by the calendar date, so an overnight period needs both days ticked to
  run through midnight.
- **Daily minutes per zone** (default 5; 0 = no watering). Counts moisture, schedule
  and manual watering, in 30-second blocks, and survives restarts.
- **Manual runs** are restricted too unless you untick that.
- With restrictions on and the clock not set, automatic watering stays off, and so
  do manual runs if they are restricted.
- If restrictions and a zone's own window never overlap, that zone never waters.

The timer does not look up local rules. Check and enter them yourself.

## Fan, heater and grow light

All start off. The fan and light can be off, automatic or always on; the heater only off or
automatic. They are separate from watering:
"Stop all watering", drought rules and sun protection do not change them.

- **Fan:** on at your temperature **or** humidity limit (defaults 28 C, 70%). Off once it is
  1.5 C cooler **and** 5% drier. Automatic changes are at least 2 minutes apart. If the BME680 stops
  responding for a minute, an automatic fan runs until it is back, unless the last reading
  was cold and the heater is in use.
- **Heater:** on at or below your limit (default 15 C), off 1.5 C above it. Once off, it
  rests at least 3 minutes. With no reading for a minute, it turns off. The fan limit must be
  at least 3 C above the heater limit. High humidity can still run the fan while the heater is on.
- **Light:** on during its hours (default 06:00 to 20:00), off when the VEML7700 reaches
  your lux limit (20,000), and back on when it falls to the lower one (10,000). Lux changes
  are at least 10 minutes apart. It goes off at the end of its hours at once.
- With no light reading, the light follows its hours. With no clock, it stays off.
- **Keep the lamp's light off the VEML7700**, or set the limits above what the lamp adds.
  Otherwise the lamp keeps turning itself off and on, and strong lamp light can also hold
  overhead watering as "harsh sun".
- Mount the BME680 at plant height, shaded, in moving air, away from the lamp, heater and spray.
  If it falls out of the grow area it can call for heat that never reaches it.
- "Current weather" at the top of the app comes from your own sensors, not a forecast.
  Pressure is not adjusted to sea level, so it reads lower than a weather report if you live up high.
  VPD uses air temperature, not leaf temperature.
- The gas reading is taken once a minute. Higher means cleaner air. It needs a day or two of
  running to settle, so watch for changes, not the number. It does not measure CO2 and is
  **not** a smoke, gas or carbon monoxide alarm.
- The fan, heater and light are in the web app only, not yet in the phone widgets or Python app.
- Software cannot open a welded relay. Do not rely on this as the only protection against
  overheating: use lamps, heaters and fans with their own thermal cutoffs.

## Screen

A 0.96" blue and yellow screen shows everything the timer measures, one page every 42 seconds:

1. **Air:** temperature, humidity, dew point
2. **Air 2:** pressure, VPD, gas
3. **Light:** lux, UV, and whether the sun is too harsh for overhead watering
4. **One page per zone:** moisture, minutes watered today, raw probe reading, what it is doing
5. **Grow space:** fan, heater and lamp, and their modes
6. **Water today:** total minutes, whether schedules are on, drought rules
7. **System:** Wi-Fi signal and address, time since it started, free memory

With 4 zones that is 10 pages, 7 minutes for all of them. The yellow band has the clock, and says so on
every page while a zone waters or was stopped for safety. "--" means no reading.
Change it in `config.h`: `#define SCREEN_FAHRENHEIT 0` for C and hPa, `SCREEN_PAGE_MS` for the time per
page, `SCREEN_BRIGHT` for brightness. These screens slowly fade with use; dimmer lasts longer.

## 3D printed parts

In `enclosure`, as STL files and as OpenSCAD files you can change. **Measure your parts first.**

- **`screen-test.stl`: print this first.** A small piece of the lid. Screens differ between sellers: if the
  board does not fit or the picture is off centre, change `oledW`, `oledH`, `oledT` or `winUp`.
- **`base.stl`, `lid.stl`, `strap.stl`:** the thermostat's wall case, 132 x 118 x 38 mm, with this screen
  and no knob. The lid holds the screen by its edges, pins at the top. The strap goes across its back
  with 2 M3 x 6 screws: snug, not tight. 4 M3 x 35 screws from the back hold the lid, and 4 short M3 screws the relays.
  It is vented and **not waterproof**: mount it out of spray. No 110 V wiring inside.
  Keep the VEML7700 outside it, in the same light as the plants. The BME680 pocket only reads grow space
  air if the case hangs there.
- **`probe-hat-tpu.stl` (TPU) or `probe-hat.stl` (PETG, ASA):** a rain hat, one per probe, printed as it stands
  with no supports. Feed the wire up the duct on its side, plug it in, then push the probe up into the
  slots until it stops. Put the probe in the soil up to its line at most, with the hat clear of the soil.
  It keeps rain off, but does not seal: still coat the circuit end and cut edges, not the plug.
  It is made for a 23 x 1.6 mm board with 35 mm above the line.

## Behavior to know

- Automatic watering starts off, and needs the clock (internet or phone).
- Unplugged, uncalibrated or out-of-range probe: that zone does not water.
- Light sensor failed: the page says so, and harsh sun is assumed from 9:00 to
  20:00. The same applies if a UV sensor is ticked as fitted and stops responding.
- Unticking "Protect overhead zones from sun" removes every sun and evening limit.
- Drought hours can clash with overhead hours. With both defaults, overhead zones can
  water only from 20:00 to 21:00 on allowed days.
- Sun turning harsh stops a pulse. Light is averaged over 30 to 60 seconds.
- A probe pulled out of the soil reads dry. The daily limit is what stops flooding,
  so set it to an amount that is safe. It counts whole pulses, even ones cut short,
  and survives restarts. Manual runs do not count toward this one (they do count
  toward the drought allowance).
- A valve open for 4 hours straight is forced shut (`MAX_OPEN_SECONDS`).
- "Stop all watering" also pauses automatic watering until you resume, even across restarts.
- The page uses plain HTTP. Keep it on your home network; do not port-forward it.
- Software cannot close a stuck valve or welded relay. Where a leak could do
  damage, add a manual shutoff or a separate flow limiter.

## Tests

    powershell -ExecutionPolicy Bypass -File tests\run-tests.ps1
    powershell -ExecutionPolicy Bypass -File tests\run-key-tests.ps1
    powershell -ExecutionPolicy Bypass -File tests\run-climate-tests.ps1
    powershell -ExecutionPolicy Bypass -File tests\run-probe-tests.ps1
    powershell -ExecutionPolicy Bypass -File tests\run-screen-tests.ps1
