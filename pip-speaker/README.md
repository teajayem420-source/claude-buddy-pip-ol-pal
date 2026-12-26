# Pip speaker

Turns any speakers into ears for Pip. A small ESP32 board rides in or on each speaker and listens for
Bluetooth trackers, cameras and other gadgets. Together the boards estimate where each gadget is and
show it on a map. It runs on its own: it doesn't need the Pip app or the home hub.

The ears have nothing to do with the sound, so home-built, wired and Bluetooth speakers all work.
Playing the music is a separate job (the surround box).

**Status:** the calculations and page pass their tests with pretend signals, and the board's code builds.
Nothing has run on real hardware yet.

## You need
- One classic ESP32 board and USB power for each speaker. Use the same model everywhere, so they hear alike.
- A computer or Raspberry Pi that stays on, with Python 3, on the same Wi-Fi.

## Set up
1. On the computer, run `python3 pip_locate.py --setup`. It makes `pip-speakers.json` and shows your key.
2. In `pip-speakers.json`, name each speaker and write where it stands in metres: `[right, back]` from any corner.
3. In the Arduino IDE, install "esp32 by Espressif" 4.0 or newer and open `PipEar/PipEar.ino`.
   Copy `config.example.h` to `config.h` and fill in your Wi-Fi, the key, the computer's address and this speaker's name.
4. Pick the board "ESP32 Dev Module" and Tools > Partition Scheme > "Huge APP", then upload. Repeat for each speaker.
5. Run `python3 pip_locate.py` and open the address it prints.

Keep `config.h` and `pip-speakers.json` private. Git ignores both.

## How accurate is it?
It judges distance from signal strength, which walls, furniture and people upset. These are simulated
results, with half of the guesses closer than this. Real homes may be worse.

| Ears | One 4 x 5 m room | Spread over a 12 x 9 m floor |
|---|---|---|
| 1 or 2 | nearest speaker only | nearest speaker only |
| 3 | 1.3 m | 2.6 m |
| 4 | 1.4 m | 2.3 m |
| 7 | 1.2 m | 1.8 m |
| Just guessing the middle | 1.8 m | 4.1 m |

So spread the ears around the property: several in one room add little. It places gadgets up to 2 m
outside the outermost ears, and anything farther away is drawn too close. It works on one floor at a time.

## What it can't hear
Wi-Fi-only and wired cameras, older (classic) Bluetooth gadgets, and anything switched off.
No gadgets on the map doesn't prove there are none.

## Privacy
The ears only listen. They scramble device addresses with your key before sending, and nothing leaves your
network. Gadgets that haven't been heard for 10 minutes are forgotten.

## Tests
`python3 -m unittest`

## Other Pip projects
- [Pip](https://github.com/teajayem420-source/claude-buddy-pip-ol-pal): the little cloud buddy himself
- [Pip-Landmark](https://github.com/teajayem420-source/pip-landmark): motion and soil sensor beacon

## Credit and licence
Everything here except `pip-gadgets.json` is licensed under
[Creative Commons Attribution 4.0](https://creativecommons.org/licenses/by/4.0/) (see `LICENSE`):
share and change it, but credit "Pip speaker" and link back to this project.

`pip-gadgets.json` comes from [SquachWatch-CYD](https://github.com/skizzophrenic/SquachWatch-CYD) by
skizzophrenic and the researchers it credits. It stays under their licence, GPL-3.0 (see `LICENSE-GPL-3.0`).
