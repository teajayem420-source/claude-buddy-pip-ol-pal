#!/usr/bin/env python3
"""Pip-Guard for macOS and Linux: read-only safety checks. Writes guard.json (desktop Pip and the status line read it).

  python3 pip_guard.py            check now
  python3 pip_guard.py --accept   "Mark changes as safe": what's there now becomes normal

It only looks. It never changes a setting, and it stores only names and fingerprints (hashes), never file contents.
"""
import datetime
import glob
import hashlib
import json
import os
import platform
import re
import subprocess
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
HOME = os.path.expanduser("~")
SYSTEM = platform.system()
ACCEPT = "--accept" in sys.argv
issues = []


def add(level, say, detail):
    issues.append({"level": level, "say": say, "detail": detail})


def run(cmd, timeout=20):
    try:
        return subprocess.run(cmd, capture_output=True, text=True, timeout=timeout).stdout
    except Exception:
        return None


def sha(p):
    try:
        with open(p, "rb") as f:
            return hashlib.sha256(f.read()).hexdigest()
    except Exception:
        return None


# ---------- protection that should be switched on
def mac_protection():
    fw = run(["/usr/libexec/ApplicationFirewall/socketfilterfw", "--getglobalstate"])
    if fw is not None and "disabled" in fw.lower():
        add("warn", "the firewall is off", "The macOS firewall is off. Turn it on in System Settings > Network > Firewall.")
    gk = run(["spctl", "--status"])
    if gk is not None and "disabled" in gk.lower():
        add("high", "Gatekeeper is off", "Gatekeeper normally stops apps from unknown developers. Someone turned it off (spctl). Turn it back on with: sudo spctl --master-enable")
    sip = run(["csrutil", "status"])
    if sip is not None and "disabled" in sip.lower():
        add("high", "System Integrity Protection is off", "SIP protects macOS's own files. It can only be turned off from Recovery mode. If you didn't do that, turn it back on (Recovery > Terminal > csrutil enable).")
    fv = run(["fdesetup", "status"])
    if fv is not None and "off" in fv.lower():
        add("warn", "FileVault is off", "Your disk isn't encrypted, so anyone with the Mac could read your files. Turn on FileVault in System Settings > Privacy & Security.")


def linux_protection():
    out = run(["ufw", "status"])
    if out and "inactive" in out.lower():
        add("warn", "the firewall (ufw) is off", "The ufw firewall is installed but off. Turn it on with: sudo ufw enable")
    fd = run(["firewall-cmd", "--state"])
    if fd and "not running" in fd.lower():
        add("warn", "the firewall (firewalld) is off", "firewalld isn't running. Start it with: sudo systemctl enable --now firewalld")
    try:
        root_ok = re.search(r"(?mi)^\s*PermitRootLogin\s+yes", open("/etc/ssh/sshd_config").read())
        ssh_on = any((run(["systemctl", "is-active", n]) or "").strip() == "active" for n in ("ssh", "sshd"))
        if root_ok and ssh_on:
            add("warn", "SSH allows root to log in", "The SSH server lets 'root' sign in directly. Set PermitRootLogin no in /etc/ssh/sshd_config.")
    except Exception:
        pass


# ---------- things that run automatically or change how tools behave (compared with the baseline)
def startup_items():
    pats = []
    if SYSTEM == "Darwin":
        pats = [HOME + "/Library/LaunchAgents/*.plist", "/Library/LaunchAgents/*.plist", "/Library/LaunchDaemons/*.plist"]
    else:
        pats = [HOME + "/.config/autostart/*.desktop", "/etc/xdg/autostart/*.desktop", HOME + "/.config/systemd/user/*.service",
                "/etc/systemd/system/*.service", "/etc/cron.d/*", "/etc/profile.d/*"]
    items = {}
    for pat in pats:
        for p in glob.glob(pat):
            items[p] = sha(p) or ""
    cron = run(["crontab", "-l"])
    if cron:
        items["crontab (your scheduled jobs)"] = hashlib.sha256(cron.encode()).hexdigest()
    return items


