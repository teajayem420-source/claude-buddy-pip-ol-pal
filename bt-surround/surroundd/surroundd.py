#!/usr/bin/env python3
"""
surroundd - turns a Raspberry Pi into a Bluetooth "surround box".

    phone --BT--> built-in adapter --> upmix (stereo -> 5.0) --> per-speaker delay
          --> one USB Bluetooth dongle per speaker --> 5 Bluetooth speakers

Runs as a systemd *user* service, because it needs the user's PipeWire session.
Web control panel: http://<pi-address>:8080

Channel names follow PipeWire:
    FL = front left, FR = front right, FC = center, RL = surround left, RR = surround right
"""
import array
import glob
import json
import logging
import math
import os
import re
import subprocess
import sys
import threading
import time
import wave
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer

import dbus

log = logging.getLogger("surroundd")

CHANNELS = ["FL", "FR", "FC", "RL", "RR"]
LABELS = {"FL": "Front Left", "FR": "Front Right", "FC": "Center",
          "RL": "Surround Left", "RR": "Surround Right"}
MAX_DELAY_MS = 1000
A2DP_SINK_UUID = "0000110b-0000-1000-8000-00805f9b34fb"
MAC_RE = re.compile(r"^([0-9A-F]{2}:){5}[0-9A-F]{2}$")

BLUEZ = "org.bluez"
ADAPTER_IF = "org.bluez.Adapter1"
DEVICE_IF = "org.bluez.Device1"
PROPS_IF = "org.freedesktop.DBus.Properties"

HOME = os.path.expanduser("~")
CONF_DIR = os.path.join(HOME, ".config", "surround")
SETTINGS_PATH = os.path.join(CONF_DIR, "settings.json")
PW_CONF_PATH = os.path.join(HOME, ".config", "pipewire", "pipewire.conf.d", "60-surround.conf")
WEB_DIR = os.path.join(os.path.dirname(os.path.abspath(__file__)), "web")
SOUND_DIR = os.path.join(os.environ.get("XDG_RUNTIME_DIR") or "/tmp", "surround-sounds")
PORT = int(os.environ.get("SURROUND_PORT", "8080"))
PROFILE = os.environ.get("SURROUND_PROFILE", "full")   # "full" or "lite" (Pi Zero W / Pi 1)
LITE = PROFILE == "lite"
POLL_S = 3.0 if LITE else 2.0
RATE = 44100 if LITE else 48000


class ApiError(Exception):
    """An error whose message is shown to the user as-is."""


# --------------------------------------------------------------------------- helpers

def run(cmd, timeout=10):
    try:
        r = subprocess.run(cmd, capture_output=True, text=True, timeout=timeout)
    except (subprocess.TimeoutExpired, FileNotFoundError) as e:
        log.warning("%s failed: %s", cmd[0], e)
        return None
    if r.returncode != 0:
        log.debug("%s exited %s: %s", " ".join(cmd), r.returncode, r.stderr.strip())
    return r


def clamp(value, lo, hi):
    return max(lo, min(hi, value))


def system_bus():
    # A private connection per user keeps dbus-python safe across threads.
    return dbus.SystemBus(private=True)


def managed_objects(bus):
    om = dbus.Interface(bus.get_object(BLUEZ, "/"), "org.freedesktop.DBus.ObjectManager")
    return om.GetManagedObjects()


def set_prop(bus, path, iface, name, value):
    dbus.Interface(bus.get_object(BLUEZ, path), PROPS_IF).Set(iface, name, value)


def mac_to_path(adapter_path, mac):
    return "%s/dev_%s" % (adapter_path, mac.upper().replace(":", "_"))


def is_usb_adapter(hci):
    return "/usb" in os.path.realpath("/sys/class/bluetooth/%s/device" % hci)


def hci_index(hci):
    try:
        return int(hci[3:])
    except ValueError:
        return 999


def dbus_error_text(e):
    return e.get_dbus_message() or e.get_dbus_name() or str(e)


# --------------------------------------------------------------------------- settings

def default_settings():
    return {
        "phone_adapter": None,
        "device_name": "Surround Box",
        "master": {"volume": 0.6, "mute": False},
        "upmix": {"mode": "psd", "rear_delay_ms": 12},
        "channels": {ch: {"adapter": None, "speaker": None, "name": None,
                          "volume": 1.0, "mute": False, "delay_ms": 0} for ch in CHANNELS},
    }


def load_settings():
    s = default_settings()
    try:
        with open(SETTINGS_PATH) as f:
            saved = json.load(f)
    except (OSError, ValueError):
        return s
    for key in ("phone_adapter", "device_name"):
        if key in saved:
            s[key] = saved[key]
    for key in ("master", "upmix"):
        s[key].update(saved.get(key) or {})
    for ch in CHANNELS:
        s["channels"][ch].update((saved.get("channels") or {}).get(ch) or {})
    return s


