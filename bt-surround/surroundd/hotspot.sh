#!/bin/bash
# Runs at boot (as root). If the Pi hasn't joined a known Wi-Fi network within
# 45 seconds, it starts its own network so a phone can still reach the control page.
# Back home, just reboot: known Wi-Fi in range means the hotspot stays off.

DEV="$(nmcli -t -f DEVICE,TYPE device | awk -F: '$2=="wifi"{print $1; exit}')"
[ -n "$DEV" ] || exit 0

for _ in $(seq 1 45); do
  STATE="$(nmcli -t -f DEVICE,STATE device | awk -F: -v d="$DEV" '$1==d{print $2}')"
  if [ "$STATE" = "connected" ]; then
    echo "Joined a known Wi-Fi network; hotspot not needed."
    exit 0
  fi
  sleep 1
done

echo "No known Wi-Fi in range; starting the box's own network."
for _ in 1 2 3; do
  nmcli connection up surround-hotspot && exit 0
  sleep 5
done
exit 1