def watched_files():
    files = [HOME + "/.claude/settings.json", HOME + "/.claude/settings.local.json", HOME + "/.claude.json",
             HOME + "/.bashrc", HOME + "/.bash_profile", HOME + "/.profile", HOME + "/.zshrc", HOME + "/.zprofile",
             HOME + "/.config/fish/config.fish", HOME + "/.ssh/authorized_keys"]
    out = {}
    for p in files:
        h = sha(p)
        if h:
            if p.endswith(".claude.json"):   # this one changes all the time; only watch its MCP servers
                try:
                    h = hashlib.sha256(json.dumps(json.load(open(p)).get("mcpServers", {}), sort_keys=True).encode()).hexdigest()
                except Exception:
                    continue
            out[p] = h
    return out


# ---------- Wi-Fi and Bluetooth
def wifi():
    """returns (ssid, open?, ids of open networks with the same name) or None"""
    if SYSTEM == "Linux":
        out = run(["nmcli", "-t", "-f", "ACTIVE,SSID,SECURITY,BSSID", "dev", "wifi"])
        if not out:
            return None
        rows = [re.split(r"(?<!\\):", l) for l in out.splitlines() if l]
        cur = next((r for r in rows if len(r) >= 3 and r[0] == "yes"), None)
        if not cur:
            return None
        ssid, sec = cur[1], cur[2].strip()
        is_open = sec in ("", "--") or "WEP" in sec
        twin = [] if is_open else ["%s | %s" % (ssid, r[3] if len(r) > 3 else "") for r in rows if len(r) >= 3 and r[0] != "yes" and r[1] == ssid and r[2].strip() in ("", "--")]
        return ssid, is_open, twin
    if SYSTEM == "Darwin":
        out = run(["system_profiler", "SPAirPortDataType"], timeout=40)
        if not out or "Current Network Information:" not in out:
            return None
        block = out.split("Current Network Information:", 1)[1]
        m = re.search(r"^\s+(.+?):\s*$", block, re.M)
        sec = re.search(r"Security:\s*(.+)", block)
        ssid = m.group(1).strip() if m else "this Wi-Fi"
        s = sec.group(1).strip() if sec else ""
        is_open = s.lower() in ("none", "open") or "wep" in s.lower()
        twin = []
        other = out.split("Other Local Wi-Fi Networks:", 1)
        if not is_open and len(other) > 1:
            for name, osec in re.findall(r"^\s+(.+?):\s*\n(?:\s+.+\n)*?\s+Security:\s*(.+)", other[1], re.M):
                if name.strip() == ssid and osec.strip().lower() in ("none", "open"):
                    twin = [ssid + " | "]   # macOS hides the maker address
        return ssid, is_open, twin
    return None


def bluetooth():
    devs = {}
    if SYSTEM == "Darwin":
        out = run(["system_profiler", "SPBluetoothDataType", "-json"], timeout=40)
        try:
            data = json.loads(out)["SPBluetoothDataType"][0]
            for key in ("device_connected", "device_not_connected", "devices_list"):
                for entry in data.get(key, []) or []:
                    for name, info in entry.items():
                        addr = (info or {}).get("device_address", name)
                        devs[addr] = name
        except Exception:
            pass
    else:
        out = run(["bluetoothctl", "devices", "Paired"]) or run(["bluetoothctl", "paired-devices"])
        for line in (out or "").splitlines():
            m = re.match(r"Device\s+([0-9A-F:]{17})\s+(.*)", line.strip(), re.I)
            if m:
                devs[m.group(1)] = m.group(2)
    return devs


# ---------- gadgets nearby: cameras, plate readers, camera glasses, skimmers, hacker tools, trackers
# What each gadget looks like over the air comes from SquachWatch-CYD by skizzophrenic (GPL-3.0), turned into
# pip-gadgets.json by make-guard-gadgets.ps1. Only listens; nothing is sent to the gadgets.
GADGET_WORDS = {"FLOCK": "Flock plate camera", "AXON": "police body camera", "META": "camera glasses", "SKIMMER": "card skimmer",
                "RAVEN": "gunshot microphone", "AIRTAG": "AirTag", "DRONE": "drone", "ALPR": "plate reader", "CAMERA": "camera",
                "SAMSUNG_TAG": "Samsung SmartTag", "GOOGLE_TAG": "Find Hub tracker", "TILE": "Tile tracker", "RING": "Ring camera",
                "HACKER": "hacker gadget"}
