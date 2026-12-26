# Pip link, version 1

How any widget can share its news with Pip. Pip only reads: this link must never change or control anything.

## Both sides say yes

1. **The widget:** sharing is off by default. When its owner turns it on, it makes a random key used only
   for this (16 to 128 letters, digits, `_` or `-`) and shows it. Never reuse a password or a key that can control things.
2. **Pip:** the owner picks Friends > Add a friend, enters the widget's address and key, and allows it.

Either side can stop at any time. The widget turns sharing off and throws the key away; Pip unticks the friend.
Pip's own mood is sent only if "Share Pip's mood" is ticked for that friend.

## Request (about every 20 seconds on Windows, once a minute on Mac and Linux)

    GET /pip-link HTTP/1.1
    X-Pip-Key: <the key>
    X-Pip-Mood: sunny        (only if sharing is ticked; treat it as untrusted text)

Plain HTTP on this computer or a private IPv4 network. Pip refuses internet addresses and does not follow redirects.
Anyone else on that network could see the key, so it must only ever unlock this read-only news.

## Answer

- `200` with JSON, at most 4096 bytes: `{"pip":1,"on":true,"say":"Zone 1 is thirsty (28%)"}`
- `{"pip":1,"on":false}`: sharing is paused.
- `401` or `403`: not allowed. Pip unticks the friend and stops asking.

`say` is plain text of up to 120 characters. Pip announces it when it changes, so leave out fast-changing numbers.
Compare keys in constant time, do not send CORS headers, and answer GET only.

## Gadgets (optional)

A widget with a radio can also answer `GET /pip-gadgets`, with the same key, about once a minute: what cameras,
trackers and other gadgets it heard in the last hour. Read-only news, like the rest. `404` means it has no detector.

    {"pip":1,"on":true,"crashed":false,"gadgets":[{"mac":"AA:BB:CC:DD:EE:FF","type":"AIRTAG","what":"Find My",
      "conf":"HIGH","ble":true,"rssi":-61,"age":12,"first":900}]}

At most 16384 bytes. `age` and `first` are seconds since it was last and first heard. `on` is false while it is not
listening. Desktop Pip (Windows) joins these with what the PC hears in `pip-house.json`, without the addresses, for
the Home hub and the watch.
