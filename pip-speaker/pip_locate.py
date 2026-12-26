#!/usr/bin/env python3
"""Pip's speaker map: works out roughly where a tracker, camera or other gadget is, from how strongly
each speaker's ear (the PipEar board) hears it. It runs on its own, without the Pip app or the home hub.

    python3 pip_locate.py --setup     make pip-speakers.json, with a fresh key and page code
    python3 pip_locate.py             start; then open the address it prints

Needs Python 3 and nothing else. Ears and this computer must be on the same Wi-Fi.
It never sees or stores a full device address: the ears scramble them with the key first.
"""
import argparse
import hashlib
import hmac
import http.server
import json
import math
import os
import re
import secrets
import socket
import statistics
import struct
import sys
import threading
import time
import urllib.parse

from pip_signatures import LABELS, Signatures

HERE = os.path.dirname(os.path.abspath(__file__))
EAR_PORT, PAGE_PORT = 4212, 4213
WINDOW_S = 30       # use what the ears heard in this many seconds
KEEP_S = 600        # and stop showing a gadget after this long
# How signals fade indoors. Walls and bodies make any one reading wrong by several dB, so the answer
# is a best guess with a radius, not an exact spot.
FADE = 2.5          # signal drops 25 dB for every 10 times the distance
WOBBLE = 6.0        # typical error of one ear's reading, in dB
AT_1M, AT_1M_SPREAD = -62.0, 8.0   # signal 1 m away; it differs a lot between gadgets
STEP, MARGIN = 0.25, 2.0           # search every 25 cm, up to 2 m outside the speakers


def locate(readings, ears):
    """readings: {ear: signal in dBm}, ears: {ear: (x, y) in metres}.
    Returns {"near": ear, "x", "y", "within"} where within is the radius that should hold it 2 times out
    of 3. With fewer than three ears there is only "near"."""
    names = [n for n in readings if n in ears]
    if not names:
        return None
    out = {"near": max(names, key=lambda n: readings[n])}
    if len(names) < 3:
        return out
    spots = [ears[n] for n in names]
    x0, x1 = min(p[0] for p in spots) - MARGIN, max(p[0] for p in spots) + MARGIN
    y0, y1 = min(p[1] for p in spots) - MARGIN, max(p[1] for p in spots) + MARGIN
    k, shrink = len(names), AT_1M_SPREAD ** 2 / (WOBBLE ** 2 + len(names) * AT_1M_SPREAD ** 2)
    cells = []
    for i in range(int((x1 - x0) / STEP) + 1):
        for j in range(int((y1 - y0) / STEP) + 1):
            x, y = x0 + i * STEP, y0 + j * STEP
            # what each reading says beyond "AT_1M, faded by distance"; the gadget's own strength is unknown,
            # so the part all ears share counts for little
            d = [readings[n] - AT_1M + 10 * FADE * math.log10(max(0.3, math.hypot(x - a, y - b)))
                 for n, (a, b) in zip(names, spots)]
            cells.append((sum(v * v for v in d) - shrink * sum(d) ** 2, x, y))
    best = min(cells)[0]
    cells = [(math.exp((best - c) / (2 * WOBBLE ** 2)), x, y) for c, x, y in cells]
    total = sum(c[0] for c in cells)
    x, y = sum(w * x for w, x, _ in cells) / total, sum(w * y for w, _, y in cells) / total
    held = 0.0
    for r, w in sorted((math.hypot(cx - x, cy - y), w) for w, cx, cy in cells):
        held += w
        if held >= 0.68 * total:
            break
    out.update(x=round(x, 1), y=round(y, 1), within=round(max(r, STEP), 1))
    return out


def unpack(packet, key):
    """(ear name, [(scrambled id, signal, first half of a public address or None, data)]) or None.
    Layout, from PipEar.ino: "PIP1", name length, name, then for each broadcast: 8-byte id, signal,
    public?, 3 address bytes, data length, data; and last a 16-byte seal made with the key."""
    if len(packet) < 21 or packet[:4] != b"PIP1":
        return None
    body, seal = packet[:-16], packet[-16:]
    if not hmac.compare_digest(hmac.new(key, body, hashlib.sha256).digest()[:16], seal):
        return None
    i = 5 + body[4]
    name, heard = body[5:i].decode("utf-8", "replace"), []
    while i < len(body):
        if i + 14 > len(body) or i + 14 + body[i + 13] > len(body):
            return None
        rssi = struct.unpack_from("b", body, i + 8)[0]
        maker = ":".join("%02X" % b for b in body[i + 10:i + 13]) if body[i + 9] else None
        heard.append((body[i:i + 8], rssi, maker, body[i + 14:i + 14 + body[i + 13]]))
        i += 14 + body[i + 13]
    return name, heard


