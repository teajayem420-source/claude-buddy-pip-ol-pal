#!/bin/sh
# Installs Pip on macOS or Linux. Run it from the unzipped Pip folder:
#     sh buddy/install-mac-linux.sh
# It copies Pip to ~/.claude/buddy, asks before changing Claude Code's settings, and starts desktop Pip.
set -e
SRC="$(cd "$(dirname "$0")" && pwd)"
DEST="$HOME/.claude/buddy"

# Find a Python whose window toolkit (Tk) is 8.6 or newer. Apple's built-in /usr/bin/python3 has Tk 8.5,
# which crashes on newer macOS as soon as Pip opens his window, so on a Mac it is skipped.
GOOD_TK='import tkinter, sys; sys.exit(0 if tkinter.TkVersion >= 8.6 else 1)'
if [ "$(uname)" = "Darwin" ]; then
    CANDIDATES="/Library/Frameworks/Python.framework/Versions/Current/bin/python3 $(ls -r /Library/Frameworks/Python.framework/Versions/*/bin/python3 2>/dev/null) /opt/homebrew/bin/python3 /usr/local/bin/python3"
else
    CANDIDATES="python3"
fi
PY=""
for p in $CANDIDATES; do
    if command -v "$p" >/dev/null 2>&1 && "$p" -c "$GOOD_TK" 2>/dev/null; then
        PY="$(command -v "$p")"
        break
    fi
done
if [ -z "$PY" ]; then
    if [ "$(uname)" = "Darwin" ]; then
        echo "Pip needs a newer Python than the one built into macOS (its window toolkit crashes on Ventura)."
        echo "  Easiest: download and install Python from https://www.python.org/downloads/macos/"
        echo "  Or with Homebrew:  brew install python python-tk"
        echo "Then run this installer again."
    else
        echo "Pip needs Python 3 with tkinter (the window toolkit)."
        echo "  Debian/Ubuntu: sudo apt install python3 python3-tk    Fedora: sudo dnf install python3-tkinter"
    fi
    exit 1
fi
echo "Using $PY"

mkdir -p "$DEST"
if [ "$SRC" != "$DEST" ]; then
    # copy Pip's files without overwriting your own settings, home address, guard lists or stories
    for f in "$SRC"/*; do
        name="$(basename "$f")"
        case "$name" in
            pip-settings.json|pip-places.json|guard-baseline.json|guard.json|pip-jokes-told.json|pip-gas-prices.json|pip-phone.json|pip-desktop.json|pip-friends.json|pip-desktop.log|pip-gadgets-seen.json|pip-house.json|pip-phone-gadgets.json|net-state.txt|growl.wav|stories) continue ;;
        esac
        cp -R "$f" "$DEST/"
    done
fi
chmod +x "$DEST"/*.py 2>/dev/null || true
echo "Pip is in $DEST"

printf "Show Pip in Claude Code's status line and add his risky-command blocker? [y/N] "
read -r answer
case "$answer" in
    y|Y|yes)
        "$PY" - "$DEST" "$PY" <<'PY'
import json, os, sys
dest, py = sys.argv[1], sys.argv[2]
f = os.path.expanduser("~/.claude/settings.json")
s = {}
if os.path.exists(f):
    old = open(f, encoding="utf-8-sig").read()
    try:
        s = json.loads(old) if old.strip() else {}
        if not isinstance(s, dict):
            raise ValueError("not a settings file")
    except ValueError as e:
        print("Pip can't read", f, "(%s), so he left it alone. Fix it, then run this again." % e)
        sys.exit(0)
    if not os.path.exists(f + ".before-pip"):   # keep the very first backup
        open(f + ".before-pip", "w", encoding="utf-8").write(old)
s["statusLine"] = {"type": "command", "command": "'%s' '%s/statusline.py'" % (py, dest)}
hooks = s.setdefault("hooks", {}).setdefault("PreToolUse", [])
cmd = "'%s' '%s/pip_blocker.py'" % (py, dest)
if not any("pip_blocker.py" in json.dumps(h) for h in hooks):
    hooks.append({"matcher": "Bash", "hooks": [{"type": "command", "command": cmd, "timeout": 15, "statusMessage": "Pip is sniffing the command..."}]})
json.dump(s, open(f, "w"), indent=2)
print("Updated", f, "(your original is saved as settings.json.before-pip)")
PY
        ;;
    *) echo "Skipped Claude Code settings." ;;
esac

echo "Starting desktop Pip (click him for his menu; 'Start Pip when I log in' is in there too)..."
nohup "$PY" "$DEST/pip_desktop.py" >"$DEST/pip-desktop.log" 2>&1 &
sleep 3
if kill -0 $! 2>/dev/null; then
    echo "Done! Pip is floating on your screen."
else
    echo "Pip didn't start. Here's what Python said (also saved in $DEST/pip-desktop.log):"
    cat "$DEST/pip-desktop.log"
fi
