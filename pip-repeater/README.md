# Pip repeater

A small plug-in board that carries the house Wi-Fi further, so the watering timer in the greenhouse can get online.
It also runs Pip's quiet gadget detector. Several of them make a mesh.

**Status:** it builds, and its joining rules pass their tests. It hasn't run on a real board yet.

![How it fits together](pip-mesh.png)

## Why a second board and not the timer

- A repeater can only pass on a signal it hears, so it belongs between the house and the greenhouse. The timer is at the far end.
- Espressif does not support receiving ESP-NOW, which option 4 soil probes use, while one board shares Wi-Fi **and** uses
  Bluetooth ([their table](https://docs.espressif.com/projects/esp-idf/en/v5.5.6/esp32s3/api-guides/coexist.html)).
  The timer needs to hear the probes, so it stays as it is.

## Parts and wiring

| Part | Notes |
|---|---|
| Seeed XIAO **ESP32S3** | Best choice: it uses a plug-on antenna. Other XIAO models, such as the C3 and C6, are not supported yet. |
| Its 2.4 GHz antenna | A small one comes with the board. A bigger one needs the same U.FL (IPEX) plug, 2.4 GHz and 50 ohms. |
| USB-C cable and a 5 V USB plug, 1 A or more | One plug per repeater |
| Dry box, if it can get damp | Plastic. Metal blocks Wi-Fi. |

1. With the power off, set one side of the antenna's plug into the board's small round connector,
   then press the other side down. Don't push or pull it straight. **Fit it before powering on.**
   A 2.4 GHz antenna only: a LoRa one looks the same but is for another frequency.
2. Plug the USB-C cable into the board and the USB plug into the outlet. **That is all the wiring.** Nothing goes to the timer.
3. Keep the antenna upright, at least a few centimetres from metal, wires and the power plug.

A Waveshare ESP32-S3 Mini (the timer's board) also works, with less reach: its antenna is built in, and there is no
connector to add another.

## Load the software

1. On the PC, in this folder: `.\setup.ps1 -Number 1 -TimerMac 'AA:BB:CC:DD:EE:FF' -Xiao`, with the timer's own Wi-Fi address.
   It copies the Wi-Fi name and password from the timer's `config.h`, without showing them. Leave out `-Xiao` for a Mini.
   **Use a different number, 1 to 15, on every repeater.**
2. In Arduino IDE, with "esp32 by Espressif" 4.0, open `PipRepeater/PipRepeater.ino` and choose the board:
   - **XIAO_ESP32S3**, Partition Scheme "Default with spiffs (3MB APP/1.5MB SPIFFS)"
   - or **Waveshare ESP32-S3-Zero**, Partition Scheme "Minimal SPIFFS (1.9MB APP with OTA)"
3. Upload by USB. Later changes need USB too.

## Find the right outlet

Plug it in about halfway to the greenhouse and look at its light:

| Light | Meaning |
|---|---|
| Slow, even blinking | Still looking for Wi-Fi. If it never stops, move it closer to the house. |
| 1 to 4 quick blinks, then a pause | It is sharing. More blinks mean a stronger signal **from the house**. Aim for 3 or 4. |
| Soft glow between the blinks | The watering timer is on it, or on a repeater beyond it |

Then restart the timer so it looks for Wi-Fi again. The repeater's page, `http://pip-repeater-1.local:8081/` (user `admin`,
the timer's page password), shows both signals: from the house, and from the timer.

## How it behaves

- **Nothing else needs changing.** It offers the same Wi-Fi name and password as the house.
- **`http://watering.local/` keeps working** from the house: the repeater answers to that name and passes port 80 on to the
  timer. A saved number address for the timer must change to the *repeater's* address.
  If you reserve an address in the router, reserve it for the repeater.
- **Mesh:** a repeater that can't hear the house well joins another repeater, up to 4 in a row. If one goes off, the
  others look for another way, which takes a minute or two. Each step roughly halves the speed.
- Up to 8 devices on each. It is meant for gadgets, not for video.
- **Phones may join it too.** They get the internet and can open house devices by number, but `.local` names in the house
  don't carry through. The same goes for any gadget that finds the hub or Pip by name.
- Option 4 soil probes still talk straight to the timer. They find its channel again if it changes.
- **Gadget detector:** the same as in the timer. Bluetooth takes turns with Wi-Fi on one antenna, which Espressif
  rates as working but not steady while sharing. If the timer drops out, set `GADGET_LISTEN` to 0 in `gadget_listen.h`.
- **Pip:** press **Share with Pip** on its page, then in Pip choose Friends > Add a friend, with the address and key shown.
  Repeaters further out are on the same address, with their own port: 8082 for number 2, and so on.

## The whole Pip mesh

Everything with the house Wi-Fi details can join through a repeater. Only boards that are always plugged in should relay.

| Device | In the mesh | Relays? |
|---|---|---|
| Pip repeaters | Wi-Fi | **Yes** |
| Watering timer | Wi-Fi, through a repeater | No. It hears the soil probes by radio |
| Thermostat, home hub, PC | House Wi-Fi | No |
| Speaker ears | Wi-Fi, through a repeater if needed | No. They listen for Bluetooth |
| Watch, phone | Wi-Fi, wherever they are | No, they run on batteries |
| Soil probes (Landmarks) | Send to the timer, by Wi-Fi or radio | No, they sleep to save power |
| Heltec V3 boards | Meshtastic (LoRa) | Yes, but only small messages |

### Next piece, not built yet: long range with Meshtastic

LoRa reaches much further than Wi-Fi, but is far too slow for Wi-Fi traffic or the timer's page. It suits a short
line such as "Zone 1 is thirsty", even when the Wi-Fi is down. The plan:

- One Heltec WiFi LoRa 32 V3 with Meshtastic at the greenhouse, wired to the repeater's serial pins, and one at the
  house, plugged into the PC or hub.
- Both use the **same preset as your other nodes (Medium Slow)**, plus a private channel of their own with its own key.
  Meshtastic's [serial module](https://meshtastic.org/docs/configuration/module/serial/) in Simple mode uses a channel
  that must be named `serial`. Your other nodes need no change: they can pass the messages on without reading them.
- Pip sends only when something changes, and rarely, because everyone nearby shares the airtime.
- **Always fit a V3's LoRa antenna before powering it.** Transmitting without one can damage its radio.

## Tests

    powershell -ExecutionPolicy Bypass -File tests\run-tests.ps1

## Licence

GNU GPL v3.0, like the rest of Pip. `signatures.*` and `gadget_types.h` come from SquachWatch-CYD by skizzophrenic
(`PipRepeater/LICENSE-GPL-3.0.txt`). `gadget_listen.*` is the same file as in the watering timer.