TRACKERS = {"AIRTAG", "SAMSUNG_TAG", "GOOGLE_TAG", "TILE"}
QUIET = {"IBEACON", "LISTENER", "LORAWAN", "MINE"}


def load_sig():
    try:
        return json.load(open(os.path.join(HERE, "pip-gadgets.json"), encoding="utf-8"))
    except Exception:
        return None


def ssid_gadget(sig, ssid):
    if ssid == "Flock":
        return ("FLOCK", "Flock", "HIGH")
    for r in sig.get("ssid", []):
        if ssid.upper().startswith(r["prefix"].upper()):
            return (r["type"], "%s (%s)" % (r["name"], ssid), "HIGH")
    return None


def oui_gadget(sig, mac):
    pre = mac.upper()[:8]
    for r in sig.get("oui", []):
        if r["p"] == pre:
            return (r["type"], r["name"], r.get("conf", "HIGH"))
    return None


def ble_gadget(sig, name, mac, public, uuids, svc, mfg):
    """uuids: 16-bit service ids; svc: {16-bit id: bytes}; mfg: {company id: bytes after the id}. Mirrors the watch's detect.cpp."""
    apple = mfg.get(0x004C, b"")
    if apple[:2] in (b"\x12\x19", b"\x12\x02") or (apple[:2] == b"\x07\x19" and apple[3:5] == b"\x00\x55"):
        return ("AIRTAG", "away from its owner" if apple[:2] == b"\x12\x19" else "Find My", "HIGH")
    if 0xFFFA in svc:
        return ("DRONE", "Remote ID", "HIGH")
    if 0xFEAA in svc and svc[0xFEAA][:1] in (b"\x40", b"\x41"):
        return ("GOOGLE_TAG", "Find Hub", "HIGH")
    for u in list(uuids) + list(svc):
        for r in sig.get("uuid", []):
            if r["id"] == u:
                return (r["type"], r["name"], "HIGH")
    for cid in mfg:
        for r in sig.get("mfg", []):
            if r["id"] == cid and r["type"] != "AIRTAG":   # Apple's code alone is every iPhone
                return (r["type"], r["name"], "HIGH")
    if name:
        for r in sig.get("names", []):
            if name.upper().startswith(r["name"].upper()):
                return (r["type"], name, "HIGH")
        if re.fullmatch(r"\d{10}", name) or re.fullmatch(r"FS-[0-9A-Fa-f]+", name):
            return ("FLOCK", name, "HIGH")
    if public and mac:
        return oui_gadget(sig, mac)
    return None


def uuid16(s):
    s = s.strip().lower()
    m = re.fullmatch(r"0000([0-9a-f]{4})-0000-1000-8000-00805f9b34fb", s)
    if m:
        return int(m.group(1), 16)
    if re.fullmatch(r"(0x)?[0-9a-f]{4}", s):
        return int(s[-4:], 16)
    return None


def parse_bluetoothctl_info(text):
    """Linux: the parts of `bluetoothctl info` the gadget check needs."""
    name, public, uuids, svc, mfg, rssi = "", False, [], {}, {}, None
    key, kind, buf = None, None, b""
    def flush():
        if kind == "mfg" and key is not None:
            mfg[key] = buf
        if kind == "svc" and key is not None:
            svc[key] = buf
    for line in text.splitlines():
        s = line.strip()
        m = re.match(r"Device\s+[0-9A-F:]{17}\s+\((\w+)\)", s, re.I)
        if m:
            public = m.group(1).lower() == "public"
        if s.startswith("Name:"):
            name = s[5:].strip()
        m = re.match(r"RSSI:.*?(-\d+)", s)
        if m:
            rssi = int(m.group(1))
        m = re.match(r"UUID:.*\(([0-9a-fA-F-]{36})\)", s)
        if m and uuid16(m.group(1)) is not None:
            uuids.append(uuid16(m.group(1)))
        m = re.match(r"(ManufacturerData|ServiceData)\.?\s*Key:\s*(\S+)", s)
        if m:
            flush()
            kind = "mfg" if m.group(1).startswith("Manu") else "svc"
            key = int(m.group(2), 16) if kind == "mfg" else uuid16(m.group(2))
            buf = b""
            continue
        m = re.match(r"(?:ManufacturerData|ServiceData)\.?\s*Value:\s*$", s)
        if m:
            continue
        if kind and re.match(r"^([0-9a-f]{2}\s)+", s + " "):
            hexes = re.findall(r"\b[0-9a-f]{2}\b", s.split("  ")[0])
            buf += bytes(int(h, 16) for h in hexes)
        elif kind and s and not re.match(r"^[0-9a-f]{2}\b", s):
            flush()
            kind = None
    flush()
    return name, public, uuids, svc, mfg, rssi


