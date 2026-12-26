#!/usr/bin/env python3
"""Pip in the Claude Code status line, for macOS and Linux (Windows uses statusline.ps1).
Claude Code pipes session info as JSON on stdin; whatever we print becomes the status line.
Also tells desktop Pip and the watch Pip's mood (UDP port 4210, "mood|saying")."""
import datetime
import json
import os
import re
import socket
import sys
import time

NAME = "Pip"
HERE = os.path.dirname(os.path.abspath(__file__))
STORM_MBPS = 2          # lightning above this many megabytes per second of Wi-Fi traffic
WATCH_IP = ""           # empty: broadcast on your network; or the watch's IP, like "192.168.1.42"
TEST_COMMAND = re.compile(r"(npm|pnpm|yarn|bun)\s+(run\s+)?test|npx\s+(jest|vitest|playwright)|\b(jest|vitest|pytest|rspec|phpunit|mocha)\b|python3?\s+-m\s+(pytest|unittest)|\b(go|cargo|dotnet|mvn|gradle|gradlew)\s+test|\bmake\s+test")
RISKY = re.compile(r"""(curl|wget|iwr|irm|Invoke-WebRequest|Invoke-RestMethod)\b[^|\r\n]*(\|[^|\r\n]+){0,3}\|\s*(sudo\s+)?(bash|sh|zsh|dash|iex|Invoke-Expression|powershell|pwsh)\b"""
                   r"""|(curl|wget|iwr|irm|Invoke-WebRequest|Invoke-RestMethod)\b[^|\r\n]*(\|[^|\r\n]+){0,3}\|\s*(sudo\s+)?(node|python3?|perl|ruby)(\s+-[uBsSI]+)*\s*($|[|;&)"\'\\\r\n]|-(\s|$|["\'\\]))"""
                   r"""|(curl|wget|iwr|irm|Invoke-WebRequest|Invoke-RestMethod)\b[^|\r\n]*(\|[^|\r\n]+){0,3}\|\s*(sudo\s+)?(node|python3?|perl|ruby)\s[^|\r\n]*\b(exec|eval)\b"""
                   r"""|\b(bash|sh|zsh|dash|eval|source)\s+(-\w+\s+)*[\\"\']*(\$\(|`|<\()\s*(curl|wget)\b"""
                   r"""|(^|[\s;&"\\])\.\s+<\(\s*(curl|wget)\b"""
                   r"""|\b(iex|Invoke-Expression)\b[^|;\r\n]*(\b(iwr|irm|curl|wget|Invoke-WebRequest|Invoke-RestMethod)\b|Net\.WebClient)"""
                   r"""|\[scriptblock\]::Create\([^|;\r\n]*\b(iwr|irm|Invoke-WebRequest|Invoke-RestMethod)\b"""
                   r"""|\b(powershell|pwsh)(\.exe)?\b[^|;\r\n]*\s-e[a-z]*\s+[\\"\']*[A-Za-z0-9+/=]{40,}"""
                   r"""|certutil(\.exe)?\s+[^\r\n]*-urlcache"""
                   r"""|bitsadmin(\.exe)?\s+[^\r\n]*/transfer"""
                   r"""|mshta(\.exe)?\s+[\\"\']*https?:""", re.I)


def c(code, text):
    return "\x1b[%sm%s\x1b[0m" % (code, text)


try:
    data = json.loads(sys.stdin.read() or "{}")
except Exception:
    data = {}
model = (data.get("model") or {}).get("display_name") or "Claude"
folder = os.path.basename((data.get("workspace") or {}).get("current_dir") or "")
cost = data.get("cost") or {}
added, removed = int(cost.get("total_lines_added") or 0), int(cost.get("total_lines_removed") or 0)
usd = float(cost.get("total_cost_usd") or 0)

# how did the last tool call go? (end of the session transcript)
raining = rainbow = risky = False
tp = data.get("transcript_path")
if tp and os.path.exists(tp):
    try:
        with open(tp, encoding="utf-8") as f:
            tail = f.readlines()[-40:]
        for i in range(len(tail) - 1, -1, -1):
            if '"type":"tool_result"' in tail[i].replace(" ", ""):
                raining = bool(re.search(r'"is_error"\s*:\s*true', tail[i]))
                m = re.search(r'"tool_use_id"\s*:\s*"([^"]+)"', tail[i])
                if not raining and m:
                    for j in range(i, -1, -1):
                        if m.group(1) in tail[j] and '"tool_use"' in tail[j]:
                            for block in json.loads(tail[j]).get("message", {}).get("content", []):
                                if isinstance(block, dict) and block.get("id") == m.group(1) and TEST_COMMAND.search(str((block.get("input") or {}).get("command", ""))):
                                    rainbow = True
                            break
                break
        for line in reversed(tail):
            if '"tool_use"' in line:
                risky = bool(re.search(r'"name"\s*:\s*"(Bash|PowerShell)"', line) and RISKY.search(line))
                break
    except Exception:
        pass