def save_settings(s):
    os.makedirs(CONF_DIR, exist_ok=True)
    tmp = SETTINGS_PATH + ".tmp"
    with open(tmp, "w") as f:
        json.dump(s, f, indent=2)
    os.replace(tmp, SETTINGS_PATH)


# --------------------------------------------------------------------------- PipeWire config

def pipewire_conf(s):
    quantum, min_quantum = (2048, 1024) if LITE else (1024, 256)
    resample_quality = 0 if LITE else 4
    mode = s["upmix"].get("mode", "psd")
    upmix_on = "false" if mode == "none" else "true"
    method = mode if mode in ("psd", "simple") else "none"
    rear_delay = float(s["upmix"].get("rear_delay_ms", 12))
    positions = " ".join(CHANNELS)
    delay_nodes = "\n".join(
        '                    { type = builtin name = d_%s label = delay '
        'config = { "max-delay" = %.1f } control = { "Delay (s)" = %.4f } }'
        % (ch, MAX_DELAY_MS / 1000, s["channels"][ch]["delay_ms"] / 1000)
        for ch in CHANNELS)
    inputs = " ".join('"d_%s:In"' % ch for ch in CHANNELS)
    outputs = " ".join('"d_%s:Out"' % ch for ch in CHANNELS)
    return """# Generated by surroundd - your edits will be overwritten.
# Phone audio -> upmix_in/upmix_out (stereo -> 5.0) -> surround_sink -> delays -> surround_out
# surroundd links surround_out's channels to the Bluetooth speakers.

context.properties = {
    default.clock.rate          = %(rate)d
    default.clock.allowed-rates = [ 44100 48000 ]
    default.clock.quantum       = %(quantum)d
    default.clock.min-quantum   = %(min_quantum)d
    default.clock.max-quantum   = 8192
}

context.modules = [
    {   name = libpipewire-module-filter-chain
        args = {
            node.description = "Surround 5.0"
            media.name       = "Surround 5.0"
            filter.graph = {
                nodes = [
%(delay_nodes)s
                ]
                inputs  = [ %(inputs)s ]
                outputs = [ %(outputs)s ]
            }
            capture.props = {
                node.name        = "surround_sink"
                media.class      = Audio/Sink
                audio.channels   = 5
                audio.position   = [ %(positions)s ]
                priority.session = 2000
            }
            playback.props = {
                node.name           = "surround_out"
                node.description    = "Surround 5.0 output"
                node.autoconnect    = false
                node.dont-reconnect = true
                audio.channels      = 5
                audio.position      = [ %(positions)s ]
                resample.quality    = %(rq)d
            }
        }
    }
    {   name = libpipewire-module-loopback
        args = {
            node.description = "Phone to surround upmix"
            capture.props = {
                node.name           = "upmix_in"
                audio.position      = [ FL FR ]
                node.autoconnect    = false
                node.dont-reconnect = true
                stream.dont-remix   = true
            }
            playback.props = {
                node.name               = "upmix_out"
                audio.position          = [ FL FR ]
                target.object           = "surround_sink"
                node.dont-reconnect     = true
                channelmix.upmix        = %(upmix_on)s
                channelmix.upmix-method = %(method)s
                channelmix.rear-delay   = %(rear_delay).1f
                resample.quality        = %(rq)d
            }
        }
    }
]
""" % {"rate": RATE, "quantum": quantum, "min_quantum": min_quantum, "delay_nodes": delay_nodes,
       "inputs": inputs, "outputs": outputs, "positions": positions, "rq": resample_quality,
       "upmix_on": upmix_on, "method": method, "rear_delay": rear_delay}


def write_pw_conf(s):
    """Write the PipeWire config. Returns True if it changed."""
    text = pipewire_conf(s)
    try:
        with open(PW_CONF_PATH) as f:
            if f.read() == text:
                return False
    except OSError:
        pass
    os.makedirs(os.path.dirname(PW_CONF_PATH), exist_ok=True)
    tmp = PW_CONF_PATH + ".tmp"
    with open(tmp, "w") as f:
        f.write(text)
    os.replace(tmp, PW_CONF_PATH)
    return True


def restart_pipewire():
    log.info("Restarting PipeWire to load the new surround settings")
    run(["systemctl", "--user", "restart", "pipewire.service", "pipewire-pulse.service",
         "wireplumber.service"], timeout=30)


def pw_dump():
    r = run(["pw-dump"], timeout=15)
    if not r or r.returncode != 0:
        return None
    try:
        return json.loads(r.stdout)
    except ValueError:
        return None


def bt_address(props):
    addr = props.get("api.bluez5.address")
    if addr:
        return str(addr).upper()
    m = re.match(r"bluez_(?:input|output|source|sink)\.([0-9A-Fa-f]{2}(?:[_:][0-9A-Fa-f]{2}){5})",
                 props.get("node.name", ""))
    return m.group(1).replace("_", ":").upper() if m else None


# --------------------------------------------------------------------------- test sounds

