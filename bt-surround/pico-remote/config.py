# Settings for the Pico remote. Edit, then copy config.py and main.py to the Pico (e.g. with Thonny).

# "wifi": a Pico W or Pico 2 W talks to the box over Wi-Fi.
# "usb":  any Pico (no Wi-Fi needed), plugged into one of the Raspberry Pi's USB ports.
MODE = "wifi"

# Wi-Fi mode only.
# Camping: use the box's own network (name and password are in ~/surround-wifi.txt on the Pi).
# The box is always at 10.42.0.1 on its own network.
WIFI_SSID = "Surround Box"
WIFI_PASSWORD = "PASSWORD-FROM-surround-wifi.txt"
SURROUND_URL = "http://10.42.0.1:8080"
# At home on your normal Wi-Fi instead: put your Wi-Fi name/password above and use the
# IP address shown at the bottom of the control page (.local names don't work on the Pico).

# Wiring (GP numbers). The encoder's middle pin and the button's other leg go to GND.
PIN_A = 14          # encoder pin A (sometimes labelled CLK)
PIN_B = 15          # encoder pin B (sometimes labelled DT)
PIN_BUTTON = 13     # encoder push switch (SW). Short press = mute, hold 2 s = pair phone

STEPS_PER_DETENT = 4    # most encoders; try 2 if one click moves the volume twice
VOLUME_STEP = 0.03      # 3% per click
REVERSE = False         # set True if turning right lowers the volume