class Map:
    def __init__(self, sigs, ears):
        self.sigs, self.ears = sigs, ears
        self.gadgets, self.alive, self.lock = {}, {}, threading.Lock()

    def add(self, name, heard, now):
        if name not in self.ears:
            return
        with self.lock:
            self.alive[name] = now
            for gid, rssi, maker, data in heard:
                g = self.gadgets.get(gid)
                if not g:
                    sig = self.sigs.match(maker is not None, maker or "", data)
                    if not sig:
                        continue
                    g = self.gadgets[gid] = {"sig": sig, "heard": {}}
                g["last"] = now
                g["heard"].setdefault(name, []).append((now, rssi))
            for gid in [i for i, g in self.gadgets.items() if now - g["last"] > KEEP_S]:
                del self.gadgets[gid]

    def listing(self, now):
        with self.lock:
            rows = []
            for g in self.gadgets.values():
                for n in g["heard"]:
                    fresh = [h for h in g["heard"][n] if now - h[0] <= WINDOW_S]
                    g["heard"][n] = fresh or g["heard"][n][-1:]
                here = {n: statistics.median(r for _, r in h) for n, h in g["heard"].items() if now - h[-1][0] <= WINDOW_S}
                if here:
                    g["place"] = locate(here, self.ears)
                rows.append({"type": g["sig"]["type"], "label": LABELS.get(g["sig"]["type"], g["sig"]["type"]),
                             "what": g["sig"]["name"], "now": bool(here), "ago": round(now - g["last"]),
                             "heard": here, "place": g.get("place")})
            rows.sort(key=lambda r: (not r["now"], -max(r["heard"].values(), default=-999)))
            return {"gadgets": rows, "ears": [{"name": n, "x": p[0], "y": p[1], "on": now - self.alive.get(n, -1e9) <= WINDOW_S}
                                              for n, p in self.ears.items()]}


PAGE = """<!doctype html><meta charset=utf-8><meta name=viewport content="width=device-width"><title>Pip speaker map</title>
<style>body{font:16px system-ui;margin:16px auto;max-width:640px;padding:0 12px;background:#10201b;color:#e6f5ee}
svg{width:100%;background:#182d26;border-radius:12px}li{margin:8px 0}small{color:#9dbdb0}ul{padding-left:20px}</style>
<h1>Pip speaker map</h1><svg id=m></svg><ul id=l></ul><small>Circles show the area a gadget is probably in (about 2 times out of 3).</small>
<script>
const S='http://www.w3.org/2000/svg',m=document.getElementById('m'),l=document.getElementById('l');
function add(p,tag,at,text){const e=document.createElementNS(S,tag);for(const k in at)e.setAttribute(k,at[k]);if(text)e.textContent=text;p.append(e)}
async function go(){try{
 const r=await fetch('/map.json'+location.search);if(!r.ok)throw 0;const d=await r.json();
 const placed=d.gadgets.filter(g=>g.now&&g.place&&g.place.within),xs=[],ys=[];
 for(const e of d.ears){xs.push(e.x);ys.push(e.y)}for(const g of placed){xs.push(g.place.x);ys.push(g.place.y)}
 const x=Math.min(...xs)-1.5,y=Math.min(...ys)-1.5,w=Math.max(...xs)+1.5-x,h=Math.max(...ys)+1.5-y;
 m.setAttribute('viewBox',[x,-y-h,w,h]);m.replaceChildren();const f=Math.max(w,h)/32;
 placed.forEach(g=>{const p=g.place;add(m,'circle',{cx:p.x,cy:-p.y,r:p.within,fill:'#f2a541',opacity:.18});
  add(m,'circle',{cx:p.x,cy:-p.y,r:f/3,fill:'#f2a541'});add(m,'text',{x:p.x,y:-p.y-f/2,'font-size':f,fill:'#f2a541','text-anchor':'middle'},g.label)});
 d.ears.forEach(e=>{add(m,'rect',{x:e.x-f/3,y:-e.y-f/3,width:f/1.5,height:f/1.5,fill:e.on?'#7fe0b5':'#777'});
  add(m,'text',{x:e.x,y:-e.y+f*1.4,'font-size':f,fill:e.on?'#7fe0b5':'#999','text-anchor':'middle'},e.name+(e.on?'':' (off)'))});
 l.replaceChildren(...(d.gadgets.length?d.gadgets.map(g=>{const li=document.createElement('li'),p=g.place;
  li.textContent=g.label+' ('+g.what+'): '+(g.now?'':'last heard '+Math.round(g.ago/60)+' min ago, ')+(p?'nearest '+p.near+(p.within?', within about '+p.within+' m of the dot':''):'');return li})
  :[Object.assign(document.createElement('li'),{textContent:'No gadgets heard.'})]));
}catch(e){l.textContent="Can't reach the speaker map. Check the code in the address."}}
go();setInterval(go,5000)</script>"""


