#!/usr/bin/env bash
# bt-surround installer. Run it on the Raspberry Pi as your normal user:
#     bash install.sh
# Force a profile with:   PROFILE=lite bash install.sh   (or PROFILE=full)
set -euo pipefail

if [ "$(id -u)" -eq 0 ]; then
  echo "Run this as your normal user, without sudo. It asks for sudo itself when it needs it."
  exit 1
fi

SRC="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
DEST=/opt/bt-surround
ME="$(id -un)"
MODEL="$(tr -d '\0' < /proc/device-tree/model 2>/dev/null || echo unknown)"
ARCH="$(uname -m)"

if [ -z "${PROFILE:-}" ]; then
  # Single-core ARMv6 boards (Pi Zero W, Pi 1) get the lighter settings.
  if [ "$ARCH" = "armv6l" ]; then PROFILE=lite; else PROFILE=full; fi
fi
echo "==> Board: $MODEL ($ARCH). Using the '$PROFILE' profile."

echo "==> Installing packages"
sudo apt-get update
sudo DEBIAN_FRONTEND=noninteractive apt-get install -y \
  pipewire pipewire-bin pipewire-pulse wireplumber libspa-0.2-bluetooth \
  bluez rfkill python3 python3-dbus python3-gi

# PulseAudio and PipeWire can't both run the sound system.
systemctl --user disable --now pulseaudio.service pulseaudio.socket 2>/dev/null || true

echo "==> Configuring Bluetooth"
sudo rfkill unblock bluetooth || true
MAIN_CONF=/etc/bluetooth/main.conf
if [ -f "$MAIN_CONF" ]; then
  [ -f "$MAIN_CONF.before-bt-surround" ] || sudo cp "$MAIN_CONF" "$MAIN_CONF.before-bt-surround"
  # Advertise the box to phones as a loudspeaker.
  if grep -qE '^[#[:space:]]*Class[[:space:]]*=' "$MAIN_CONF"; then
    sudo sed -i -E 's/^[#[:space:]]*Class[[:space:]]*=.*/Class = 0x240414/' "$MAIN_CONF"
  else
    sudo sed -i '/^\[General\]/a Class = 0x240414' "$MAIN_CONF"
  fi
fi
# bluetooth: talk to BlueZ. dialout: read a Pico remote plugged in by USB.
sudo usermod -aG bluetooth,dialout "$ME"

echo "==> Copying the program to $DEST"
sudo rm -rf "$DEST"
sudo mkdir -p "$DEST"
sudo cp -r "$SRC/surroundd" "$DEST/"
# Strip Windows line endings in case the files were copied from a PC.
sudo find "$DEST" -type f \( -name '*.py' -o -name '*.html' -o -name '*.sh' \) -exec sed -i 's/\r$//' {} +

echo "==> Installing services"
sudo tee /etc/systemd/system/surround-agent.service > /dev/null <<EOF
[Unit]
Description=Bluetooth pairing agent for the surround box
After=bluetooth.service
Requires=bluetooth.service

[Service]
ExecStart=/usr/bin/python3 $DEST/surroundd/agent.py
Restart=always
RestartSec=3

[Install]
WantedBy=multi-user.target
EOF

sudo mkdir -p /etc/systemd/user
sudo tee /etc/systemd/user/surroundd.service > /dev/null <<EOF
[Unit]
Description=Bluetooth surround controller
ConditionUser=$ME
After=pipewire.service wireplumber.service
Wants=pipewire.service wireplumber.service

[Service]
Environment=SURROUND_PROFILE=$PROFILE
ExecStart=/usr/bin/python3 $DEST/surroundd/surroundd.py
Restart=always
RestartSec=3

[Install]
WantedBy=default.target
EOF

# Headless Pis have no "active desktop seat", which makes WirePlumber switch Bluetooth
# off. These two files turn that check off (the first is for WirePlumber 0.4, the
# second for 0.5+; each version ignores the other's file).
mkdir -p ~/.config/wireplumber/bluetooth.lua.d ~/.config/wireplumber/wireplumber.conf.d
cat > ~/.config/wireplumber/bluetooth.lua.d/51-bt-surround.lua <<'EOF'
-- Written by bt-surround: keep Bluetooth audio on without a desktop login.
if bluez_monitor and bluez_monitor.properties then
  bluez_monitor.properties["with-logind"] = false
end
EOF
cat > ~/.config/wireplumber/wireplumber.conf.d/51-bt-surround.conf <<'EOF'
# Written by bt-surround: keep Bluetooth audio on without a desktop login.
wireplumber.profiles = {
  main = {
    monitor.bluez.seat-monitoring = disabled
  }
}
EOF