def make_sound(path, active, count, period, freq, length_s):
    """Write a 5-channel WAV with `count` tone bursts on the `active` channels."""
    frames = int(RATE * period * count)
    data = array.array("h", bytes(frames * len(CHANNELS) * 2))
    burst = int(RATE * length_s)
    tone = [int(14000 * math.sin(2 * math.pi * freq * i / RATE) * (1 - i / burst) ** 2)
            for i in range(burst)]
    columns = [CHANNELS.index(c) for c in active]
    for b in range(count):
        start = int(b * period * RATE)
        for i, v in enumerate(tone):
            base = (start + i) * len(CHANNELS)
            for c in columns:
                data[base + c] = v
    if sys.byteorder == "big":
        data.byteswap()
    with wave.open(path, "wb") as w:
        w.setnchannels(len(CHANNELS))
        w.setsampwidth(2)
        w.setframerate(RATE)
        w.writeframes(data.tobytes())


# --------------------------------------------------------------------------- the app

class App:
    def __init__(self):
        self.lock = threading.RLock()
        self.vol_lock = threading.Lock()
        self.s = load_settings()
        self.adapters = []          # from the last BlueZ poll
        self.devices = {}           # object path -> device info
        self.messages = {ch: "" for ch in CHANNELS}
        self.busy_adapters = set()
        self.pair_until = 0.0
        self.reconnect_at = {}
        self.reconnecting = set()
        self.audio = {"ok": False, "phone_streaming": False, "ready": set(), "sink_id": None}
        self.speaker_nodes = {}
        self.applied_volumes = {}
        self.default_sink_for = None
        self.player = None
        self.ip = ""
        self.network = ""           # active Wi-Fi connection name ("surround-hotspot" = own network)
        self.bus = None
        self.serial_ports = set()

    def save(self):
        with self.lock:
            save_settings(self.s)

    # ---------------------------------------------------------------- lookups

    def adapter_path(self, address):
        for a in self.adapters:
            if a["address"] == address:
                return a["path"]
        return None

    def phone_adapter(self):
        for a in self.adapters:
            if a["address"] == self.s["phone_adapter"]:
                return a
        return None

    def pick_adapter(self, ch):
        """The dongle that serves channel `ch`: its current one, else a free one."""
        with self.lock:
            c = self.s["channels"][ch]
            if c["adapter"]:
                path = self.adapter_path(c["adapter"])
                if path:
                    return c["adapter"], path
            used = {x["adapter"] for k, x in self.s["channels"].items() if k != ch and x["adapter"]}
            for a in self.adapters:
                if a["address"] != self.s["phone_adapter"] and a["address"] not in used:
                    return a["address"], a["path"]
        raise ApiError("No free Bluetooth dongle. Plug in one USB Bluetooth dongle per speaker.")

    # ---------------------------------------------------------------- Bluetooth polling

    def bt_poll(self):
        if self.bus is None:
            self.bus = system_bus()
        try:
            objs = managed_objects(self.bus)
        except dbus.DBusException as e:
            log.warning("BlueZ is not reachable: %s", dbus_error_text(e))
            self.bus.close()
            self.bus = None
            with self.lock:
                self.adapters, self.devices = [], {}
            return
        adapters, devices = [], {}
        for path, ifaces in objs.items():
            path = str(path)
            if ADAPTER_IF in ifaces:
                p = ifaces[ADAPTER_IF]
                hci = path.rsplit("/", 1)[-1]
                adapters.append({
                    "path": path, "hci": hci, "address": str(p.get("Address", "")).upper(),
                    "powered": bool(p.get("Powered", False)),
                    "discoverable": bool(p.get("Discoverable", False)),
                    "pairable": bool(p.get("Pairable", False)),
                    "alias": str(p.get("Alias", "")), "usb": is_usb_adapter(hci)})
            if DEVICE_IF in ifaces:
                p = ifaces[DEVICE_IF]
                devices[path] = {
                    "path": path, "adapter": str(p.get("Adapter", "")),
                    "address": str(p.get("Address", "")).upper(),
                    "name": str(p.get("Name") or p.get("Alias") or p.get("Address", "")),
                    "paired": bool(p.get("Paired", False)), "trusted": bool(p.get("Trusted", False)),
                    "connected": bool(p.get("Connected", False))}
        adapters.sort(key=lambda a: hci_index(a["hci"]))
        with self.lock:
            self.adapters, self.devices = adapters, devices
            if adapters and not self.phone_adapter():
                builtin = [a for a in adapters if not a["usb"]]
                chosen = (builtin or adapters)[0]
                self.s["phone_adapter"] = chosen["address"]
                self.save()
                log.info("Using %s (%s) for the phone", chosen["hci"], chosen["address"])
        self.bt_housekeeping()
        self.bt_reconnect()

    def bt_housekeeping(self):
        """Keep adapters powered, hidden unless pairing, named, and trust paired phones."""
        with self.lock:
            adapters = list(self.adapters)
            devices = list(self.devices.values())
            phone = self.phone_adapter()
            pairing = time.time() < self.pair_until
            name = self.s["device_name"]
            used = {c["adapter"]: ch for ch, c in self.s["channels"].items() if c["adapter"]}
        bus = self.bus
        for a in adapters:
            is_phone = phone is not None and a["address"] == phone["address"]
            open_window = is_phone and pairing
            alias = name if is_phone else ("%s TX %s" % (name, used.get(a["address"], ""))).strip()
            try:
                if not a["powered"]:
                    set_prop(bus, a["path"], ADAPTER_IF, "Powered", dbus.Boolean(True))
                if a["discoverable"] and not open_window:
                    set_prop(bus, a["path"], ADAPTER_IF, "Discoverable", dbus.Boolean(False))
                if a["pairable"] and not open_window:
                    set_prop(bus, a["path"], ADAPTER_IF, "Pairable", dbus.Boolean(False))
                if a["alias"] != alias:
                    set_prop(bus, a["path"], ADAPTER_IF, "Alias", dbus.String(alias))
            except dbus.DBusException as e:
                log.debug("Adapter %s: %s", a["hci"], dbus_error_text(e))
        if phone:
            for d in devices:
                if d["adapter"] == phone["path"] and d["paired"] and not d["trusted"]:
                    try:
                        set_prop(bus, d["path"], DEVICE_IF, "Trusted", dbus.Boolean(True))
                        log.info("Trusted phone %s", d["name"])
                    except dbus.DBusException as e:
                        log.debug("Trust %s: %s", d["name"], dbus_error_text(e))

    def bt_reconnect(self):
        """Reconnect assigned speakers that are switched on but not connected."""
        now = time.time()
        todo = []
        with self.lock:
            for ch, c in self.s["channels"].items():
                if not c["speaker"] or ch in self.reconnecting or now < self.reconnect_at.get(ch, 0):
                    continue
                path = self.adapter_path(c["adapter"]) if c["adapter"] else None
                if not path or path in self.busy_adapters:
                    continue
                dev = self.devices.get(mac_to_path(path, c["speaker"]))
                if dev and not dev["connected"]:
                    self.reconnecting.add(ch)
                    self.reconnect_at[ch] = now + 20
                    todo.append((ch, dev["path"]))
        for ch, path in todo:
            threading.Thread(target=self._connect, args=(ch, path), daemon=True).start()

    def _connect(self, ch, path):
        bus = None
        try:
            bus = system_bus()
            dbus.Interface(bus.get_object(BLUEZ, path), DEVICE_IF).Connect(timeout=30)
            log.info("%s speaker connected", LABELS[ch])
        except dbus.DBusException as e:
            log.debug("%s speaker not reachable: %s", LABELS[ch], dbus_error_text(e))
        finally:
            if bus:
                bus.close()
            with self.lock:
                self.reconnecting.discard(ch)

    # ---------------------------------------------------------------- audio polling

    def audio_poll(self):
        objs = pw_dump()
        if objs is None:
            with self.lock:
                self.audio.update(ok=False, phone_streaming=False, ready=set(), sink_id=None)
            return
        nodes, ports, links = {}, [], []
        for o in objs:
            kind = o.get("type", "")
            info = o.get("info") or {}
            props = info.get("props") or {}
            if kind.endswith(":Node"):
                nodes[o["id"]] = props
            elif kind.endswith(":Port"):
                ports.append({"id": o["id"], "node": props.get("node.id"), "dir": info.get("direction"),
                              "ch": props.get("audio.channel"),
                              "monitor": props.get("port.monitor") in (True, "true")})
            elif kind.endswith(":Link"):
                links.append({"id": o["id"], "on": info.get("output-node-id"),
                              "op": info.get("output-port-id"), "in": info.get("input-node-id"),
                              "ip": info.get("input-port-id")})

        by_name = {p.get("node.name"): nid for nid, p in nodes.items()}
        sink, out, upmix_in = by_name.get("surround_sink"), by_name.get("surround_out"), by_name.get("upmix_in")

        with self.lock:
            speaker_addrs = {c["speaker"].upper(): ch for ch, c in self.s["channels"].items() if c["speaker"]}
        speakers, phone_sources = {}, []
        for nid, p in nodes.items():
            addr = bt_address(p)
            if not addr:
                continue
            media_class = p.get("media.class")
            if media_class == "Audio/Sink" and addr in speaker_addrs:
                speakers[speaker_addrs[addr]] = nid
            elif media_class == "Audio/Source" and addr not in speaker_addrs:
                phone_sources.append(nid)

        def node_ports(nid, direction):
            return [p for p in ports if p["node"] == nid and p["dir"] == direction and not p["monitor"]]

        def port_for(nid, direction, ch):
            for p in node_ports(nid, direction):
                if p["ch"] == ch:
                    return p["id"]
            return None

        desired = set()
        if upmix_in is not None:
            for src in phone_sources:
                for ch in ("FL", "FR"):
                    o = port_for(src, "output", ch) or port_for(src, "output", "MONO")
                    i = port_for(upmix_in, "input", ch)
                    if o is not None and i is not None:
                        desired.add((o, i))
        if out is not None:
            for ch, nid in speakers.items():
                o = port_for(out, "output", ch)
                if o is None:
                    continue
                for p in node_ports(nid, "input"):    # a stereo speaker gets the channel on both sides
                    desired.add((o, p["id"]))

        managed_inputs = set(speakers.values()) | ({upmix_in} if upmix_in is not None else set())
        for link in links:
            if link["in"] in managed_inputs or (out is not None and link["on"] == out):
                if (link["op"], link["ip"]) not in desired:
                    run(["pw-link", "-d", str(link["id"])])
        existing = {(link["op"], link["ip"]) for link in links}
        for o, i in desired - existing:
            run(["pw-link", str(o), str(i)])

        with self.lock:
            self.speaker_nodes = speakers
            self.audio.update(ok=sink is not None and out is not None,
                              phone_streaming=bool(phone_sources) and upmix_in is not None,
                              ready=set(speakers), sink_id=sink)
        with self.vol_lock:
            self.applied_volumes = {k: v for k, v in self.applied_volumes.items() if k in nodes}
        self.apply_volumes()
        if sink is not None and self.default_sink_for != sink:
            run(["wpctl", "set-default", str(sink)])
            self.default_sink_for = sink

    def apply_volumes(self):
        with self.lock:
            targets = [(nid, self.s["channels"][ch]["volume"], self.s["channels"][ch]["mute"])
                       for ch, nid in self.speaker_nodes.items()]
            if self.audio["sink_id"] is not None:
                targets.append((self.audio["sink_id"], self.s["master"]["volume"], self.s["master"]["mute"]))
        with self.vol_lock:
            for nid, volume, mute in targets:
                want = (round(volume, 3), bool(mute))
                if self.applied_volumes.get(nid) == want:
                    continue
                run(["wpctl", "set-volume", str(nid), "%.3f" % volume])
                run(["wpctl", "set-mute", str(nid), "1" if mute else "0"])
                self.applied_volumes[nid] = want

    def apply_delay(self, ch, ms):
        sink = self.audio["sink_id"]
        if sink is not None:
            run(["pw-cli", "set-param", str(sink), "Props",
                 '{ params = [ "d_%s:Delay (s)" %.4f ] }' % (ch, ms / 1000)])

    # ---------------------------------------------------------------- API actions

    def state(self):
        with self.lock:
            phone = self.phone_adapter()
            used = {c["adapter"]: ch for ch, c in self.s["channels"].items() if c["adapter"]}
            adapters = []
            for a in self.adapters:
                if phone and a["address"] == phone["address"]:
                    role = "Phone"
                elif a["address"] in used:
                    role = LABELS[used[a["address"]]]
                else:
                    role = "Free"
                adapters.append({"hci": a["hci"], "address": a["address"], "usb": a["usb"], "role": role})
            phones = [d["name"] for d in self.devices.values()
                      if phone and d["adapter"] == phone["path"] and d["connected"]]
            channels = []
            for ch in CHANNELS:
                c = self.s["channels"][ch]
                path = self.adapter_path(c["adapter"]) if c["adapter"] else None
                dev = self.devices.get(mac_to_path(path, c["speaker"])) if path and c["speaker"] else None
                if not c["speaker"]:
                    status = "empty"
                elif not path:
                    status = "dongle-missing"
                elif not dev:
                    status = "not-paired"
                elif dev["connected"] and ch in self.audio["ready"]:
                    status = "ready"
                elif dev["connected"]:
                    status = "connecting"
                else:
                    status = "offline"
                channels.append({"ch": ch, "label": LABELS[ch], "speaker": c["speaker"], "name": c["name"],
                                 "volume": c["volume"], "mute": c["mute"], "delay_ms": c["delay_ms"],
                                 "status": status, "message": self.messages[ch]})
            return {"name": self.s["device_name"], "profile": PROFILE, "ip": self.ip, "port": PORT,
                    "network": self.network, "hotspot": self.network == "surround-hotspot",
                    "master": dict(self.s["master"]), "upmix": dict(self.s["upmix"]),
                    "phone": {"pairing_seconds": max(0, int(self.pair_until - time.time())),
                              "connected": phones, "streaming": self.audio["phone_streaming"]},
                    "audio_ok": self.audio["ok"], "adapters": adapters, "channels": channels}

    def set_master(self, data):
        with self.lock:
            m = self.s["master"]
            if "volume" in data:
                m["volume"] = clamp(float(data["volume"]), 0.0, 1.0)
            if "delta" in data:
                m["volume"] = clamp(m["volume"] + float(data["delta"]), 0.0, 1.0)
            if "mute" in data:
                m["mute"] = bool(data["mute"])
            if data.get("toggle_mute"):
                m["mute"] = not m["mute"]
            self.save()
            result = dict(m)
        self.apply_volumes()
        return result

    def set_channel(self, data):
        ch = channel_of(data)
        delay = None
        with self.lock:
            c = self.s["channels"][ch]
            if "volume" in data:
                c["volume"] = clamp(float(data["volume"]), 0.0, 1.0)
            if "mute" in data:
                c["mute"] = bool(data["mute"])
            if "delay_ms" in data:
                c["delay_ms"] = delay = int(clamp(float(data["delay_ms"]), 0, MAX_DELAY_MS))
            self.save()
            settings = json.loads(json.dumps(self.s))
        if delay is not None:
            self.apply_delay(ch, delay)
            write_pw_conf(settings)        # so the delay survives a restart
        self.apply_volumes()

    def set_upmix(self, data):
        mode = data.get("mode", "psd")
        if mode not in ("psd", "simple", "none"):
            raise ApiError("Unknown upmix mode")
        with self.lock:
            self.s["upmix"]["mode"] = mode
            if "rear_delay_ms" in data:
                self.s["upmix"]["rear_delay_ms"] = clamp(float(data["rear_delay_ms"]), 0, 50)
            self.save()
            settings = json.loads(json.dumps(self.s))
        if write_pw_conf(settings):
            threading.Thread(target=restart_pipewire, daemon=True).start()

    def pair_phone(self, seconds=180):
        with self.lock:
            phone = self.phone_adapter()
        if not phone:
            raise ApiError("No Bluetooth adapter found for the phone.")
        bus = system_bus()
        try:
            for key, value in (("PairableTimeout", dbus.UInt32(seconds)),
                               ("DiscoverableTimeout", dbus.UInt32(seconds)),
                               ("Pairable", dbus.Boolean(True)),
                               ("Discoverable", dbus.Boolean(True))):
                set_prop(bus, phone["path"], ADAPTER_IF, key, value)
        finally:
            bus.close()
        with self.lock:
            self.pair_until = time.time() + seconds
        log.info("Phone pairing open for %ss", seconds)

    def scan(self, data):
        ch = channel_of(data)
        address, path = self.pick_adapter(ch)
        with self.lock:
            if path in self.busy_adapters:
                raise ApiError("That dongle is busy. Try again in a moment.")
            self.busy_adapters.add(path)
        bus = system_bus()
        try:
            adapter = dbus.Interface(bus.get_object(BLUEZ, path), ADAPTER_IF)
            start_discovery(adapter)
            time.sleep(clamp(float(data.get("seconds", 12)), 5, 30))
            stop_discovery(adapter)
            objs = managed_objects(bus)
        finally:
            bus.close()
            with self.lock:
                self.busy_adapters.discard(path)
        found = []
        for obj_path, ifaces in objs.items():
            d = ifaces.get(DEVICE_IF)
            if not d or str(d.get("Adapter")) != path:
                continue
            if "RSSI" not in d and not d.get("Paired"):
                continue
            uuids = [str(u).lower() for u in d.get("UUIDs", [])]
            device_class = int(d.get("Class", 0))
            mac = str(d.get("Address", "")).upper()
            found.append({"address": mac, "name": str(d.get("Name") or d.get("Alias") or mac),
                          "rssi": int(d["RSSI"]) if "RSSI" in d else None,
                          "audio": A2DP_SINK_UUID in uuids or ((device_class >> 8) & 0x1F) == 0x04})
        found.sort(key=lambda f: (not f["audio"], -(f["rssi"] if f["rssi"] is not None else -999)))
        return {"adapter": address, "devices": found}

    def assign(self, data):
        ch = channel_of(data)
        mac = str(data.get("address", "")).upper()
        if not MAC_RE.match(mac):
            raise ApiError("That is not a Bluetooth address.")
        address, path = self.pick_adapter(ch)
        with self.lock:
            if path in self.busy_adapters:
                raise ApiError("That dongle is busy. Try again in a moment.")
            self.busy_adapters.add(path)
            self.messages[ch] = "Pairing..."
        threading.Thread(target=self._assign, args=(ch, address, path, mac, str(data.get("name") or mac)),
                         daemon=True).start()

    def _assign(self, ch, address, path, mac, name):
        bus = None
        try:
            bus = system_bus()
            objs = managed_objects(bus)
            # Forget this speaker on every other adapter so it can't connect to the wrong one.
            for obj_path, ifaces in objs.items():
                d = ifaces.get(DEVICE_IF)
                if d and str(d.get("Address", "")).upper() == mac and str(d.get("Adapter")) != path:
                    dbus.Interface(bus.get_object(BLUEZ, str(d["Adapter"])), ADAPTER_IF).RemoveDevice(obj_path)
            dev_path = mac_to_path(path, mac)
            if dev_path not in managed_objects(bus):
                self.messages[ch] = "Looking for the speaker..."
                adapter = dbus.Interface(bus.get_object(BLUEZ, path), ADAPTER_IF)
                start_discovery(adapter)
                deadline = time.time() + 20
                while time.time() < deadline and dev_path not in managed_objects(bus):
                    time.sleep(1)
                stop_discovery(adapter)
                if dev_path not in managed_objects(bus):
                    raise ApiError("Speaker not found. Is it in pairing mode?")
            dev = dbus.Interface(bus.get_object(BLUEZ, dev_path), DEVICE_IF)
            props = dbus.Interface(bus.get_object(BLUEZ, dev_path), PROPS_IF)
            if not bool(props.Get(DEVICE_IF, "Paired")):
                self.messages[ch] = "Pairing..."
                dev.Pair(timeout=60)
            props.Set(DEVICE_IF, "Trusted", dbus.Boolean(True))
            self.messages[ch] = "Connecting..."
            dev.Connect(timeout=30)
            with self.lock:
                c = self.s["channels"][ch]
                old_speaker, old_adapter = c["speaker"], c["adapter"]
                for k, other in self.s["channels"].items():
                    if k != ch and other["speaker"] and other["speaker"].upper() == mac:
                        other.update(speaker=None, name=None, adapter=None)
                c.update(adapter=address, speaker=mac, name=name)
                self.save()
                self.messages[ch] = ""
                old_path = self.adapter_path(old_adapter) if old_adapter else None
            if old_speaker and old_path and old_speaker.upper() != mac:
                try:
                    dbus.Interface(bus.get_object(BLUEZ, old_path), ADAPTER_IF).RemoveDevice(
                        mac_to_path(old_path, old_speaker))
                except dbus.DBusException:
                    pass
            log.info("%s is now %s (%s) on %s", LABELS[ch], name, mac, address)
        except ApiError as e:
            self.messages[ch] = str(e)
        except dbus.DBusException as e:
            self.messages[ch] = "Pairing failed: %s. Put the speaker in pairing mode and try again." % dbus_error_text(e)
        finally:
            if bus:
                bus.close()
            with self.lock:
                self.busy_adapters.discard(path)

    def unassign(self, data):
        ch = channel_of(data)
        with self.lock:
            c = self.s["channels"][ch]
            path = self.adapter_path(c["adapter"]) if c["adapter"] else None
            speaker = c["speaker"]
            c.update(speaker=None, name=None, adapter=None)
            self.messages[ch] = ""
            self.save()
        if path and speaker:
            bus = system_bus()
            try:
                dbus.Interface(bus.get_object(BLUEZ, path), ADAPTER_IF).RemoveDevice(mac_to_path(path, speaker))
            except dbus.DBusException:
                pass
            finally:
                bus.close()

    def play_test(self, data):
        kind = data.get("kind")
        if kind == "identify":
            active, count, period, freq, length = [channel_of(data)], 3, 0.35, 880, 0.15
        elif kind == "sync":
            ch = channel_of(data)
            active, count, period, freq, length = sorted({"FC", ch}), 10, 1.0, 2000, 0.012
        elif kind == "all":
            active, count, period, freq, length = list(CHANNELS), 10, 1.0, 2000, 0.012
        else:
            raise ApiError("Unknown test sound")
        os.makedirs(SOUND_DIR, exist_ok=True)
        path = os.path.join(SOUND_DIR, "%s-%s-%d.wav" % (kind, "-".join(active), RATE))
        if not os.path.exists(path):
            make_sound(path, active, count, period, freq, length)
        with self.lock:
            if self.player and self.player.poll() is None:
                self.player.terminate()
            self.player = subprocess.Popen(
                ["pw-play", "--target", "surround_sink", "--channel-map", ",".join(CHANNELS), path],
                stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)

    # ---------------------------------------------------------------- Pico USB remote

    def serial_watch(self):
        while True:
            for dev in glob.glob("/dev/ttyACM*"):
                if dev not in self.serial_ports:
                    self.serial_ports.add(dev)
                    threading.Thread(target=self.serial_read, args=(dev,), daemon=True).start()
            time.sleep(5)

    def serial_read(self, dev):
        import tty
        fd = None
        try:
            fd = os.open(dev, os.O_RDONLY | os.O_NOCTTY)
            tty.setraw(fd)
            log.info("Listening for a Pico remote on %s", dev)
            buf = b""
            while True:
                chunk = os.read(fd, 256)
                if not chunk:
                    break
                buf += chunk
                while b"\n" in buf:
                    line, buf = buf.split(b"\n", 1)
                    self.remote_command(line.decode(errors="ignore").strip())
        except OSError as e:
            log.debug("%s: %s", dev, e)
        finally:
            if fd is not None:
                os.close(fd)
            self.serial_ports.discard(dev)

    def remote_command(self, line):
        parts = line.split()
        if len(parts) < 2 or parts[0] != "SURROUND":
            return
        try:
            if parts[1] == "vol" and len(parts) > 2:
                self.set_master({"delta": float(parts[2])})
            elif parts[1] == "mute":
                self.set_master({"toggle_mute": True})
            elif parts[1] == "pair":
                self.pair_phone()
            elif parts[1] == "sync":
                self.play_test({"kind": "all"})
        except (ApiError, ValueError, dbus.DBusException) as e:
            log.warning("Remote command %r failed: %s", line, e)

    def refresh_ip(self):
        r = run(["hostname", "-I"])
        if r and r.stdout.split():
            self.ip = r.stdout.split()[0]
        network = ""
        r = run(["nmcli", "-t", "-f", "NAME,TYPE", "connection", "show", "--active"])
        if r and r.returncode == 0:
            for line in r.stdout.splitlines():
                name, _, kind = line.rpartition(":")
                if kind == "802-11-wireless":
                    network = name.replace("\\:", ":")
                    break
        self.network = network