def page_server(themap, code, port):
    class Page(http.server.BaseHTTPRequestHandler):
        def do_GET(self):
            url = urllib.parse.urlsplit(self.path)
            given = urllib.parse.parse_qs(url.query).get("code", [""])[0]
            if not hmac.compare_digest(given.encode(), code.encode()):
                return self.reply(403, "text/plain", "Open the full address Pip printed, with its code.")
            if url.path == "/":
                return self.reply(200, "text/html; charset=utf-8", PAGE)
            if url.path == "/map.json":
                return self.reply(200, "application/json", json.dumps(themap.listing(time.time())))
            self.reply(404, "text/plain", "Not here.")

        def reply(self, status, kind, text):
            body = text.encode()
            self.send_response(status)
            for k, v in (("Content-Type", kind), ("Content-Length", str(len(body))), ("Cache-Control", "no-store"),
                         ("Referrer-Policy", "no-referrer")):
                self.send_header(k, v)
            self.end_headers()
            self.wfile.write(body)

        def log_message(self, *a):
            pass
    return http.server.ThreadingHTTPServer(("", port), Page)


def setup(path):
    if os.path.exists(path):
        sys.exit("%s already exists. Delete it first if you want to start again." % path)
    conf = {"key": secrets.token_hex(16), "code": secrets.token_urlsafe(9),
            "ears": {"Left": [0, 0], "Right": [3, 0], "Back": [1.5, 4]}}
    with os.fdopen(os.open(path, os.O_CREAT | os.O_EXCL | os.O_WRONLY, 0o600), "w") as f:
        json.dump(conf, f, indent=2)
    print("Made %s.\n1. In it, name each speaker and measure where it stands: [metres right, metres back] from any corner."
          "\n2. Put this key in PipEar's config.h, the same for every speaker: %s" % (path, conf["key"]))


def load(path):
    with open(path, encoding="utf-8") as f:
        conf = json.load(f)
    if not re.fullmatch("[0-9a-f]{32}", conf["key"]) or len(conf["code"]) < 8:
        sys.exit("The key or code in %s looks wrong. Run --setup again." % path)
    return bytes.fromhex(conf["key"]), conf["code"], {n: (float(x), float(y)) for n, (x, y) in conf["ears"].items()}


def main():
    ap = argparse.ArgumentParser(description="Pip's speaker map")
    ap.add_argument("--config", default=os.path.join(HERE, "pip-speakers.json"))
    ap.add_argument("--setup", action="store_true")
    a = ap.parse_args()
    if a.setup:
        return setup(a.config)
    if not os.path.exists(a.config):
        sys.exit("Run this first:  python3 pip_locate.py --setup")
    key, code, ears = load(a.config)
    themap = Map(Signatures(os.path.join(HERE, "pip-gadgets.json")), ears)
    threading.Thread(target=page_server(themap, code, PAGE_PORT).serve_forever, daemon=True).start()
    print("Speaker map: http://%s.local:%d/?code=%s" % (socket.gethostname(), PAGE_PORT, code), flush=True)
    with socket.socket(socket.AF_INET, socket.SOCK_DGRAM) as s:
        s.bind(("", EAR_PORT))
        while True:
            got = unpack(s.recv(1500), key)
            if got:
                themap.add(*got, time.time())


if __name__ == "__main__":
    try:
        main()
    except KeyboardInterrupt:
        pass
