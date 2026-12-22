#!/usr/bin/env python3
"""Pip, the little cloud buddy, as a desktop widget for macOS, Linux and Windows.

Run:  python3 ~/.claude/buddy/pip_desktop.py
Needs only Python 3.8+ with tkinter (built in on most systems; on Linux: sudo apt install python3-tk,
on a Mac with Homebrew Python: brew install python-tk).

Click Pip for his menu, drag him to move him. Food, gas, games and poems open Pip's full page
in your web browser (served only to this computer, at http://127.0.0.1:4213).
"""
import datetime
import hashlib
import http.client
import http.server
import ipaddress
import json
import math
import os
import platform
import random
import re
import socket
import struct
import subprocess
import sys
import threading
import time
import urllib.parse
import urllib.request
import uuid
import wave
import webbrowser

try:
    import tkinter as tk
    from tkinter import messagebox, simpledialog
except ImportError:
    tk = None   # only the --snapshot test works without it

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
from pip_festive import festive_today  # noqa: E402
SYSTEM = platform.system()          # 'Darwin', 'Linux' or 'Windows'
P = 5                               # screen pixels per art pixel
PAGE_PORT = 4213                    # Pip's full page, for this computer only
UDP_PORT = 4210                     # moods from the Claude Code status line
UA = "PipBuddy/1.0 (desktop widget)"


def path(name):
    return os.path.join(HERE, name)


def read_json(name, default):
    try:
        with open(path(name), encoding="utf-8-sig") as f:
            return json.load(f)
    except Exception:
        return default


def write_json(name, data):
    try:
        with open(path(name), "w", encoding="utf-8") as f:
            json.dump(data, f, indent=2)
    except Exception:
        pass


def fetch_json(url, timeout=15):
    req = urllib.request.Request(url, headers={"User-Agent": UA, "Accept": "application/json"})
    with urllib.request.urlopen(req, timeout=timeout) as r:
        return json.loads(r.read().decode("utf-8"))


# ---------------------------------------------------------------- pixel art (same as desktop, phone and watch)
GW, GH, OX, OY, HZ = 32, 26, 5, 4, 23
D = "#2b5d46"
SK = {"n": ["#6cc79a", "#4fa87e", "#93dcb7"], "rain": ["#86b7b4", "#628f8d", "#a8d0cd"], "storm": ["#5e7f78", "#435e58", "#7a9a92"]}
SC = {
    "day": [["#9fd8f5", "#b8e3f8", "#d2eef9"], ["#7cc46b", "#5aa64f", "#4a8f42"]],
    "sunny": [["#7fcbf5", "#a6dcf8", "#ffe8a3"], ["#86cf6f", "#5aa64f", "#4a8f42"]],
    "night": [["#1d2747", "#26315a", "#313d6b"], ["#2f5a43", "#24402f", "#1c3326"]],
    "rain": [["#76838f", "#8a96a1", "#9fa9b3"], ["#6c8a74", "#5f7d68", "#4e6a57"]],
    "storm": [["#343b4e", "#3f475b", "#4b5468"], ["#4a5f52", "#3d5246", "#30443a"]],
    "rainbow": [["#a9dcf2", "#c6e8f5", "#e3f3f8"], ["#7cc46b", "#5aa64f", "#4a8f42"]],
    "alert": [["#4a2238", "#6b2d3f", "#8f3d45"], ["#5a4a3a", "#463a30", "#372d25"]],
    "cloudy": [["#a8b8c8", "#b8c6d4", "#c8d4de"], ["#7cb46b", "#5a9a4f", "#4a8442"]],
    "snow": [["#b8c4d6", "#cdd6e3", "#e2e8f0"], ["#f4f8fb", "#e2e8ef", "#c8d2dc"]],
    "sunset": [["#5a3a7a", "#c8607a", "#f2a060"], ["#4a6a4a", "#3a5a3a", "#2a4a2a"]],
    "fog": [["#c8ccd0", "#d4d8dc", "#e0e3e6"], ["#9aa8a0", "#8a988f", "#7a887f"]],
    "beach": [["#7fcbf5", "#a6dcf8", "#cdeefa"], ["#f2dca0", "#e8cc88", "#d8b870"]],
    "space": [["#0b0d1a", "#111530", "#181c3a"], ["#5a5a6a", "#45455a", "#33334a"]],
}
BACKGROUNDS = [("auto", "Auto (follows Pip's mood)"), ("live", "Live weather where I am"), ("day", "Day"), ("sunny", "Sunny"),
               ("cloudy", "Cloudy"), ("night", "Night"), ("sunset", "Sunset"), ("rain", "Rain"), ("storm", "Storm"),
               ("snow", "Snow"), ("fog", "Fog"), ("rainbow", "Rainbow"), ("beach", "Beach"), ("space", "Space")]
CIRC = [(11, 9, 6.2), (5.5, 11, 4.3), (16.5, 11, 4.3), (14, 6, 4.2), (8, 6.5, 3.6)]
M = [[y <= 14 and any((x + .5 - cx) ** 2 + (y + .5 - cy) ** 2 <= r * r for cx, cy, r in CIRC) for x in range(22)] for y in range(16)]


def in_m(x, y):
    return 0 <= y < 16 and 0 <= x < 22 and M[y][x]


E = {"n": [7, 9, 8, 9, 7, 10, 8, 10, 13, 9, 14, 9, 13, 10, 14, 10], "blink": [7, 10, 8, 10, 13, 10, 14, 10],
     "wink": [7, 9, 8, 9, 7, 10, 8, 10, 13, 10, 14, 10], "happy": [7, 9, 8, 9, 6, 10, 9, 10, 13, 9, 14, 9, 12, 10, 15, 10],
     "xx": [7, 8, 8, 9, 7, 10, 14, 8, 13, 9, 14, 10]}
MO = {"flat": [10, 12, 11, 12, 12, 12], "smile": [9, 11, 13, 11, 10, 12, 11, 12, 12, 12], "open": [10, 12, 11, 12, 12, 12, 10, 13, 12, 13],
      "frown": [10, 12, 11, 12, 12, 12, 9, 13, 13, 13], "tiny": [11, 12],
      "growl": [9, 12, 10, 12, 11, 12, 12, 12, 13, 12, 9, 13, 10, 13, 11, 13, 12, 13, 13, 13]}