def channel_of(data):
    ch = data.get("ch")
    if ch not in CHANNELS:
        raise ApiError("Unknown channel")
    return ch


def start_discovery(adapter):
    try:
        adapter.SetDiscoveryFilter(dbus.Dictionary({"Transport": "bredr"}, signature="sv"))
    except dbus.DBusException:
        pass
    try:
        adapter.StartDiscovery()
    except dbus.DBusException as e:
        if "InProgress" not in (e.get_dbus_name() or ""):
            raise ApiError("Could not start scanning: %s" % dbus_error_text(e))


def stop_discovery(adapter):
    try:
        adapter.StopDiscovery()
    except dbus.DBusException:
        pass


# --------------------------------------------------------------------------- web server

class Handler(BaseHTTPRequestHandler):
    app = None

    def log_message(self, fmt, *args):
        pass

    def send_json(self, code, obj):
        body = json.dumps(obj).encode()
        self.send_response(code)
        self.send_header("Content-Type", "application/json")
        self.send_header("Content-Length", str(len(body)))
        self.send_header("Cache-Control", "no-store")
        self.end_headers()
        self.wfile.write(body)

    def do_GET(self):
        if self.path in ("/", "/index.html"):
            with open(os.path.join(WEB_DIR, "index.html"), "rb") as f:
                body = f.read()
            self.send_response(200)
            self.send_header("Content-Type", "text/html; charset=utf-8")
            self.send_header("Content-Length", str(len(body)))
            self.end_headers()
            self.wfile.write(body)
        elif self.path == "/api/state":
            self.send_json(200, self.app.state())
        else:
            self.send_json(404, {"error": "Not found"})

    def do_POST(self):
        # Requiring JSON stops other web pages from sending commands to the box.
        if "application/json" not in (self.headers.get("Content-Type") or ""):
            return self.send_json(415, {"error": "Send JSON"})
        length = int(self.headers.get("Content-Length") or 0)
        if length > 65536:
            return self.send_json(413, {"error": "Too large"})
        try:
            data = json.loads(self.rfile.read(length) or b"{}")
            if not isinstance(data, dict):
                raise ValueError
        except ValueError:
            return self.send_json(400, {"error": "Bad JSON"})
        app = self.app
        routes = {
            "/api/master": app.set_master,
            "/api/channel": app.set_channel,
            "/api/upmix": app.set_upmix,
            "/api/pair_phone": lambda d: app.pair_phone(),
            "/api/scan": app.scan,
            "/api/assign": app.assign,
            "/api/unassign": app.unassign,
            "/api/test": app.play_test,
        }
        fn = routes.get(self.path)
        if not fn:
            return self.send_json(404, {"error": "Not found"})
        try:
            result = fn(data)
            self.send_json(200, result if result is not None else {"ok": True})
        except ApiError as e:
            self.send_json(400, {"error": str(e)})
        except dbus.DBusException as e:
            self.send_json(500, {"error": "Bluetooth error: %s" % dbus_error_text(e)})
        except (KeyError, TypeError, ValueError) as e:
            self.send_json(400, {"error": "Bad request: %s" % e})


def forever(name, fn, interval):
    while True:
        try:
            fn()
        except Exception:
            log.exception("%s failed", name)
        time.sleep(interval)


def main():
    logging.basicConfig(level=logging.INFO, format="%(levelname)s %(message)s")
    app = App()
    if "--write-config" in sys.argv:
        write_pw_conf(app.s)
        print("Wrote", PW_CONF_PATH)
        return
    if write_pw_conf(app.s):
        restart_pipewire()
    for name, fn, interval in (("bluetooth", app.bt_poll, POLL_S),
                               ("audio", app.audio_poll, POLL_S),
                               ("ip", app.refresh_ip, 30)):
        threading.Thread(target=forever, args=(name, fn, interval), daemon=True).start()
    threading.Thread(target=app.serial_watch, daemon=True).start()
    Handler.app = app
    server = ThreadingHTTPServer(("0.0.0.0", PORT), Handler)
    server.daemon_threads = True
    log.info("Surround box running (%s profile) - control page on port %d", PROFILE, PORT)
    server.serve_forever()


if __name__ == "__main__":
    main()