def ble_nearby_linux(seconds=6):
    out = []
    if not run(["bluetoothctl", "--timeout", str(seconds), "scan", "on"], timeout=seconds + 10) and run(["bluetoothctl", "show"]) is None:
        return out
    devs = run(["bluetoothctl", "devices"]) or ""
    for mac in re.findall(r"Device\s+([0-9A-F:]{17})", devs, re.I)[:80]:
        info = run(["bluetoothctl", "info", mac], timeout=5) or ""
        if "RSSI" not in info:   # not heard in this scan (only remembered)
            continue
        out.append((mac,) + parse_bluetoothctl_info(info))   # mac, name, public, uuids, svc, mfg, rssi
    return out


def ble_nearby_mac(seconds=6):
    """macOS: needs PyObjC (pip3 install pyobjc-framework-CoreBluetooth). Without it, this part is skipped."""
    try:
        import objc
        from Foundation import NSObject, NSRunLoop, NSDate
        import CoreBluetooth as CB
    except Exception:
        return None
    found = {}

    class Delegate(NSObject):
        def centralManagerDidUpdateState_(self, m):
            if m.state() == 5:   # powered on
                m.scanForPeripheralsWithServices_options_(None, None)

        def centralManager_didDiscoverPeripheral_advertisementData_RSSI_(self, m, p, adv, rssi):
            name = str(adv.get("kCBAdvDataLocalName") or p.name() or "")
            uuids = [u for u in (uuid16(str(x.UUIDString())) for x in (adv.get("kCBAdvDataServiceUUIDs") or [])) if u is not None]
            svc = {}
            for k, v in (adv.get("kCBAdvDataServiceData") or {}).items():
                u = uuid16(str(k.UUIDString()))
                if u is not None:
                    svc[u] = bytes(v)
            mfg = {}
            raw = adv.get("kCBAdvDataManufacturerData")
            if raw is not None and len(raw) >= 2:
                b = bytes(raw)
                mfg[b[0] | (b[1] << 8)] = b[2:]
            found[str(p.identifier().UUIDString())] = (None, name, False, uuids, svc, mfg, int(rssi))   # macOS hides real addresses

    d = Delegate.alloc().init()
    mgr = CB.CBCentralManager.alloc().initWithDelegate_queue_(d, None)
    NSRunLoop.currentRunLoop().runUntilDate_(NSDate.dateWithTimeIntervalSinceNow_(seconds))
    try:
        mgr.stopScan()
    except Exception:
        pass
    return list(found.values())


