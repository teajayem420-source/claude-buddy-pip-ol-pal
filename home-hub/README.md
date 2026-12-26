# Home hub

One page of widgets for the thermostat and the watering timer, with Pip. Neither board needs new firmware.

## Start it

It starts by itself when you sign in to Windows (Task Scheduler, task **Home Hub**), or double-click
`Start Home Hub.cmd`. Keep its window open (minimized is fine). Then, on any
device on your home Wi-Fi, open http://hub.local/ (type the `http://`), or the number address the
window shows. This computer has to be on and awake. The boards keep running by themselves without it.

`http://hub.home.local/` is answered too, but Windows does not look up two-part names by itself,
and phones vary.

## People

Everyone signs in with their own thermostat account (Dad, Mom, Kid1, Kid2, or anyone added there),
plus the watering page password. Accounts and passwords stay on the thermostat: adding, removing or
resetting someone there applies here at once. The hub never stores passwords.

Each person's widget layout is kept in `data\layouts.json` and follows them to every device they
sign in on. Admins also see a People widget.

## Desktop Pip

- Desktop Pip leads. The hub's Pip copies its colour, outfit and background within about 10 seconds,
  dances on a stage when it rocks out to Spotify (showing the song), and repeats what it says, from
  `buddy\pip-now.json`. Anyone on the home Wi-Fi who opens the hub can see the song title.
  While it dances, the page flips through the widgets beside Pip, one every 8 seconds. Touching,
  typing or scrolling stops that for a minute; it also stops while editing widgets. A real
  holiday wins over the picked outfit, and trouble wins over the background and the dancing. The Live weather
  background is not copied: the hub has no outdoor weather, so it shows its own scenes.
- **Share with Pip** (anyone signed in, bottom of the page) makes a key for desktop Pip: Friends > Add a friend,
  address `hub.local`. The key only reads one line of house news. The hub cannot ask the boards by
  itself, so Pip hears news only while someone signed in to both boards has the page open and in view.
- **Stop sharing** erases the key, which is kept in `data\pip-link.json`.

## Its own ESP32 (later)

`HomeHub` holds the same hub as firmware for a spare ESP32-S3. **It has no desktop Pip link, and has not been compiled or tested
yet.** Run `make-web-files.ps1` after any change to `web\` before building it. Do not run it and
this computer's hub at the same time: they use the same name.

## Widgets

- **Edit widgets** moves and hides them. Your layout follows your thermostat account.
- Widgets appear for what is fitted, so the heat pump shows up once it is enabled in the thermostat.
- **More** on a widget opens the rest of its readings and settings, to look at only. Anything a board sends
  that the page has no words for shows up by itself: under More, or in a **New readings** widget. Fields named
  like a password, key or token are never shown.
- **Last 24 hours** draws each zone's temperature, target and running times from the thermostat's own
  history. Point, touch or use the arrow keys to read a moment. It starts again when the thermostat restarts.
- Turning on heat needs a second tap.
- Pip shows trouble first, then what is running. Outfits come from `buddy\pip-festive.json`.
- Everything else (Wi-Fi, users, emergency shutdown, zone schedules, calibration) is on each
  board's own page, linked at the bottom.

## Gadgets nearby

- The thermostat and the watering timer quietly listen for cameras, trackers and similar gadgets. Nothing shows on
  the boards themselves: only here, and on Pip's watch (Gadgets > House hears).
- Desktop Pip asks both boards once a minute, adds what this PC heard, and writes `buddy\pip-house.json`, which the
  hub reads. So Pip has to be running, with both boards allowed under Friends. Only people signed in see the list.
- Each gadget shows where it sounds strongest. Trackers change their identity, so one can show up more than once.

## If a board shows Offline

Check that it has power and is on your Wi-Fi. If its name does not work, start the hub with its
number address, which your router can reserve for it:

    powershell -ExecutionPolicy Bypass -File hub.ps1 -Watering 192.168.0.50

## Safety

- Home Wi-Fi only. It uses plain HTTP, so do not port-forward it.
- Software is not a safety device. The stove still needs its own high-limit switch.

## Test without real equipment

Run `tests\fake-boards.ps1`, then the `hub.ps1` command at the top of that file.
