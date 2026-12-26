# Pip, the little cloud buddy

A pixel-art cloud for your desktop, the Claude Code status line, Android, iPhone and an ESP32 watch.
By teajayem420-source and Claude, with gadget signatures from [SquachWatch-CYD](https://github.com/skizzophrenic/SquachWatch-CYD) by skizzophrenic. See **Credits and licence** at the end.

## All the Pip projects

Everything is here, one folder each. Every folder has its own README, except `buddy`, which is described below.

| Folder | What it is |
|---|---|
| [`buddy`](buddy) | Pip himself: desktop, status line, phone apps and watch |
| [`home-hub`](home-hub) | One web page for the thermostat and watering timer, with Pip on it |
| [`esp32-thermostat-3zone`](esp32-thermostat-3zone) | Thermostat for up to 3 zones, with a printable case |
| [`watering-timer`](watering-timer) | Four-zone watering timer that uses soil moisture, with a printable case |
| [`pip-landmark`](pip-landmark) | Outdoor motion guard and WiFi extender controller |
| [`pip-speaker`](pip-speaker) | ESP32 boards in your speakers that estimate where nearby Bluetooth gadgets are |
| [`bt-surround`](bt-surround) | Raspberry Pi box that plays surround sound on ordinary Bluetooth speakers |

**Licence:** everything is under the GNU GPL v3.0 (see [`LICENSE`](LICENSE)), except `pip-landmark` and `pip-speaker`,
which are under Creative Commons Attribution 4.0 apart from the gadget list in `pip-speaker` (GPL-3.0). Credits are in each folder and at the end of this page.

**Before you share your own copy,** keep your WiFi name, passwords and family details out of it.

## Pip

```text
PIP - the little cloud buddy
============================

Pip is a pixel-art cloud who lives on your desktop (Windows, Mac or Linux), in the Claude Code status
line, on your phone (Android app with a home-screen widget, or iPhone app with a widget), and optionally
on a Waveshare ESP32-S3 watch.


WHAT'S IN HERE
--------------
  Pip.apk                     The Android app (with home-screen widget)
  buddy\pip-widget.ps1        Windows desktop widget (click Pip for his menu)
  buddy\pip_desktop.py        Mac / Linux desktop widget (works on Windows too)
  buddy\statusline.ps1 / .py  Pip in the Claude Code status line (Windows / Mac and Linux)
  buddy\pip-guard.ps1 / pip_guard.py   Security checks (Windows / Mac and Linux)
  buddy\pip-blocker.ps1 / pip_blocker.py   Stops Claude running "download and run" commands
  buddy\install-mac-linux.sh  One-step install for Mac and Linux
  buddy\pip-phone.html        Pip's phone page (games, food, gas, outfits...) used everywhere
  buddy\pip-festive.json      Holiday outfits and dates   (+ pip-festive.ps1, pip_festive.py, make-watch-festive.ps1,
                              make-watch-data.py)
  buddy\pip-friends.ps1       Reads news from other widgets you allow (how it works: PIP-LINK.md)
  buddy\pip-music.ps1         Notices Spotify playing, so Pip can dance (Windows)
  buddy\pip-gadgets.json      What cameras, trackers, skimmers and hacker gadgets look like over the air
                              (from SquachWatch-CYD; rebuild with make-guard-gadgets.ps1)
  buddy\pip-ble.cs            Pip-Guard's Bluetooth listener (Windows compiles it by itself)
  buddy\pip-jokes.txt         Pip's jokes - add your own lines
  buddy\pip-q20.json          Pip's Q20 brain - he adds to it when you stump him
  buddy\pip-hangman.txt       Hangman words - add your own lines
  buddy\android\              Android app source (build-apk.ps1 rebuilds Pip.apk)
  buddy\ios\                  iPhone app + widget (Xcode project, see IPHONE below)
  buddy\watch\PipWatch\       Firmware for the Waveshare ESP32-S3-Touch-AMOLED-2.06 and round Touch-LCD-1.28 watches

Left out on purpose (Pip makes fresh ones on each computer): the home address, security
"known good" lists, settings, friends and their keys, jokes already told, gas prices and saved stories.


WINDOWS
-------
1. Copy the "buddy" folder to:   %USERPROFILE%\.claude\buddy

2. Start the desktop widget (paste into PowerShell):

     powershell -STA -WindowStyle Hidden -ExecutionPolicy Bypass -File "$HOME\.claude\buddy\pip-widget.ps1"

   To start Pip at every login, make a shortcut to that command in:
     %APPDATA%\Microsoft\Windows\Start Menu\Programs\Startup

3. (Optional) Pip in Claude Code. Add these to %USERPROFILE%\.claude\settings.json,
   replacing YOURNAME with your Windows user name:

     "statusLine": {
       "type": "command",
       "command": "powershell -NoProfile -ExecutionPolicy Bypass -File C:/Users/YOURNAME/.claude/buddy/statusline.ps1"
     },
     "hooks": {
       "PreToolUse": [
         {
           "matcher": "Bash|PowerShell",
           "hooks": [
             {
               "type": "command",
               "command": "powershell -NoProfile -ExecutionPolicy Bypass -File C:/Users/YOURNAME/.claude/buddy/pip-blocker.ps1",
               "timeout": 15
             }
           ]
         }
       ]
     }

4. Click Pip -> Set my location... to tell him your town or address
   (or let Windows location find you).


MAC AND LINUX
-------------
Needs Python 3 with tkinter 8.6 or newer.
  Mac: install Python from https://www.python.org/downloads/macos/ (free). Don't use Apple's
       built-in python3 (from xcode-select): its old window toolkit crashes on Ventura and newer.
       Homebrew also works:  brew install python python-tk
  Linux: sudo apt install python3 python3-tk   (Fedora: sudo dnf install python3-tkinter)
If Pip doesn't appear, look in ~/.claude/buddy/pip-desktop.log for what Python said.

1. Unzip Pip, open Terminal in the unzipped folder and run:

     sh buddy/install-mac-linux.sh

   It copies Pip to ~/.claude/buddy, asks before adding him to Claude Code (status line + blocker,
   with a backup of your settings), and starts desktop Pip.
2. Click Pip for his menu: jokes, Food nearby, Gas nearby, Games, Outfits, Backgrounds (with live
   weather), Guard, Set my location, and "Start Pip when I log in". Drag him to move him.
   Food, gas and games open Pip's full page in your browser (only this computer can see it).
3. Pip-Guard on a Mac checks the firewall, Gatekeeper, System Integrity Protection, FileVault,
   open or fake Wi-Fi, new Bluetooth devices, new LaunchAgents/LaunchDaemons and changes to Claude
   Code settings, shell profiles and SSH keys. On Linux: ufw/firewalld, SSH root login, Wi-Fi via
   NetworkManager, Bluetooth via bluetoothctl, autostart entries, systemd services and cron.
   Mac tip: the first Wi-Fi check may ask to allow Terminal/Python to see your location (macOS needs
   that to read Wi-Fi names). Saying no just skips the Wi-Fi name check.


ANDROID
-------
Pip.apk is Pip as a real Android app. He works anywhere, without the PC, using your phone's GPS for food, gas and live weather.
Copy it to your phone, open it, and allow installing from that source when Android asks.
His Guard button checks the phone itself: screen lock, security updates, USB debugging, root, apps that
can control the screen or read notifications, new apps (louder if not from an app store), open or fake Wi-Fi
and new Bluetooth devices. He only looks; he never changes anything.
He also listens for gadgets nearby (see GADGETS NEARBY below). Allow "Nearby devices" when he asks.

HOME-SCREEN WIDGET: long-press your home screen > Widgets > Pip, and drag him out. Open the Pip app
once so he can move in. The widget bobs and blinks, wears the outfit and background you picked in the
app, tells jokes right there (tap Joke, then Answer!), and growls with a red sky if Pip-Guard finds
something. Food, Gas, Games and Guard open the app at that page. He checks in every 30 minutes, and
straight away whenever you open the app.

To rebuild it after changes: buddy\android\build-apk.ps1 (needs Java and Android's command-line tools).


IPHONE (needs a Mac; free Apple ID is fine)
------------------------------------------
On a Mac with macOS Ventura you can use Xcode 15.2. It needs Ventura 13.5 or newer (free update in
System Settings > General > Software Update).

IMPORTANT: Xcode 15 can install apps on iPhones running iOS 17 or older. If your iPhone is on
iOS 18 or newer, Xcode 15 will say the iPhone isn't supported; you'd need a Mac that can run
macOS Sonoma for Xcode 16. Until then, use the PHONE (web) way below.

1. Get Xcode 15.2: sign in at https://developer.apple.com/download/all with your Apple ID
   (free), search "Xcode 15.2", download, unzip and drag Xcode into Applications. Open it once.
2. Install Homebrew from https://brew.sh, then in Terminal:   brew install xcodegen
3. In Terminal, go to the unzipped buddy/ios folder and run:
       python3 make_page.py        (refreshes the app's page and the widget's outfits and jokes)
       xcodegen generate
       open Pip.xcodeproj
4. In Xcode: Settings > Accounts > + > Apple ID (your free one).
   Click the blue "Pip" project > target "Pip" > Signing & Capabilities > Team: "(Your name) (Personal Team)".
   Do the same for the target "PipWidget". If Xcode says the bundle ID isn't available, change
   "yourname" in project.yml to something only you'd use and run  xcodegen generate  again.
5. On the iPhone: Settings > Privacy & Security > Developer Mode > On (it restarts).
   Plug the iPhone into the Mac, pick it at the top of Xcode, and press the Play button.
6. The first time, the iPhone says "Untrusted Developer": Settings > General >
   VPN & Device Management > your Apple ID > Trust.
7. Widget: long-press the home screen > + > Pip. Long-press the widget > Edit Widget to pick his
   outfit and background (including live weather). The medium size has Joke, Food, Gas and Games buttons.

With a free Apple ID the app stops opening after 7 days: plug in the iPhone and press Play in Xcode
again (your games and stories are kept). Free accounts also can't share settings between an app
and its widget, so the widget has its own outfit/background choice and its own joke list.
iPhones don't let apps inspect other apps or settings, so Pip-Guard isn't available on iPhone.


PHONE (any phone, through the Windows PC)
-----------------------------------------
1. Click Pip -> Phone link... and choose Yes. If Windows asks about PowerShell on
   private networks, choose Allow.
2. On your phone (same Wi-Fi), open the address it shows, like http://192.168.1.20:4211
   and type the 6-digit pairing code.
3. Share -> Add to Home Screen (iPhone) or menu -> Add to Home screen (Android).
It works while you're on home Wi-Fi and the PC is on. Its Guard button shows the PC's Pip-Guard results.
Turn it off any time from the same Phone link... window.


WATCH (optional)
----------------
1. Install the Arduino IDE, the "esp32" boards package (Espressif) and the
   "GFX Library for Arduino" library.
2. Open buddy\watch\PipWatch\config.h. Set PIP_BOARD to your watch (206 = AMOLED 2.06, 128 = round 1.28)
   and fill in your Wi-Fi name, password and time zone. (Or put those three #defines in a file called
   wifi-private.h beside it: it wins over config.h and is left out of exports.)
3. Open PipWatch.ino, pick the board "ESP32S3 Dev Module" with Flash Size 16MB,
   Partition Scheme "16M Flash (3MB APP/9.9MB FATFS)" and upload. PSRAM: "OPI PSRAM" for the 2.06
   (also turn on USB CDC On Boot), "QSPI PSRAM" for the 1.28.
   After editing pip-festive.json, run make-watch-festive.ps1 and upload again.
   After editing Pip's jokes, words, Q20 or outfits, run make-watch-data.py as well.
4. The watch listens for Pip's mood from the Claude Code status line on Windows, Mac and Linux.

THE AMOLED 2.06 WATCH is the full Pip. (This version is new: please report anything odd.)
  Tap Pip for his menu: jokes, all the games, food, gas, outfits, colours, backgrounds, friends, Guard,
  gadgets, saved stories and settings. Drag to scroll; swipe right or tap Back to go back.
  Wi-Fi: Settings > Wi-Fi (you can type the password on the watch, so config.h can stay as it is).
  Link to Windows Pip: Pip menu > Phone link on the PC, then Settings > Link to my PC on the watch, and type
  the 6-digit code. Friends' news, food, gas, live weather, the Guard report, the PC's gadget list and
  Spotify dancing come over that link. Outfits, colours and backgrounds then change in both places.
  Only on the PC, on purpose: Guard on/off, marking changes as safe, and adding or allowing friends.
  Press BOOT: gadgets, or back. Hold BOOT for a second: SCAN <-> HOME.
  Gadget radar (Gadgets > Radar): the 180 degrees ahead of you. Hold still for a second, tap Find directions,
  turn to your left, then slowly to your right, with the watch out in front so your body blocks what's behind.
  Distances are a rough range and directions a wide arc: walls, pockets and people all muffle the signal.
  Tap a gadget to hunt it (warmer / colder).

THE ROUND 1.28 WATCH shows Pip, his moods, the clock and the gadget log.
  Press BOOT (or tap): Pip <-> log. Hold BOOT for a second: SCAN <-> HOME.

GADGET DETECTOR (both): when the watch finds one of the GADGETS NEARBY, Pip jumps up with a "!" and says what.
  HOME (the start) stays on your Wi-Fi and hears Bluetooth and your Wi-Fi's channel. SCAN hops every Wi-Fi
  channel and hears much more, but leaves your Wi-Fi (so nothing from the PC). The watch remembers your
  choice. Trackers and doorbells are logged quietly.


USING PIP
---------
Click or tap Pip:  Food nearby, Gas nearby (with prices you've seen), Tell me a joke,
Games (One-word story, Q20, Hangman, Haiku & poems, Dice, Letters, Magic, Yacht, 10,000), Outfits, Backgrounds (including live weather),
Guard. Drag him to move him.

COLOURS (in Outfits): Pip has buddies in other colours. Pick Pip (his natural mint green), Sumo (a big
fluffy white cloud), Rick (red), Hip (orange), Zip (yellow), Sip (blue), Kip (indigo), Steve (violet) or
Dave (rainbow stripes). Every outfit fits every one of them. On Windows and Mac/Linux: Pip -> Outfits ->
Colours. iPhone widget: Edit Widget -> Colour. Names and hellos live in pip-festive.json under "skins".

FRIENDS (other widgets, like the watering timer; Windows, Mac and Linux)
Both sides must allow it: turn on sharing in the other widget and copy its Pip key, then Pip -> Friends ->
Add a friend. Pip reads its news (every 20 seconds on Windows, once a minute on Mac and Linux) and can't
control it. Windows Pip says news as soon as it changes and keeps cycling through his friends' latest news
when he isn't busy. Untick Allowed to stop.
A widget needs to support Pip link first: see PIP-LINK.md. Keys stay in pip-friends.json on this computer.

HOME HUB (optional, a separate project that isn't in this zip)
If you run the home hub on the same PC as Windows Pip, the hub's Pip copies his colour, outfit and
background by itself. For house news on the desktop: open the hub, sign in as a thermostat admin, choose
Share with Pip, and enter the address and key it shows in Pip -> Friends -> Add a friend. News only
updates while someone who is signed in has the hub page showing on a screen.

ROCK OUT TO SPOTIFY (Windows; off until you tick Pip -> Rock out to Spotify)
While Spotify plays, Pip puts on headphones, dances on a stage with spotlights, music notes and an
equalizer, and shows the song. If the sound comes out of this PC, he hops on the beat and the bars follow
how loud it is. If it plays on another device (a Jam on your phone or a speaker), he keeps his own beat.
He reads only the Spotify window's title and its volume level on this PC: no account, nothing sent anywhere.
The Spotify app must be open on this PC.

GUARD ON WINDOWS: Pip -> Guard -> Mark changes as safe tells Pip you recognise the recent changes. It also
clears threats Defender has already caught, so look at Windows Security > Protection history first. New
threats still show, and so does Defender or the firewall being off.

GADGETS NEARBY (Pip-Guard on Windows and Android, and the watch)
Pip listens to Wi-Fi and Bluetooth for: Flock plate cameras and other plate readers, police body cameras,
camera glasses (Ray-Ban Meta, Snap), card skimmers, gunshot microphones, drones (Remote ID), hidden and
doorbell cameras, AirTags and other tracker tags, hacker gadgets (Flipper Zero, Pwnagotchi, WiFi Pineapple)
and, on the watch, fake Wi-Fi and floods that knock devices off Wi-Fi. He only listens: nothing is sent to them.
Whatever is around the first time counts as known (your own doorbell, speakers and boards), and Mark changes
as safe adds anything new you recognise. Trackers are listed but never raised, because their addresses change
every few minutes; matches that only name a chip maker (like the ESP32 in your own gadgets) are listed too.
What each gadget looks like over the air comes from SquachWatch-CYD (see CREDITS).
Mac and Linux: pip_guard.py does the same. Linux uses nmcli and bluetoothctl. A Mac only shows Wi-Fi names to
scripts (no maker addresses), and its Bluetooth check needs:  pip3 install pyobjc-framework-CoreBluetooth

GADGETS TAB: lists every gadget Pip heard in the last hour, strongest signal first, with its signal (bars and
dBm: closer to 0 means closer) and when it last broadcast. Faded rows weren't heard in the latest listen.
Refresh makes Pip listen again now (about 5 seconds on a phone, 10-20 on a computer); otherwise he listens
every 2 minutes while Guard is on. Where to find it:
  Windows       Pip menu > Guard > Gadgets nearby...   (and the Gadgets button on the phone link page)
  Mac, Linux    Pip menu > Guard > Gadgets nearby...   (opens Pip's page in your browser)
  Android       the Gadgets button in the Pip app
  Watch         press BOOT for its list; the AMOLED 2.06 also has a radar
Pip keeps this hour-long list only on that device (pip-gadgets-seen.json on a computer).

Phone as a house listener (Android app 1.9, Windows Pip): Gadgets > Link to my PC, then enter the address and code
from Pip's menu > Phone link. While the app is open on that Wi-Fi, the phone sends your PC the gadgets it heard in the
last hour, with their addresses. The PC keeps them in pip-phone-gadgets.json; the house list has no addresses in it.

DICE GAMES (in Games; on Windows: Games -> Dice, Letters, Magic, Yacht & 10,000..., which opens in your browser)
  Dice      Tap d4, d6, d8, d10, d12, d20 or d100 to fill the tray (up to 6, any mix), add or take away a
            number, and roll. Pip cheers a natural 20.
  Letters   Two 12-sided letter dice (A-L and M-Z, without Q and X). Tap Letters in the Dice screen.
  Magic     Ask a yes-or-no question and shake the 20-sided answer die (10 yes, 5 maybe, 5 no sides).
  Yacht     Five dice, three rolls a turn, 13 boxes to fill. Up to 6 players; Pip can take a seat.
  10,000    Six dice: keep scoring dice, roll the rest, bank before you bust. 500 to get on the board.
            Up to 6 players; Pip can take a seat. Rules are under "How to score" in each game.

CREDITS AND LICENCE
-------------------
Pip was dreamed up by teajayem420-source (github.com/teajayem420-source) and built with Claude, Anthropic's
AI, which also gave him his name.

The gadget detector uses the signature tables of SquachWatch-CYD by skizzophrenic
(https://github.com/skizzophrenic/SquachWatch-CYD), licensed GPL-3.0, and the research it credits: Flock
Safety work by @NitekryDPaul, DeFlockJoplin and colonelpanichacks (flock-you, OUI-SPY), camera and glasses
makers from MaxIntel Scout by Ned Walsch, AirTag patterns from nyanBOX by jbohack, and the open detectors
listed in its docs/DETECTIONS.md. The copied files are buddy\watch\PipWatch\signatures.cpp, signatures.h and
state.h (and pip-gadgets.json, made from them). Pip's own drawings, words and scanning code are his own:
Squachy and SquachWatch's art aren't used.

Because Pip includes GPL-3.0 code, Pip as a whole is shared under the GNU General Public License v3.0
(buddy\watch\PipWatch\LICENSE-GPL-3.0.txt). You may use, change and share him, as long as you share your
changes under the same licence and keep these credits.
```