def gadgets():
    """one row per device heard: {key: {type, label, what, conf, via, rssi, quiet, base}}; 'base' is the key Mark-as-safe remembers"""
    sig = load_sig()
    found = {}
    if not sig:
        return found

    def keep(row_id, g, via, rssi, base_key):
        found[row_id] = {"type": g[0], "label": GADGET_WORDS.get(g[0], {"IBEACON": "shop beacon", "LISTENER": "smart speaker"}.get(g[0], "gadget")),
                         "what": g[1], "conf": g[2], "via": via, "rssi": rssi, "base": base_key,
                         "quiet": "not a worry" if g[0] in QUIET else "tracker" if g[0] in TRACKERS else "chip maker only" if g[2] == "LOW" else ""}

    if SYSTEM == "Linux":
        out = run(["nmcli", "-t", "-f", "SSID,BSSID,SIGNAL", "dev", "wifi", "list"]) or ""
        for line in out.splitlines():
            parts = re.split(r"(?<!\\):", line)
            if len(parts) < 3:
                continue
            ssid = parts[0].replace("\\:", ":")
            bssid = parts[1].replace("\\:", ":").upper()
            try:
                rssi = int(parts[-1]) // 2 - 100   # nmcli gives a percentage; this is its usual dBm
            except ValueError:
                rssi = None
            g = ssid_gadget(sig, ssid) or oui_gadget(sig, bssid)
            if g:
                what = g[1] if g[1].endswith(")") else "%s Wi-Fi '%s'" % (g[1], ssid)
                keep("wifi " + bssid, (g[0], what, g[2]), "Wi-Fi", rssi, "%s | wifi %s" % (g[0], bssid))
        bles = ble_nearby_linux()
    elif SYSTEM == "Darwin":
        out = run(["system_profiler", "SPAirPortDataType"], timeout=40) or ""
        other = out.split("Other Local Wi-Fi Networks:", 1)
        if len(other) > 1:
            for name, body in re.findall(r"^\s{10,14}(\S.*?):\s*\n((?:\s{14,}.*\n)*)", other[1], re.M):   # macOS shows names only, no maker addresses
                g = ssid_gadget(sig, name.strip())
                if g:
                    m = re.search(r"Signal / Noise:\s*(-\d+)", body)
                    keep("wifi " + name.strip(), g, "Wi-Fi", int(m.group(1)) if m else None, "%s | wifi %s" % (g[0], name.strip()))
        bles = ble_nearby_mac()
    else:
        bles = []
    for b in bles or []:
        mac, name, public, uuids, svc, mfg, rssi = b
        g = ble_gadget(sig, name, mac, public, uuids, svc, mfg)
        if not g:
            continue
        base_key = g[0] + " | ble" if g[0] in TRACKERS else "%s | ble %s" % (g[0], g[1])   # Bluetooth addresses change
        keep("ble " + (mac or "%s %s" % (g[0], g[1])), g, "Bluetooth", rssi, base_key)   # macOS hides addresses: kind and name instead
    if SYSTEM == "Darwin" and bles is None:
        found["_note"] = None
    return found