echo "==> Setting up the box's own Wi-Fi (used when no known Wi-Fi is in range)"
HOTSPOT_SSID="${HOTSPOT_SSID:-Surround Box}"
HOTSPOT_OK=no
WIFI_DEV=""
if command -v nmcli > /dev/null; then
  WIFI_DEV="$(nmcli -t -f DEVICE,TYPE device | awk -F: '$2=="wifi"{print $1; exit}')"
fi
if [ -n "$WIFI_DEV" ]; then
  if [ -z "${HOTSPOT_PASSWORD:-}" ]; then
    # Keep the password from an earlier install, otherwise make a new one.
    HOTSPOT_PASSWORD="$(sudo nmcli -s -g 802-11-wireless-security.psk connection show surround-hotspot 2>/dev/null || true)"
  fi
  if [ -z "$HOTSPOT_PASSWORD" ]; then
    HOTSPOT_PASSWORD="$(python3 -c "import secrets; print(''.join(secrets.choice('abcdefghjkmnpqrstuvwxyz23456789') for _ in range(10)))")"
  fi
  if [ "${#HOTSPOT_PASSWORD}" -lt 8 ]; then
    echo "HOTSPOT_PASSWORD must be at least 8 characters."; exit 1
  fi
  sudo nmcli connection delete surround-hotspot > /dev/null 2>&1 || true
  # 10.42.0.1 is the box's address on its own network. pmf/ccmp settings keep phones happy
  # with the Pi's Wi-Fi chip.
  sudo nmcli connection add type wifi ifname "$WIFI_DEV" con-name surround-hotspot autoconnect no \
    ssid "$HOTSPOT_SSID" 802-11-wireless.mode ap 802-11-wireless.band bg \
    ipv4.method shared ipv4.addresses 10.42.0.1/24 ipv6.method disabled \
    wifi-sec.key-mgmt wpa-psk wifi-sec.psk "$HOTSPOT_PASSWORD" \
    wifi-sec.proto rsn wifi-sec.pairwise ccmp wifi-sec.group ccmp wifi-sec.pmf disable > /dev/null
  printf 'Wi-Fi name: %s\nPassword:   %s\nControl page: http://10.42.0.1:8080\n' \
    "$HOTSPOT_SSID" "$HOTSPOT_PASSWORD" > ~/surround-wifi.txt
  chmod 600 ~/surround-wifi.txt

  sudo tee /etc/systemd/system/surround-hotspot.service > /dev/null <<EOF
[Unit]
Description=Start the surround box's own Wi-Fi when no known Wi-Fi is in range
After=NetworkManager.service
Wants=NetworkManager.service

[Service]
Type=simple
ExecStart=/bin/bash $DEST/surroundd/hotspot.sh

[Install]
WantedBy=multi-user.target
EOF
  sudo systemctl daemon-reload
  sudo systemctl enable surround-hotspot.service
  HOTSPOT_OK=yes
else
  echo "    No NetworkManager Wi-Fi found, skipping. (Needs Raspberry Pi OS Bookworm or newer.)"
fi

SURROUND_PROFILE="$PROFILE" python3 "$DEST/surroundd/surroundd.py" --write-config

sudo systemctl daemon-reload
sudo systemctl enable surround-agent.service
sudo systemctl restart bluetooth.service
sudo systemctl restart surround-agent.service
sudo systemctl --global enable pipewire.socket pipewire-pulse.socket wireplumber.service surroundd.service
# Start the user's services at boot, even when nobody is logged in.
sudo loginctl enable-linger "$ME"

HOST="$(hostname)"
cat <<EOF

==> Done.

Reboot now so the new group permissions take effect:
    sudo reboot

At home (Pi on your normal Wi-Fi), open the control page on your phone:
    http://$HOST.local:8080

Logs, if something isn't working:
    journalctl --user -u surroundd -f
    sudo journalctl -u surround-agent -f
EOF

if [ "$HOTSPOT_OK" = yes ]; then
  cat <<EOF

Off-grid: when the Pi can't find a known Wi-Fi network, it starts its own about
45 seconds after power-on. Join it on your phone, then open http://10.42.0.1:8080
    Wi-Fi name: $HOTSPOT_SSID
    Password:   $HOTSPOT_PASSWORD
(Saved in ~/surround-wifi.txt on the Pi. Write it down before you go camping.)
EOF
fi
