PIP - the little cloud buddy
============================

Pip is a pixel-art cloud who lives on your desktop (Windows, Mac or Linux), in the Claude Code status
line, on your phone (Android app with a home-screen widget, or iPhone app with a widget), and optionally
on a Waveshare ESP32-S3 round watch.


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
  buddy\pip-festive.json      Holiday outfits and dates   (+ pip-festive.ps1, pip_festive.py, make-watch-festive.ps1)
  buddy\pip-friends.ps1       Reads news from other widgets you allow (how it works: PIP-LINK.md)
  buddy\pip-music.ps1         Notices Spotify playing, so Pip can dance (Windows)
  buddy\pip-jokes.txt         Pip's jokes - add your own lines
  buddy\pip-q20.json          Pip's Q20 brain - he adds to it when you stump him
  buddy\pip-hangman.txt       Hangman words - add your own lines
  buddy\android\              Android app source (build-apk.ps1 rebuilds Pip.apk)
  buddy\ios\                  iPhone app + widget (Xcode project, see IPHONE below)
  buddy\watch\PipWatch\       Firmware for the Waveshare ESP32-S3-Touch-LCD-1.28 watch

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
2. Open buddy\watch\PipWatch\config.h and fill in your Wi-Fi name, password and time zone.
3. Open PipWatch.ino, pick the board "ESP32S3 Dev Module" and upload.
   After editing pip-festive.json, run make-watch-festive.ps1 and upload again.
   The watch listens for Pip's mood from the Claude Code status line on Windows, Mac and Linux.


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
Add a friend. Pip reads its news once a minute and can't control it. Untick Allowed to stop.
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

DICE GAMES (in Games; on Windows: Games -> Dice, Letters, Magic, Yacht & 10,000..., which opens in your browser)
  Dice      Tap d4, d6, d8, d10, d12, d20 or d100 to fill the tray (up to 6, any mix), add or take away a
            number, and roll. Pip cheers a natural 20.
  Letters   Two 12-sided letter dice (A-L and M-Z, without Q and X). Tap Letters in the Dice screen.
  Magic     Ask a yes-or-no question and shake the 20-sided answer die (10 yes, 5 maybe, 5 no sides).
  Yacht     Five dice, three rolls a turn, 13 boxes to fill. Up to 6 players; Pip can take a seat.
  10,000    Six dice: keep scoring dice, roll the rest, bank before you bust. 500 to get on the board.
            Up to 6 players; Pip can take a seat. Rules are under "How to score" in each game.
