# Bluetooth Surround Box

Turns a Raspberry Pi into a box that takes music from your phone over Bluetooth,
turns the stereo into 5.0 surround, and plays each channel on its own Bluetooth speaker.

```
phone ──BT──► Pi built-in Bluetooth
                 │
                 ▼
           stereo → 5.0 upmix
                 │
           per-speaker delay (to sync the speakers)
                 │
   ┌──────┬──────┼──────┬──────┐
 dongle dongle dongle dongle dongle      (USB Bluetooth, one per speaker)
   │      │      │      │      │
  Front  Center Front  Surr.  Surr.
  Left          Right  Left   Right
```

You control it from a web page on your phone, and optionally with a Pico volume knob.

## What runs on which board

| Board | Runs the box? | Notes |
|---|---|---|
| Raspberry Pi 5 | Yes, best | |
| Raspberry Pi 4B | Yes | Same as the Pi 5. Uses the "full" profile. |
| Raspberry Pi 3B / 3B+ | Yes | Full profile. |
| Raspberry Pi Zero 2 W | Yes | Best budget choice (about $15). Full profile. Needs a micro-USB OTG adapter and a USB hub. |
| Raspberry Pi Zero W (original) | Probably, with limits | Single slow core. The installer picks the "lite" profile automatically (44.1 kHz, bigger buffers, cheaper resampling). Expect occasional crackles. Not tested on real hardware. |
| Raspberry Pi Pico / Pico W / Pico 2 W | No: remote only | See below. |

**Why a Pico can't be the box:** a Pico W has one Bluetooth radio, which can stream to
only one speaker at a time. It also has 264 KB of memory and no Linux, so it can't run
USB Bluetooth dongles. What it can do well is be a **volume knob remote** (see `pico-remote/`).

## Parts

- A Raspberry Pi from the table above, its power supply, and a microSD card (16 GB+)
- **5 USB Bluetooth dongles**, one per speaker. Pick ones with the **Realtek RTL8761B** chip
  (sold as "Bluetooth 5.0 USB adapter, Linux supported"). Avoid very cheap "CSR 4.0"
  clones: some share the same address and confuse Linux.
- A USB 2.0 hub (7 ports). A plain bus-powered one is fine: the dongles draw very little.
  A Pi Zero 2 W also needs a micro-USB OTG adapter to plug the hub in.
  See `SHOPPING.md` for a priced list.'s power
- Short USB extension cables, to spread the dongles apart (less radio interference)
- 5 Bluetooth speakers. **Use the same model if you can**: same-model speakers have the
  same Bluetooth delay, so syncing them is much easier.

## Install

1. Flash **Raspberry Pi OS Lite** with Raspberry Pi Imager. In the Imager's settings, set
   the hostname to `surround`, turn on SSH, and enter your Wi-Fi. (Zero W: use the 32-bit
   version.)
2. Copy this folder to the Pi. From PowerShell on your PC:
   ```powershell
   scp -r bt-surround pi@surround.local:~
   ```
   Use the username you set in the Imager in place of `pi`.
3. Log in and run the installer:
   ```
   ssh pi@surround.local
   cd bt-surround
   bash install.sh
   sudo reboot
   ```
   If you see `$'\r': command not found`, the file got Windows line endings. Fix it with
   `sed -i 's/\r$//' install.sh` and run it again.
4. Plug the hub and the 5 dongles in.
5. On your phone (same Wi-Fi), open **http://surround.local:8080**.
   If that doesn't load, use the Pi's IP address instead (shown at the bottom of the page
   once it loads, or run `hostname -I` on the Pi).

## First-time setup

1. **Speakers:** on each speaker card press **Set up**, put that speaker in pairing mode,
   press **Scan**, and tap the speaker. The box gives it its own dongle automatically.
   Press **Identify** to check it's the right speaker in the right spot.
2. **Phone:** press **Pair phone**, then pick "Surround Box" in your phone's Bluetooth
   settings within 3 minutes. Play music.
3. **Sync:** press **Sync with center** on each speaker. You hear clicks from that speaker
   and the center together. If you hear a double click, raise the delay on whichever speaker
   clicks first, until it sounds like a single click. If a speaker is *behind* the center
   and you can't fix it, add delay to the Center instead, then redo the others.

The box remembers everything, and reconnects speakers by itself when you turn them on.

## Camping / off-grid

**Wi-Fi:** when the Pi can't find a Wi-Fi network it knows, it starts its **own** network
about 45 seconds after you power it on:

1. On your phone, join the Wi-Fi network **Surround Box**. The password was shown at the end of
   the install, and is saved on the Pi in `~/surround-wifi.txt`. **Write it down before you go.**