# ---------- main
def main():
    if SYSTEM == "Windows" and "--test" not in sys.argv:
        sys.exit("On Windows Pip uses pip-guard.ps1 (this one would overwrite its files).")
    base_file = os.path.join(HERE, "guard-baseline.json")
    try:
        base = json.load(open(base_file))
    except Exception:
        base = {}
    if SYSTEM == "Darwin":
        mac_protection()
    elif SYSTEM == "Linux":
        linux_protection()

    w = wifi()
    safe_twins = base.get("safe_twins", [])   # open copies you marked as safe, like your own guest network
    if w:
        ssid, is_open, twin = w
        if is_open:
            add("high", "open Wi-Fi: " + ssid, "You're connected to '%s', which has no password (or old WEP security), so others nearby may be able to see your traffic. Avoid signing in to anything important, or use a VPN or your phone's hotspot." % ssid)
        if ACCEPT:
            safe_twins = sorted(set(safe_twins) | set(twin))
        if set(twin) - set(safe_twins):
            add("high", "possible fake copy of your Wi-Fi", "There's an open network nearby also called '%s', but yours has a password. That can be an 'evil twin' trying to trick devices into joining. Don't connect to it. If it's your own (like a guest network), choose 'Mark changes as safe'." % ssid)

    near = gadgets()
    mac_no_ble = "_note" in near
    near.pop("_note", None)
    # Pip's short memory of gadgets (last hour), so the Gadgets tab can say when each one last broadcast.
    # Kept on this computer only (pip-gadgets-seen.json), never shared or packed.
    seen_file = os.path.join(HERE, "pip-gadgets-seen.json")
    try:
        seen = json.load(open(seen_file))
    except Exception:
        seen = {}
    stamp = datetime.datetime.now(datetime.timezone.utc).isoformat(timespec="seconds")
    for rid, g in near.items():
        first = (seen.get(rid) or {}).get("first") or stamp
        seen[rid] = dict(g, last=stamp, first=first)
    cutoff = datetime.datetime.now(datetime.timezone.utc) - datetime.timedelta(hours=1)
    for rid in list(seen):
        try:
            if datetime.datetime.fromisoformat(seen[rid]["last"]) < cutoff:
                del seen[rid]
        except Exception:
            del seen[rid]
    try:
        json.dump(seen, open(seen_file, "w"), indent=1)
    except Exception:
        pass
    now = {"startup": startup_items(), "files": watched_files(), "bluetooth": bluetooth(), "gadgets": sorted({g["base"] for g in near.values()}), "safe_twins": safe_twins}
    if ACCEPT or not base:
        json.dump(now, open(base_file, "w"), indent=1)
        base = now
    if "gadgets" not in base:   # first run with the gadget check: what's around today counts as known
        base["gadgets"] = now["gadgets"]
        json.dump(base, open(base_file, "w"), indent=1)
    raised = set()
    for g in near.values():
        # trackers rotate their addresses, and chip-maker prefixes are in every smart plug: listed, not raised
        if g["quiet"] or g["base"] in base.get("gadgets", []) or g["base"] in raised:
            continue
        raised.add(g["base"])
        word = GADGET_WORDS.get(g["type"], "gadget")
        add("high" if g["type"] in ("SKIMMER", "HACKER") else "warn", word + " nearby",
            "Pip heard a %s over %s: %s. It's new since you last marked things safe. It may be a neighbour's or something passing by. If it's yours or expected, choose 'Mark changes as safe'." % (word, g["via"], g["what"]))
    for p, h in now["startup"].items():
        if p not in base.get("startup", {}):
            add("high", "new startup item: " + os.path.basename(p), "Something new was set to run automatically: %s. If you didn't add it, look it up before restarting. If it's yours, choose 'Mark changes as safe' in Pip's Guard menu." % p)
        elif base["startup"][p] != h:
            add("warn", "startup item changed: " + os.path.basename(p), "%s changed since you last marked things safe. Check it's a change you made." % p)
    for p, h in now["files"].items():
        if base.get("files", {}).get(p) != h:
            add("warn", os.path.basename(p) + " changed", "%s is new or changed since you last marked things safe. Settings, hooks, MCP servers, shell profiles and SSH keys can let things run or sign in, so check the change is one you made. If it is, choose 'Mark changes as safe'." % p)
    for addr, name in now["bluetooth"].items():
        if addr not in base.get("bluetooth", {}):
            add("warn", "new Bluetooth device: " + name, "A new Bluetooth device, '%s', is paired with this computer. If it isn't yours, remove it in Bluetooth settings. If it is, choose 'Mark changes as safe'." % name)

    order = sorted(issues, key=lambda i: 0 if i["level"] == "high" else 1)
    say = ""
    if order:
        say = order[0]["say"] + (" (+%d more)" % (len(order) - 1) if len(order) > 1 else "")
    result = {"checked": datetime.datetime.now().strftime("%Y-%m-%dT%H:%M:%S"), "count": len(order), "say": say, "issues": order,
              "nearby": sorted([{"type": g["type"], "label": g["label"], "what": g["what"], "via": g["via"], "conf": g["conf"], "rssi": g["rssi"],
                                 "quiet": g["quiet"], "known": g["base"] in base.get("gadgets", []), "now": rid in near,
                                 "last": g["last"], "first": g["first"]} for rid, g in seen.items()],
                                key=lambda g: (not g["now"], -(g["rssi"] if g["rssi"] is not None else -999)))}
    if mac_no_ble:
        result["note"] = "Bluetooth gadget check needs PyObjC: pip3 install pyobjc-framework-CoreBluetooth"
    json.dump(result, open(os.path.join(HERE, "guard.json"), "w"), indent=1)
    print(json.dumps(result, indent=1))


if __name__ == "__main__":
    main()
