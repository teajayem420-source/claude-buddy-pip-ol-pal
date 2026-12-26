#!/bin/sh
# Adds Watering timer to the app menu for this user. No root needed.
# Usage: sh install.sh [http://timer-address/]
set -eu
url="${1:-http://watering.local/}"
case "$url" in
  *[!A-Za-z0-9.:/-]*) echo "Address has unexpected characters" >&2; exit 1 ;;
  http://?*) ;;
  *) echo "Address must start with http://" >&2; exit 1 ;;
esac
here=$(cd "$(dirname "$0")" && pwd)
data="${XDG_DATA_HOME:-$HOME/.local/share}"
run=""
for b in chromium chromium-browser google-chrome google-chrome-stable brave-browser microsoft-edge; do
  if command -v "$b" >/dev/null 2>&1; then run="$b --app=$url"; break; fi
done
[ -n "$run" ] || run="xdg-open $url"
mkdir -p "$data/applications" "$data/icons/hicolor/192x192/apps"
cp "$here/../icon.png" "$data/icons/hicolor/192x192/apps/watering-timer.png"
cat > "$data/applications/watering-timer.desktop" <<EOF
[Desktop Entry]
Type=Application
Name=Watering timer
Comment=Control the watering timer over Wi-Fi
Exec=$run
Icon=$data/icons/hicolor/192x192/apps/watering-timer.png
Categories=Utility;
EOF
echo "Installed. Look for Watering timer in your app menu."