2. Open **http://10.42.0.1:8080** (bookmark it). The address is always the same on the box's network.
3. Your phone may warn that the network has no internet. Choose to stay connected; mobile
   data keeps working.

Back home, the Pi joins your normal Wi-Fi again on the next power-on. The bottom of the
control page shows which network the box is on.

If the phone's music cuts out while you're on the box's Wi-Fi, that's the Pi's Wi-Fi and
Bluetooth sharing one chip. A 6th USB dongle for the phone fixes it: on the Pi, set
`"phone_adapter"` in `~/.config/surround/settings.json` to that dongle's address (shown in
the adapters table), then `systemctl --user restart surroundd`.

**Power:** one power bank port (2.4 A or more) runs everything. The hub plugs into the Pi
and the dongles get their power through it. Each speaker runs on its own battery.

```
Power bank ──► Raspberry Pi ──► USB hub ──► 5 dongles (+ Pico remote)
```

| Board | Draw with 5 dongles | 20,000 mAh bank | 10,000 mAh bank |
|---|---|---|---|
| Pi Zero 2 W | about 2.5–3 W | about 18–22 h | about 9–11 h |
| Pi 4B | about 5 W | about 10–12 h | about 5–6 h |
| Pi 5 | about 6–7 W | about 8–9 h | about 4 h |

These are estimates; cold weather cuts battery capacity. Prefer a **Pi 4B or Zero 2 W** off-grid.
A Pi 5 wants a 5 A USB-C supply that power banks rarely provide, and limits its USB ports without one.

To change the network name or password, rerun the installer with
`HOTSPOT_SSID="My Speakers" HOTSPOT_PASSWORD="atleast8chars" bash install.sh`.

## Surround modes

- **Surround** (default): passive surround decoding. The center gets what's common to both
  sides (usually vocals), the surrounds get the differences (ambience and effects), delayed
  a little so they don't pull sound toward the back.
- **Simple:** the music is copied to every speaker. Good for parties.
- **Off:** only front left and right play.

## Pico remote (optional)

Wiring, with a standard rotary encoder module (KY-040 or similar):

| Encoder pin | Pico pin |
|---|---|
| CLK (A) | GP14 (pin 19) |
| DT (B) | GP15 (pin 20) |
| SW (button) | GP13 (pin 17) |
| + | 3V3 (pin 36) |
| GND | GND (pin 18) |

Turn = master volume. Short press = mute. Hold 2 s = open phone pairing.

1. Install MicroPython on the Pico (hold BOOTSEL, plug in, drag the `.uf2` from micropython.org).
2. Open `pico-remote/config.py` and choose a mode:
   - `MODE = "wifi"` for a **Pico W / Pico 2 W**: enter your Wi-Fi name and password, and the
     box's IP address (the Pico can't look up `.local` names).
   - `MODE = "usb"` for **any Pico**: just plug it into the Pi's USB hub. No Wi-Fi needed.
3. Copy `config.py` and `main.py` to the Pico with Thonny and restart it.

## Files

| File | What it does |
|---|---|
| `surroundd/surroundd.py` | The main program: Bluetooth, audio routing, upmix, sync delays, web page |
| `surroundd/hotspot.sh` | At boot, starts the box's own Wi-Fi if no known network is in range |
| `surroundd/agent.py` | Accepts pairing for speakers and phones (only during the 3-minute pairing window for phones) |
| `surroundd/web/index.html` | The control page |
| `install.sh` | Installs everything and sets up the services |
| `pico-remote/` | MicroPython volume knob remote |

Settings live in `~/.config/surround/settings.json`. The generated audio setup is in
`~/.config/pipewire/pipewire.conf.d/60-surround.conf`.

## Troubleshooting

- **Watch the logs:** `journalctl --user -u surroundd -f` and `sudo journalctl -u surround-agent -f`
- **"Audio engine not running":** `systemctl --user status pipewire wireplumber`
- **No adapters listed:** `bluetoothctl list` should show the built-in one plus 5 dongles.
  If dongles are missing, try another hub port or check `dmesg | grep -i bluetooth`.
- **Dropouts or crackles:** spread the dongles out on extension cables, keep the speakers
  within about 10 m, and keep the hub away from Wi-Fi routers and USB 3 drives
  (USB 3 interferes with 2.4 GHz).
- **Speakers drift out of sync over time:** cheap speakers' clocks can drift. Re-check with
  **Sync with center**, or turn the speakers off and on to reset their buffers.

## Security note

The control page has no password. Anyone on your Wi-Fi can open it. Phones can only pair
during the 3-minute window you open.