FEET = [7, 15, 8, 15, 13, 15, 14, 15]
STARS = [9, 3, 14, 1, 19, 4, 28, 2, 30, 8, 6, 8, 12, 10, 23, 9, 3, 13, 29, 14]
TW = [3, 3, 9, 1, 27, 2, 29, 8, 2, 12, 30, 15, 24, 0, 6, 6, 28, 20, 1, 19, 15, 0, 20, 2]
CALM = ("idle", "blink", "wink", "curious", "drift", "sunny", "big")


def mix_hex(a, b, t):
    return "#" + "".join("%02x" % round(int(a[i:i + 2], 16) * (1 - t) + int(b[i:i + 2], 16) * t) for i in (0, 2, 4))


def skin_cell(sk, m, shade, y):
    """Colour of one body cell for a colour from "skins" in pip-festive.json (shade 0 body, 1 edge, 2 highlight)."""
    if sk.get("stripes"):
        base = sk["stripes"][min(5, max(0, (y - 1) * 6 // 14))]
        c = mix_hex(base, "000000", .22)[1:] if shade == 1 else mix_hex(base, "ffffff", .45)[1:] if shade == 2 else base
    else:
        c = sk["under"] if shade == 0 and sk.get("under") and y >= 12 else sk["body"][shade]
    if m == "rain":
        return mix_hex(c, "8a9aa4", .5)
    if m == "storm":
        return mix_hex(c, "4a5a60", .55)
    return "#" + c


def render(m, f, fest=None, ev=None, bg=None, skin=None):
    """Returns a 26x32 grid of colours. fest = {'sky', 'worn'}, ev = the festive event (outfit art), bg = background scene,
    skin = Pip's colour (an entry of "skins" in pip-festive.json) or None for his natural mint green."""
    g = [[None] * GW for _ in range(GH)]

    def px(x, y, c):
        if 0 <= x < GW and 0 <= y < GH:
            g[y][x] = c

    def cells(x, y, w, h, c):
        for yy in range(y, y + h):
            for xx in range(x, x + w):
                px(xx, yy, c)

    def shape(a, ox, oy, c):
        for i in range(0, len(a), 2):
            px(a[i] + ox, a[i + 1] + oy, c)

    calm = m in CALM
    scene = {"sunny": "sunny", "big": "sunny", "sleepy": "night", "rain": "rain", "storm": "storm", "rainbow": "rainbow", "guard": "alert"}.get(m, "day")
    if fest and not fest.get("worn") and calm:
        scene = {"night": "night", "sunny": "sunny"}.get(fest.get("sky"), "day")
    if bg in SC and (calm or m == "sleepy"):
        scene = bg
    sky, gr = SC[scene]
    band = math.ceil(HZ / 3)
    for i in range(3):
        cells(0, i * band, GW, min(band, HZ - i * band), sky[i])
    cells(0, HZ, GW, 1, gr[0])
    cells(0, HZ + 1, GW, GH - HZ - 1, gr[1])
    for x in (2, 9, 17, 25, 30):
        px(x, HZ - 1, gr[0])
        px(x + 1, HZ + 2, gr[2])

    def cloudlet(x, y, c):
        for a, b in ((1, 0), (2, 0), (3, 0), (0, 1), (1, 1), (2, 1), (3, 1), (4, 1)):
            px(x + a, y + b, c)

    if scene in ("day", "sunny", "rainbow", "beach"):
        cloudlet((f // 4 + 3) % 40 - 6, 2, "#f4fbff")
        cloudlet((f // 6 + 22) % 40 - 6, 8, "#eaf6fb")
    if scene == "cloudy":
        for x, y, s in ((3, 1, 4), (22, 3, 6), (12, 7, 5), (28, 10, 3)):
            cloudlet((f // s + x) % 40 - 6, y, "#e4e9ee")
            cloudlet((f // s + x + 3) % 40 - 6, y + 1, "#d2d9e0")
    if scene == "night":
        for i in range(0, len(STARS), 2):
            if (f + i) % 5:
                px(STARS[i], STARS[i + 1], "#fff6c8")
    if scene in ("rain", "storm"):
        i, x = 0, 1
        while x < GW:
            y = (f * 3 + i * 7) % HZ
            px(x, y, "#b5c0ca")
            px(x, y + 1, "#b5c0ca")
            i += 1
            x += 4
    if scene == "fog":
        for i in range(6):
            cells((f // 5 + i * 7) % 38 - 6, 8 + i * 2, 7, 1, "#eef0f2")
    if scene == "snow":
        for i in range(11):
            px((1 + i * 3 + (f // 4) % 2) % GW, (f + i * 5) % HZ, "#ffffff")
        for x in (3, 12, 20, 27):
            px(x, HZ - 1, "#f4f8fb")
    if scene == "sunset":
        cells(0, HZ - 1, 7, 1, "#f2a060")
        cells(1, HZ - 2, 5, 1, "#f5b83a")
        cells(2, HZ - 3, 3, 1, "#f5c842")
    if scene == "rainbow":
        rb = ["#e8605a", "#f2a541", "#f5d547", "#66bb6a", "#4fa3e0", "#8f6bd6"]
        cx, cy = OX + 11, OY + 13
        for y in range(cy):
            for x in range(GW):
                b = math.floor(15.5 - math.hypot(x + .5 - cx, y + .5 - cy))
                if 0 <= b < 6:
                    px(x, y, rb[(b + f) % 6])
    if scene == "beach":
        cells(26, 1, 3, 3, "#f5c842")
        cells(0, HZ - 3, GW, 3, "#4fa3e0")
        for i in range(6):
            px((f + i * 6) % GW, HZ - 3 + i % 3, "#cdeefa")
    if scene == "space":
        for i in range(0, len(STARS), 2):
            if (f + i) % 4:
                px(STARS[i], STARS[i + 1], "#ffffff")
        for x, y in ((4, 2), (17, 1), (25, 6), (1, 9), (31, 12)):
            px(x, y, "#c8c8ff")
        cells(25, 2, 4, 3, "#b38ce8")
        cells(26, 1, 2, 1, "#b38ce8")
        cells(26, 5, 2, 1, "#b38ce8")
        cells(23, 3, 8, 1, "#f2d0a0")
    if m == "storm" and f % 6 == 0:   # lightning
        for x, y in ((24, 2), (23, 3), (24, 4), (23, 5), (22, 6), (23, 7), (22, 8)):
            px(x, y, "#fff27a")
    if ev and ev.get("effect") and calm:
        cols = ev["effect"]["colors"]
        if ev["effect"]["type"] == "fall":
            for i in range(11):
                px(1 + i * 3, (f * 2 + i * 7) % GH, "#" + cols[(i + f // 3) % len(cols)])
        if ev["effect"]["type"] == "twinkle":
            for i in range(0, len(TW), 2):
                if (f + i // 2) % 3:
                    px(TW[i], TW[i + 1], "#" + cols[(i // 2) % len(cols)])

    dx, dy, sk, e, mo = 0, (0 if f % 4 < 2 else 1), SK["n"], E["n"], MO["flat"]
    if m == "drift":
        dx = [-2, -1, 0, 1, 2, 1, 0, -1][f % 8]
    if m == "big":
        dy = -1 if f % 2 else 1
    if m == "rain":
        sk = SK["rain"]
    if m == "storm":
        sk, dy = SK["storm"], f % 2
    if m == "guard":
        dx, dy = (-1 if f % 2 else 0), 0
    face = "#" + skin["face"] if skin else D
    for y in range(16):
        for x in range(22):
            if M[y][x]:
                edge = not in_m(x - 1, y) or not in_m(x + 1, y) or not in_m(x, y - 1) or not in_m(x, y + 1)
                shade = 1 if edge else 2 if (not in_m(x, y - 2) or not in_m(x - 2, y)) and x < 12 and y < 10 else 0
                px(x + OX + dx, y + OY + dy, skin_cell(skin, m, shade, y) if skin else sk[shade])
    if m == "blink" and f % 6 == 0:
        e = E["blink"]
    if m == "wink" and f % 4 < 2:
        e = E["wink"]
    if m == "idle" and f % 9 == 0:
        e = E["blink"]
    if m == "curious":
        mo = MO["tiny"]
    if m in ("sunny", "rainbow"):
        e, mo = E["happy"], MO["smile"]
    if m == "big":
        e, mo = E["happy"], MO["open"]
    if m == "sleepy":
        e, mo = E["blink"], MO["tiny"]
    if m == "rain":
        mo = MO["frown"]
    if m == "storm":
        e, mo = E["xx"], MO["open"]
    if m == "guard":
        mo = MO["growl"]
    fx, fy = OX + dx, OY + dy
    shape(e, fx, fy, face)
    shape(mo, fx, fy, face)
    shape(FEET, fx, fy, face)
    if m == "big":
        px(11 + fx, 13 + fy, "#e87c8a")
    if m == "guard":
        shape([6, 7, 7, 7, 8, 8, 13, 8, 14, 7, 15, 7], fx, fy, face)
        shape([10, 12, 12, 12, 11, 13, 9, 13, 13, 13], fx, fy, "#f4fbf7")
    if ev:
        for a in ev.get("art", []):
            for j, row in enumerate(a["rows"]):
                for i, ch in enumerate(row):
                    col = a["colors"].get(ch)
                    if not col:
                        continue
                    if a.get("at") == "pip":
                        px(a["x"] + i + fx, a["y"] + j + fy, "#" + col)
                    else:
                        px(a["x"] + i, a["y"] + j, "#" + col)
    return g


# ---------------------------------------------------------------- festive days: see pip_festive.py


# ---------------------------------------------------------------- growl sound (made here, no sound files needed)
def make_growl():
    out = path("growl.wav")
    if os.path.exists(out):
        return out
    rate, length = 22050, 1.2
    n = int(rate * length)
    frames, phase, lp = bytearray(), 0.0, 0.0
    rnd = random.Random(7)
    for i in range(n):
        t = i / rate
        freq = 105 - 33 * t / length
        phase += freq / rate
        saw = 2 * (phase % 1) - 1
        sig = saw * 0.7 + (rnd.random() * 2 - 1) * 0.35
        lp += (sig - lp) * 0.12                       # muffle it into a growl
        env = min(1, t / 0.1) * min(1, (length - t) / 0.3)
        rattle = 0.75 + 0.25 * math.sin(2 * math.pi * 22 * t)
        frames += struct.pack("<h", int(max(-1, min(1, lp * env * rattle * 1.6)) * 30000))
    with wave.open(out, "wb") as w:
        w.setnchannels(1)
        w.setsampwidth(2)
        w.setframerate(rate)
        w.writeframes(bytes(frames))
    return out


def play_growl():
    try:
        wav = make_growl()
        if SYSTEM == "Windows":
            import winsound
            winsound.PlaySound(wav, winsound.SND_FILENAME | winsound.SND_ASYNC)
        elif SYSTEM == "Darwin":
            subprocess.Popen(["afplay", wav], stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
        else:
            for player in (["paplay", wav], ["aplay", "-q", wav], ["pw-play", wav]):
                try:
                    subprocess.Popen(player, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
                    break
                except FileNotFoundError:
                    continue
    except Exception:
        pass


# ---------------------------------------------------------------- Pip's full page (games, food, gas, poems), this computer only
def build_page(settings):
    page = open(path("pip-phone.html"), encoding="utf-8").read()

    def js(v):
        return json.dumps(v).replace("</", "<\\/")

    data = {
        "festive": read_json("pip-festive.json", {"events": []}),
        "q20": read_json("pip-q20.json", {"questions": [], "items": []}),
        "hangman": open(path("pip-hangman.txt"), encoding="utf-8").read(),
        "jokes": open(path("pip-jokes.txt"), encoding="utf-8").read(),
    }
    desk = {"outfit": settings.get("outfit", ""), "background": settings.get("background", "auto"), "skin": settings.get("skin", "")}
    inject = "<script>window.PIP_LOCAL = %s; window.PIP_DESKTOP = %s;</script>\n" % (js(data), js(desk))
    at = page.index("<script>")
    return (page[:at] + inject + page[at:]).encode("utf-8")


class PageHandler(http.server.BaseHTTPRequestHandler):
    pip = None   # the Pip app

    def log_message(self, *a):
        pass

    def send(self, code, ctype, body):
        self.send_response(code)
        self.send_header("Content-Type", ctype)
        self.send_header("Content-Length", str(len(body)))
        self.send_header("Cache-Control", "no-store")
        self.end_headers()
        self.wfile.write(body)

    def do_GET(self):
        p = urllib.parse.urlparse(self.path).path
        if p in ("/", "/index.html"):
            self.send(200, "text/html; charset=utf-8", build_page(self.pip.settings))
        elif p == "/desk/guard":
            body = {"where": "pc", "on": self.pip.settings.get("guard", True), "guard": self.pip.guard}
            self.send(200, "application/json", json.dumps(body).encode())
        else:
            self.send(404, "text/plain", b"Not found")

    def do_POST(self):
        p = urllib.parse.urlparse(self.path).path
        if p not in ("/desk/set", "/desk/gadgets-scan") or self.headers.get("Content-Type", "").split(";")[0] != "application/json":
            return self.send(404, "text/plain", b"Not found")
        if p == "/desk/gadgets-scan":   # Refresh in the Gadgets tab: listen again now (only listens, changes nothing)
            self.pip.scan_now()
            return self.send(200, "application/json", b'{"ok": true}')
        try:
            body = json.loads(self.rfile.read(min(int(self.headers.get("Content-Length", 0)), 10000)).decode())
        except Exception:
            return self.send(400, "text/plain", b"bad json")
        ids = {e["id"] for e in self.pip.festive_events}
        if "outfit" in body and (body["outfit"] == "" or body["outfit"] in ids):
            self.pip.later(lambda: self.pip.set_outfit(body["outfit"]))
        if "skin" in body and (body["skin"] == "" or body["skin"] in {k["id"] for k in self.pip.skins}):
            self.pip.later(lambda: self.pip.set_skin(body["skin"]))
        if "background" in body and body["background"] in dict(BACKGROUNDS):
            self.pip.later(lambda: self.pip.set_background(body["background"]))
        self.send(200, "application/json", b'{"ok":true}')


# ---------------------------------------------------------------- friends: widgets that agreed to share (see PIP-LINK.md)
HOME_NETS = [ipaddress.ip_network(n) for n in ("127.0.0.0/8", "10.0.0.0/8", "172.16.0.0/12", "192.168.0.0/16")]


def split_friend(text):
    """'watering.local' or '192.168.1.50:8080' -> (host, port), or None."""
    t = re.sub(r"/\Z", "", re.sub(r"\Ahttp://", "", text.strip()))
    m = re.fullmatch(r"([A-Za-z0-9][A-Za-z0-9.\-]{0,99})(?::([0-9]{1,5}))?", t)
    if not m or not 1 <= int(m.group(2) or 80) <= 65535:
        return None
    return m.group(1), int(m.group(2) or 80)


def friend_key_ok(key):
    return bool(re.fullmatch(r"[A-Za-z0-9_\-]{16,128}", key))


def friend_news(friend, mood):
    """(status, saying). ok, denied (they said no), off (they paused) or away. Only reads, and only on the home network."""
    conn = None
    try:
        host, port = split_friend(friend["address"])
        if not friend_key_ok(friend["key"]):
            return "away", ""
        ips = [i[4][0] for i in socket.getaddrinfo(host, port, socket.AF_INET, socket.SOCK_STREAM)]
        ip = next(i for i in ips if any(ipaddress.ip_address(i) in n for n in HOME_NETS))
        conn = http.client.HTTPConnection(ip, port, timeout=4)   # the checked address itself; no proxy, no redirects
        headers = {"Host": host if port == 80 else "%s:%d" % (host, port), "X-Pip-Key": friend["key"], "Connection": "close"}
        if friend.get("share") is True:
            headers["X-Pip-Mood"] = mood
        conn.request("GET", "/pip-link", headers=headers)
        r = conn.getresponse()
        if r.status in (401, 403):
            return "denied", ""
        raw, end = b"", time.time() + 5
        while len(raw) <= 4096:
            part = r.read1(4097 - len(raw))
            if not part:
                break
            raw += part
            if time.time() > end:
                return "away", ""
        d = json.loads(raw.decode("utf-8")) if r.status == 200 and len(raw) <= 4096 else {}
        if type(d.get("pip")) is not int or d["pip"] != 1:
            return "away", ""
        if d.get("on") is not True:
            return "off", ""
        say = d.get("say") if isinstance(d.get("say"), str) else ""
        return "ok", " ".join("".join(c if c.isprintable() else " " for c in say).split())[:120]
    except Exception:
        return "away", ""
    finally:
        if conn:
            conn.close()


# ---------------------------------------------------------------- the widget
class Pip:
    def __init__(self):
        self.settings = read_json("pip-settings.json", {})
        self.settings.setdefault("guard", True)
        self.settings.setdefault("outfit", "")
        self.settings.setdefault("background", "auto")
        self.settings.setdefault("skin", "")
        festive = read_json("pip-festive.json", {"events": []})
        self.festive_events = festive.get("events", [])
        self.skins = festive.get("skins", [])   # Pip's colours (Outfits > Colours)
        self.guard = read_json("guard.json", None)
        self.guard_sig = ""
        saved = read_json("pip-friends.json", {}).get("friends", [])
        self.friends = [f for f in saved if f.get("id") and f.get("name")]
        self.friend_said, self.friend_wake = {}, threading.Event()
        self.mute = bool(read_json("pip-desktop.json", {}).get("mute", False))
        self.live_scene, self.weather_next = None, 0.0
        self.claude_mood, self.claude_until = None, 0.0
        self.notice, self.notice_until = None, 0.0
        self.joke, self.frame = None, 0
        self.queue = []
        self.lock = threading.Lock()

        self.root = tk.Tk()
        self.root.title("Pip")
        self.root.configure(bg="#eef6f1")
        if SYSTEM == "Darwin":
            try:
                self.root.tk.call("::tk::unsupported::MacWindowStyle", "style", self.root._w, "plain", "none")
            except tk.TclError:
                self.root.overrideredirect(True)
        else:
            self.root.overrideredirect(True)
        self.root.attributes("-topmost", True)
        frame = tk.Frame(self.root, bg="#eef6f1", highlightthickness=2, highlightbackground="#6cc79a")
        frame.pack()
        self.pic = tk.Label(frame, bd=0, bg="#eef6f1")
        self.pic.pack(padx=4, pady=(4, 2))
        self.bubble = tk.Label(frame, text="hi!", bg="#ffffff", fg="#1f3a2e", wraplength=GW * P, justify="center",
                               font=("Helvetica", 10), padx=6, pady=4, highlightthickness=1, highlightbackground="#6cc79a")
        self.bubble.pack(fill="x", padx=4, pady=(0, 4))
        self.small = tk.PhotoImage(width=GW, height=GH)
        self.big = None

        pos = read_json("pip-desktop.json", {})
        x, y = pos.get("x"), pos.get("y")
        if x is None:
            x, y = self.root.winfo_screenwidth() - GW * P - 60, self.root.winfo_screenheight() - GH * P - 160
        self.root.geometry("+%d+%d" % (x, y))
        for w in (self.pic, self.bubble, frame):
            w.bind("<ButtonPress-1>", self.press)
            w.bind("<B1-Motion>", self.drag)
            w.bind("<ButtonRelease-1>", self.release)
            w.bind("<Button-3>", self.show_menu)
            if SYSTEM == "Darwin":
                w.bind("<Button-2>", self.show_menu)
        self.drag_from, self.moved = None, False

        threading.Thread(target=self.listen_udp, daemon=True).start()
        threading.Thread(target=self.serve_page, daemon=True).start()
        threading.Thread(target=self.guard_loop, daemon=True).start()
        threading.Thread(target=self.friend_loop, daemon=True).start()
        self.tick()

    # ---- small helpers
    def later(self, fn):
        with self.lock:
            self.queue.append(fn)

    def save_settings(self):
        current = read_json("pip-settings.json", {})
        current.update({k: self.settings[k] for k in ("guard", "outfit", "background", "skin")})
        write_json("pip-settings.json", current)

    def save_desktop(self, **kw):
        d = read_json("pip-desktop.json", {})
        d.update(kw)
        write_json("pip-desktop.json", d)

    def say(self, text, secs=5):
        self.notice, self.notice_until = text, time.time() + secs

    # ---- what Pip is doing right now
    def mood(self):
        now = time.time()
        if self.joke:
            t = now - self.joke[2]
            if t < 4.5:
                return "curious", self.joke[0]
            if t < 11:
                return "big", self.joke[1]
            self.joke = None
        if self.notice and now < self.notice_until:
            return "curious", self.notice
        g = self.guard
        if self.settings.get("guard", True) and g and g.get("count", 0) > 0:
            return "guard", "grrr! " + str(g.get("say") or g["issues"][0]["say"])
        if self.claude_mood and now < self.claude_until:
            return self.claude_mood
        hour = datetime.datetime.now().hour
        if hour < 6:
            return "sleepy", "drifting off..."
        idle = [("idle", "hi! just floating"), ("curious", "what are we making?"), ("wink", "*wink*"), ("drift", "drifting by"), ("blink", "*blink*")]
        return idle[int(now // 4) % len(idle)]

    def look(self):
        """festive info, event art and background for the current moment."""
        hits = festive_today(self.festive_events)
        fest, ev = None, None
        if hits:
            ev = hits[datetime.datetime.now().minute % len(hits)]
            fest = {"sky": ev.get("sky"), "worn": False}
        elif self.settings.get("outfit"):
            ev = next((e for e in self.festive_events if e["id"] == self.settings["outfit"]), None)
            fest = {"sky": ev.get("sky"), "worn": True} if ev else None
        bg = self.settings.get("background", "auto")
        bg = None if bg == "auto" else self.live_scene if bg == "live" else bg
        return fest, ev, bg

    def tick(self):
        with self.lock:
            q, self.queue = self.queue, []
        for fn in q:
            try:
                fn()
            except Exception:
                pass
        m, text = self.mood()
        fest, ev, bg = self.look()
        if fest and not fest["worn"] and m in CALM and not self.notice_until > time.time() and not self.joke:
            text = ev.get("say", text)
        skin = next((k for k in self.skins if k["id"] == self.settings.get("skin")), None)
        grid = render(m, self.frame, fest, ev, bg, skin)
        self.small.put(" ".join("{" + " ".join(c or "#eef6f1" for c in row) + "}" for row in grid), to=(0, 0))
        self.big = self.small.zoom(P, P)
        self.pic.configure(image=self.big)
        if self.bubble.cget("text") != text:
            self.bubble.configure(text=text)
        self.frame += 1
        if self.settings.get("background") == "live" and time.time() > self.weather_next:
            self.weather_next = time.time() + 20 * 60
            threading.Thread(target=self.update_weather, daemon=True).start()
        self.root.after(320, self.tick)

    # ---- moving and clicking
    def press(self, e):
        self.drag_from, self.moved = (e.x_root - self.root.winfo_x(), e.y_root - self.root.winfo_y()), False

    def drag(self, e):
        if self.drag_from:
            self.moved = True
            self.root.geometry("+%d+%d" % (e.x_root - self.drag_from[0], e.y_root - self.drag_from[1]))

    def release(self, e):
        if self.moved:
            self.save_desktop(x=self.root.winfo_x(), y=self.root.winfo_y())
        else:
            self.show_menu(e)
        self.drag_from = None

    def show_menu(self, e):
        menu = tk.Menu(self.root, tearoff=0)
        menu.add_command(label="Tell me a joke", command=self.tell_joke)
        menu.add_command(label="Food nearby", command=lambda: self.open_page("food"))
        menu.add_command(label="Gas nearby", command=lambda: self.open_page("gas"))
        menu.add_command(label="Games (Q20, Hangman, story, poems, dice)", command=lambda: self.open_page("games"))
        menu.add_command(label="Dice (and Letters, Magic, Yacht, 10,000)", command=lambda: self.open_page("dice"))
        menu.add_command(label="Letter dice", command=lambda: self.open_page("letters"))
        menu.add_separator()
        outfits = tk.Menu(menu, tearoff=0)
        current = tk.StringVar(value=self.settings.get("outfit", ""))
        skinv = tk.StringVar(value=self.settings.get("skin", ""))
        outfits.add_command(label="Colours", state="disabled")
        for sid, name in [("", "Pip")] + [(k["id"], k["name"]) for k in self.skins]:
            outfits.add_radiobutton(label="  " + name, variable=skinv, value=sid, command=lambda s=sid: self.set_skin(s))
        outfits.add_separator()
        outfits.add_command(label="Outfits (fit every colour)", state="disabled")
        outfits.add_radiobutton(label="Nude", variable=current, value="", command=lambda: self.set_outfit(""))
        for ev in self.festive_events:
            outfits.add_radiobutton(label=ev["name"], variable=current, value=ev["id"], command=lambda i=ev["id"]: self.set_outfit(i))
        menu.add_cascade(label="Outfits", menu=outfits)
        bgs = tk.Menu(menu, tearoff=0)
        bgv = tk.StringVar(value=self.settings.get("background", "auto"))
        for bid, name in BACKGROUNDS:
            bgs.add_radiobutton(label=name, variable=bgv, value=bid, command=lambda b=bid: self.set_background(b))
        menu.add_cascade(label="Backgrounds", menu=bgs)
        guard = tk.Menu(menu, tearoff=0)
        on = tk.BooleanVar(value=self.settings.get("guard", True))
        mute = tk.BooleanVar(value=self.mute)
        guard.add_checkbutton(label="Guard on", variable=on, command=self.toggle_guard)
        guard.add_command(label="Show report", command=self.guard_report)
        guard.add_command(label="Check now", command=self.scan_now)
        guard.add_command(label="Gadgets nearby...", command=lambda: self.open_page("gadgets"))
        guard.add_command(label="Mark changes as safe", command=self.guard_accept)
        guard.add_checkbutton(label="Mute growl", variable=mute, command=self.toggle_mute)
        guard.add_command(label="Hear growl", command=play_growl)
        menu.add_cascade(label="Guard", menu=guard)
        menu.add_command(label="Set my location...", command=self.set_location)
        pals, pal_vars = tk.Menu(menu, tearoff=0), []
        for fr in self.friends:
            status, said = self.friend_said.get(fr["id"], ("", ""))
            state = "not allowed" if fr.get("enabled") is not True else {"": "checking...", "ok": said or "linked", "off": "sharing is paused"}.get(status, "can't reach it")
            one = tk.Menu(pals, tearoff=0)
            for label, field in (("Allowed", "enabled"), ("Share Pip's mood with it", "share")):
                v = tk.BooleanVar(value=fr.get(field) is True)
                pal_vars.append(v)
                one.add_checkbutton(label=label, variable=v, command=lambda f=fr, k=field: self.friend_toggle(f, k))
            one.add_command(label="Remove...", command=lambda f=fr: self.friend_remove(f))
            pals.add_cascade(label="%s: %s" % (fr["name"], state), menu=one)
        pals.add_command(label="Add a friend...", command=self.friend_add)
        menu.add_cascade(label="Friends (other widgets)", menu=pals)
        if SYSTEM in ("Darwin", "Linux"):
            start = tk.BooleanVar(value=autostart_on())
            menu.add_checkbutton(label="Start Pip when I log in", variable=start, command=lambda: set_autostart(start.get()))
        menu.add_separator()
        menu.add_command(label="Close Pip", command=self.root.destroy)
        self._menu_vars = (current, skinv, bgv, on, mute, pal_vars)   # keep them alive while the menu is open
        try:
            menu.tk_popup(e.x_root, e.y_root)
        finally:
            menu.grab_release()

    # ---- menu actions
    def tell_joke(self):
        told = read_json("pip-jokes-told.json", [])
        if not isinstance(told, list):
            told = []
        lines = [l.strip() for l in open(path("pip-jokes.txt"), encoding="utf-8") if "|" in l and not l.lstrip().startswith("#")]
        fresh = [l for l in lines if l not in told]
        if not fresh:
            self.say("I'm out of new jokes! Ask Claude to teach me more.", 6)
            return
        pick = random.choice(fresh)
        told.append(pick)
        write_json("pip-jokes-told.json", told)
        setup, punch = (s.strip() for s in pick.split("|", 1))
        self.joke = (setup, punch, time.time())

    def open_page(self, panel=""):
        webbrowser.open("http://127.0.0.1:%d/%s" % (PAGE_PORT, "#" + panel if panel else ""))

    def set_outfit(self, oid):
        self.settings["outfit"] = oid
        self.save_settings()
        self.say("Ooh, how do I look?" if oid else "Back to my natural fluff!", 4)

    def set_skin(self, sid):
        self.settings["skin"] = sid
        self.save_settings()
        self.say(next((k.get("say") for k in self.skins if k["id"] == sid), None) or "It's me, Pip! Minty fresh.", 4)

    def set_background(self, bid):
        self.settings["background"] = bid
        self.save_settings()
        if bid == "live":
            self.weather_next = 0
            self.say("Checking the sky where you are...", 4)
        else:
            self.say("Ooh, nice view!", 3)

    def toggle_guard(self):
        self.settings["guard"] = not self.settings.get("guard", True)
        self.save_settings()
        self.say("On guard! Grr." if self.settings["guard"] else "Okay, I'll stop sniffing around.", 4)
        if self.settings["guard"]:
            threading.Thread(target=self.run_guard, daemon=True).start()

    def toggle_mute(self):
        self.mute = not self.mute
        self.save_desktop(mute=self.mute)

    def guard_report(self):
        g = self.guard
        if not g:
            text = "Pip hasn't finished his first check yet."
        elif not g.get("issues"):
            text = "All clear! Checked %s." % g.get("checked", "")
        else:
            text = "\n\n".join("%s: %s\n%s" % (i["level"].upper(), i["say"], i["detail"]) for i in g["issues"])
        messagebox.showinfo("Pip-Guard", text, parent=self.root)

    def guard_accept(self):
        if messagebox.askyesno("Pip-Guard", "Treat everything on this computer right now as normal (startup items, settings, Bluetooth devices)?\n"
                               "Only do this if you recognise them all.", parent=self.root):
            threading.Thread(target=self.run_guard, args=(True,), daemon=True).start()
            self.say("Got it, all of that is friendly.", 4)

    def save_friends(self):
        write_json("pip-friends.json", {"friends": self.friends})
        try:
            os.chmod(path("pip-friends.json"), 0o600)   # it holds their keys
        except OSError:
            pass

    def friend_add(self):
        name = (simpledialog.askstring("Add a friend", "What's this widget called?\nFirst turn on sharing with Pip in the widget and copy its key.",
                                       initialvalue="Watering timer", parent=self.root) or "").strip()[:40]
        if not name:
            return
        addr = (simpledialog.askstring("Add a friend", "Its address on this computer or your home Wi-Fi:", initialvalue="watering.local", parent=self.root) or "").strip()
        if not addr:
            return
        if not split_friend(addr):
            messagebox.showinfo("Pip", "That doesn't look like an address. Try watering.local or 192.168.1.50", parent=self.root)
            return
        key = (simpledialog.askstring("Add a friend", "The Pip key it shows (not a password):", parent=self.root) or "").strip()
        if not key:
            return
        if not friend_key_ok(key):
            messagebox.showinfo("Pip", "That isn't a Pip key. It should be 16 or more letters and numbers.", parent=self.root)
            return
        if messagebox.askyesno("Pip - permission", "Let Pip read news from %s at %s?\n\nHe asks about once a minute and can't change anything there. The key is kept in "
                               "pip-friends.json on this computer and sent without encryption over your network." % (name, addr), parent=self.root):
            self.friends.append({"id": uuid.uuid4().hex, "name": name, "address": addr, "key": key, "enabled": True, "share": False})
            self.save_friends()
            self.friend_wake.set()
            self.say("Saying hi to %s..." % name, 4)

    def friend_toggle(self, fr, field):
        fr[field] = fr.get(field) is not True
        if field == "enabled":
            self.friend_said.pop(fr["id"], None)
        self.save_friends()
        self.friend_wake.set()

    def friend_remove(self, fr):
        if messagebox.askyesno("Pip", "Remove %s and forget its key?" % fr["name"], parent=self.root):
            self.friends = [f for f in self.friends if f is not fr]
            self.friend_said.pop(fr["id"], None)
            self.save_friends()

    def friend_result(self, asked, status, said):
        fr = next((f for f in self.friends if all(f.get(k) == asked.get(k) for k in ("id", "address", "key"))), None)
        if not fr or fr.get("enabled") is not True:
            return   # changed or switched off while we were asking
        old = self.friend_said.get(fr["id"], ("", ""))[1]
        self.friend_said[fr["id"]] = (status, said if status == "ok" else old)
        if status == "denied":
            fr["enabled"] = False
            self.save_friends()
            self.say("%s isn't sharing with me. I've stopped asking." % fr["name"], 6)
        elif status == "ok" and said and said != old:
            self.say("%s: %s" % (fr["name"], said), 8)

    def friend_loop(self):
        time.sleep(8)
        while True:
            self.friend_wake.clear()
            for fr in [dict(f) for f in self.friends if f.get("enabled") is True]:
                mood = self.claude_mood[0] if self.claude_mood and time.time() < self.claude_until else "idle"
                status, said = friend_news(fr, "idle" if mood == "guard" else mood)
                self.later(lambda a=fr, s=status, t=said: self.friend_result(a, s, t))
            self.friend_wake.wait(60)

    def set_location(self):
        q = simpledialog.askstring("Pip", "Your town or street address:", parent=self.root)
        if not q:
            return

        def look():
            try:
                r = fetch_json("https://nominatim.openstreetmap.org/search?format=json&limit=1&q=" + urllib.parse.quote(q))
                if not r:
                    self.later(lambda: self.say("I couldn't find that place.", 5))
                    return
                write_json("pip-places.json", {"label": r[0]["display_name"], "lat": float(r[0]["lat"]), "lon": float(r[0]["lon"]), "prefer": True})
                self.weather_next = 0
                self.later(lambda: self.say("Got it! I'm near " + r[0]["display_name"].split(",")[0] + ".", 5))
            except Exception:
                self.later(lambda: self.say("I couldn't look that up right now.", 5))
        threading.Thread(target=look, daemon=True).start()

    # ---- background work
    def update_weather(self):
        try:
            home = read_json("pip-places.json", {})
            lat, lon = home.get("lat"), home.get("lon")
            if lat is None:
                loc = fetch_json("https://ipinfo.io/json").get("loc", "")
                lat, lon = (float(v) for v in loc.split(","))
            r = fetch_json("https://api.open-meteo.com/v1/forecast?latitude=%s&longitude=%s&current=temperature_2m,weather_code,is_day&timezone=auto" % (lat, lon))
            code, day = r["current"]["weather_code"], r["current"]["is_day"]
            if code in (95, 96, 99):
                scene = "storm"
            elif code in (71, 73, 75, 77, 85, 86):
                scene = "snow"
            elif code in (51, 53, 55, 56, 57, 61, 63, 65, 66, 67, 80, 81, 82):
                scene = "rain"
            elif code in (45, 48):
                scene = "fog"
            elif code in (2, 3):
                scene = "cloudy" if day else "night"
            else:
                scene = "sunny" if day else "night"
            self.live_scene = scene
            t = round(r["current"]["temperature_2m"])
            self.later(lambda: self.say("It's %d°C and %s here." % (t, scene), 5))
        except Exception:
            self.weather_next = time.time() + 5 * 60   # try again soon

    def scan_now(self):
        if self.settings.get("guard", True) and not getattr(self, "guard_busy", False):
            threading.Thread(target=self.run_guard, daemon=True).start()

    def run_guard(self, accept=False):
        if SYSTEM == "Windows":
            cmd = ["powershell", "-NoProfile", "-ExecutionPolicy", "Bypass", "-File", path("pip-guard.ps1")] + (["-Accept"] if accept else [])
        else:
            cmd = [sys.executable, path("pip_guard.py")] + (["--accept"] if accept else [])
        self.guard_busy = True
        try:
            subprocess.run(cmd, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL, timeout=120)
        except Exception:
            pass
        finally:
            self.guard_busy = False
        self.guard = read_json("guard.json", None)
        g = self.guard or {}
        sig = "|".join(sorted(i.get("say", "") for i in g.get("issues", [])))
        if sig and sig != self.guard_sig and self.settings.get("guard", True) and not self.mute:
            play_growl()
        self.guard_sig = sig

    def guard_loop(self):
        time.sleep(5)
        while True:
            if self.settings.get("guard", True):
                self.run_guard()
            time.sleep(120)

    def listen_udp(self):
        try:
            s = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
            s.setsockopt(socket.SOL_SOCKET, socket.SO_REUSEADDR, 1)
            s.bind(("127.0.0.1", UDP_PORT))
        except OSError:
            return   # something else (like the Windows widget) is already listening
        while True:
            try:
                data, _ = s.recvfrom(2048)
                mood, _, said = data.decode("utf-8", "replace").partition("|")
                if mood in ("guard",):
                    continue   # Pip's own guard decides that
                self.claude_mood, self.claude_until = (mood, said), time.time() + 60
            except Exception:
                time.sleep(1)

    def serve_page(self):
        PageHandler.pip = self
        try:
            srv = http.server.ThreadingHTTPServer(("127.0.0.1", PAGE_PORT), PageHandler)
            srv.serve_forever()
        except OSError:
            pass

    def run(self):
        self.root.mainloop()


# ---------------------------------------------------------------- start at login (Mac and Linux)
MAC_AGENT = os.path.expanduser("~/Library/LaunchAgents/com.pip.buddy.plist")
LINUX_AUTOSTART = os.path.expanduser("~/.config/autostart/pip-buddy.desktop")


def autostart_on():
    return os.path.exists(MAC_AGENT if SYSTEM == "Darwin" else LINUX_AUTOSTART)


def set_autostart(on):
    target = MAC_AGENT if SYSTEM == "Darwin" else LINUX_AUTOSTART
    if not on:
        if os.path.exists(target):
            os.remove(target)
        return
    os.makedirs(os.path.dirname(target), exist_ok=True)
    me = os.path.abspath(__file__)
    if SYSTEM == "Darwin":
        body = ('<?xml version="1.0" encoding="UTF-8"?>\n<!DOCTYPE plist PUBLIC "-//Apple//DTD PLIST 1.0//EN" '
                '"http://www.apple.com/DTDs/PropertyList-1.0.dtd">\n<plist version="1.0"><dict>\n'
                '<key>Label</key><string>com.pip.buddy</string>\n'
                '<key>ProgramArguments</key><array><string>%s</string><string>%s</string></array>\n'
                '<key>RunAtLoad</key><true/>\n</dict></plist>\n') % (sys.executable, me)
    else:
        body = "[Desktop Entry]\nType=Application\nName=Pip\nComment=Pip the cloud buddy\nExec=%s %s\nX-GNOME-Autostart-enabled=true\n" % (sys.executable, me)
    with open(target, "w") as f:
        f.write(body)


# ---------------------------------------------------------------- picking a Python that can draw windows on a Mac
GOOD_TK = "import tkinter, sys; sys.exit(0 if tkinter.TkVersion >= 8.6 else 1)"


def mac_tk_ok():
    return tk is not None and tk.TkVersion >= 8.6


def find_mac_python():
    """python.org or Homebrew Python with Tk 8.6+, if one is installed."""
    found = ["/Library/Frameworks/Python.framework/Versions/Current/bin/python3"]
    fw = "/Library/Frameworks/Python.framework/Versions"
    if os.path.isdir(fw):
        found += [os.path.join(fw, v, "bin", "python3") for v in sorted(os.listdir(fw), reverse=True)]
    found += ["/opt/homebrew/bin/python3", "/usr/local/bin/python3"]
    me = os.path.realpath(sys.executable)
    for p in found:
        if os.path.exists(p) and os.path.realpath(p) != me:
            try:
                if subprocess.run([p, "-c", GOOD_TK], capture_output=True, timeout=30).returncode == 0:
                    return p
            except Exception:
                pass
    return None


def mac_need_python():
    msg = ("Pip can't open his window with this Python (%s). Apple's built-in Python has an old window "
           "toolkit that crashes on newer macOS.\n\nInstall Python from python.org (free), then start Pip again."
           % sys.executable)
    try:
        r = subprocess.run(["osascript", "-e", 'display dialog "%s" with title "Pip" buttons {"Not now", "Get Python"} default button 2'
                            % msg.replace('"', "'")], capture_output=True, text=True, timeout=600)
        if "Get Python" in r.stdout:
            webbrowser.open("https://www.python.org/downloads/macos/")
    except Exception:
        pass
    sys.exit(msg)


if __name__ == "__main__":
    if "--snapshot" in sys.argv:   # draws every mood and background to a picture, for testing without a screen
        out = sys.argv[sys.argv.index("--snapshot") + 1]
        moods = ["idle", "sunny", "big", "rain", "storm", "rainbow", "sleepy", "guard"]
        scenes = [b for b, _ in BACKGROUNDS if b not in ("auto", "live")]
        grids = [render(m, 2) for m in moods] + [render("idle", 2, bg=b) for b in scenes]
        events = read_json("pip-festive.json", {"events": []})["events"]
        grids += [render("idle", 2, {"sky": e.get("sky"), "worn": False}, e) for e in events]
        cols = 8
        rows = (len(grids) + cols - 1) // cols
        W, H = cols * (GW + 1), rows * (GH + 1)
        canvas = [["#ffffff"] * W for _ in range(H)]
        for n, g in enumerate(grids):
            ox, oy = (n % cols) * (GW + 1), (n // cols) * (GH + 1)
            for y in range(GH):
                for x in range(GW):
                    canvas[oy + y][ox + x] = g[y][x] or "#eef6f1"
        with open(out, "w") as f:   # plain PPM picture
            f.write("P3\n%d %d\n255\n" % (W, H))
            for row in canvas:
                f.write(" ".join("%d %d %d" % (int(c[1:3], 16), int(c[3:5], 16), int(c[5:7], 16)) for c in row) + "\n")
        print("wrote", out, len(grids), "pictures")
    elif SYSTEM == "Darwin" and not mac_tk_ok():
        # Apple's built-in Python (/usr/bin/python3) has Tk 8.5, which crashes on newer macOS when a window opens.
        better = find_mac_python()
        if better:
            os.execv(better, [better, os.path.abspath(__file__)] + sys.argv[1:])
        mac_need_python()
    elif tk is None:
        sys.exit("Pip needs tkinter. Linux: sudo apt install python3-tk   Mac (Homebrew): brew install python-tk")
    else:
        try:
            Pip().run()
        except Exception:
            import traceback
            with open(path("pip-desktop.log"), "a") as f:
                f.write(time.strftime("%Y-%m-%d %H:%M:%S ") + traceback.format_exc() + "\n")
            raise