# Pip-Guard results (pip_guard.py, run by desktop Pip)
guard_say = ""
try:
    guard_on = json.load(open(os.path.join(HERE, "pip-settings.json"), encoding="utf-8-sig")).get("guard", True) is not False
except Exception:
    guard_on = True
if guard_on:
    if risky:
        guard_say = "risky command: download run as code"
    else:
        try:
            g = json.load(open(os.path.join(HERE, "guard.json")))
            age = datetime.datetime.now() - datetime.datetime.strptime(g["checked"], "%Y-%m-%dT%H:%M:%S")
            if g.get("count", 0) > 0 and age.total_seconds() < 15 * 60:
                guard_say = g.get("say", "")
        except Exception:
            pass

# Wi-Fi traffic (Linux: /proc/net/dev; Mac: netstat), for lightning
storm, mbps = False, 0.0
try:
    total = 0
    if os.path.exists("/proc/net/dev"):
        for line in open("/proc/net/dev").read().splitlines()[2:]:
            name, vals = line.split(":", 1)
            if os.path.isdir("/sys/class/net/%s/wireless" % name.strip()):
                v = vals.split()
                total += int(v[0]) + int(v[8])
    else:
        import subprocess
        out = subprocess.run(["netstat", "-ib", "-I", "en0"], capture_output=True, text=True, timeout=3).stdout.splitlines()
        if len(out) > 1:
            head, row = out[0].split(), out[1].split()
            if len(row) == len(head):
                total = int(row[head.index("Ibytes")]) + int(row[head.index("Obytes")])
    state = os.path.join(HERE, "net-state.txt")
    now = time.time()
    if os.path.exists(state):
        t0, b0 = (float(x) for x in open(state).read().split())
        if 0.5 < now - t0 < 120 and total >= b0:
            mbps = (total - b0) / (now - t0) / 1048576
            storm = mbps >= STORM_MBPS
    open(state, "w").write("%f %d" % (now, total))
except Exception:
    pass

hour = datetime.datetime.now().hour
tick = int(time.time() // 4)
color = "97"
if guard_say:
    face, say, color, mood = ["[!]", "[ ]"][tick % 2] + ".oO(>w<)Oo.", "grrr! " + guard_say, "91", "guard"
elif rainbow:
    face, say, color, mood = ".oO(^v^)Oo.~=~=~=~", "tests passed, rainbow time!", "rainbow", "rainbow"
elif storm:
    face, say, color, mood = ".oO(>o<)Oo." + ["-/\\/\\>", "=\\/\\/>"][tick % 2], "zap! %.1f MB/s of wireless traffic" % mbps, "93", "storm"
elif raining:
    face, say, color, mood = ".oO(;_;)Oo. " + [",',',", "',',',"][tick % 2], "uh oh, raining errors", "94", "rain"
elif hour < 6:
    face, say, mood = ".oO(-.-)Oo. zZ", "drifting off...", "sleepy"
elif added + removed >= 200:
    face, say, mood = ".oO(^o^)Oo.~*", "stormy! big changes!", "big"
elif added + removed > 0:
    face, say, mood = ".oO(^-^)Oo.", "sunny, nice work", "sunny"
else:
    face, say = [(".oO(o.o)Oo.", "hi! just floating"), (".oO(o.o)Oo.?", "what are we making?"), (".oO(-.o)Oo.", "*wink*"),
                 ("~.oO(o.o)Oo.", "drifting by"), (".oO(-.-)Oo.", "*blink*")][tick % 5]
    mood = "idle"

# holiday greeting from pip-festive.json
if mood in ("idle", "sleepy", "sunny", "big"):
    try:
        sys.path.insert(0, HERE)
        from pip_festive import festive_today
        hits = festive_today(json.load(open(os.path.join(HERE, "pip-festive.json"), encoding="utf-8")).get("events", []))
        if hits:
            say, face = hits[datetime.datetime.now().minute % len(hits)]["say"], "*" + face + "*"
    except Exception:
        pass

if color == "rainbow":
    hues = ["91", "93", "92", "96", "94", "95"]
    shown = "".join("\x1b[%sm%s" % (hues[(k + tick) % 6], ch) for k, ch in enumerate(face)) + "\x1b[0m"
else:
    shown = c(color, face)
parts = [shown + " " + c("1;96", NAME) + c("2", ": " + say), c("36", model)]
if folder:
    parts.append(c("33", folder))
if added or removed:
    parts.append(c("32", "+%d" % added) + " " + c("31", "-%d" % removed))
if usd > 0:
    parts.append(c("2", "$%.2f" % usd))
print(c("2", "  |  ").join(parts))

# tell desktop Pip and the watch
try:
    s = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
    s.setsockopt(socket.SOL_SOCKET, socket.SO_BROADCAST, 1)
    msg = ("%s|%s" % (mood, say)).encode("utf-8")
    s.sendto(msg, ("127.0.0.1", 4210))
    s.sendto(msg, (WATCH_IP or "255.255.255.255", 4210))
    s.close()
except Exception:
    pass
