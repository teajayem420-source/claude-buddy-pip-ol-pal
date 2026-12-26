"""Talks to the timer. Standard library only."""
import json
import os
import re
import sys
import tempfile
import urllib.error
import urllib.parse
import urllib.request
from pathlib import Path

DEFAULT_ADDRESS = "http://watering.local"


class TimerError(Exception):
    """A message to show the user."""


class SignInNeeded(TimerError):
    pass


class _NoRedirect(urllib.request.HTTPRedirectHandler):
    def redirect_request(self, *args, **kwargs):
        return None  # never carry the sign-in to another address


# No proxies: the timer is on the local network.
_opener = urllib.request.build_opener(urllib.request.ProxyHandler({}), _NoRedirect)


def clean_address(text):
    m = re.fullmatch(r"(?:http://)?([A-Za-z0-9.-]+(?::\d{1,5})?)/?", text.strip())
    if not m:
        raise TimerError("The address should look like http://192.168.1.50")
    return "http://" + m.group(1)


def config_path():
    if os.environ.get("WATERING_CONFIG"):
        return Path(os.environ["WATERING_CONFIG"])
    if sys.platform == "win32":
        base = Path(os.environ.get("APPDATA") or Path.home())
    elif sys.platform == "darwin":
        base = Path.home() / "Library" / "Application Support"
    else:
        base = Path(os.environ.get("XDG_CONFIG_HOME") or Path.home() / ".config")
    return base / "watering-timer" / "config.json"


def load_config():
    try:
        data = json.loads(config_path().read_text(encoding="utf-8"))
        return data if isinstance(data, dict) else {}
    except (OSError, ValueError):
        return {}


def save_config(data):
    path = config_path()
    path.parent.mkdir(parents=True, exist_ok=True)
    # mkstemp makes the file readable by this user only.
    fd, temp = tempfile.mkstemp(dir=str(path.parent))
    try:
        with os.fdopen(fd, "w", encoding="utf-8") as f:
            json.dump(data, f)
        os.replace(temp, path)
    except BaseException:
        os.unlink(temp)
        raise


class Timer:
    def __init__(self, address, token=""):
        self.address = clean_address(address)
        self.token = token

    @classmethod
    def saved(cls):
        c = load_config()
        if not c.get("token"):
            raise SignInNeeded("Sign in first: watering-timer login")
        return cls(str(c.get("address", DEFAULT_ADDRESS)), str(c["token"]))

    def _call(self, path, data=None):
        headers = {"X-Watering": "1"}
        if self.token:
            headers["Cookie"] = "wt=" + self.token
        body = None if data is None else urllib.parse.urlencode(data).encode()
        request = urllib.request.Request(self.address + "/api/" + path, data=body, headers=headers)
        try:
            with _opener.open(request, timeout=8) as r:
                return r.headers, r.read(200_000).decode("utf-8", "replace")
        except urllib.error.HTTPError as e:
            text = e.read(300).decode("utf-8", "replace")
            if e.code == 401 and path != "login":
                raise SignInNeeded("Sign-in expired. Run: watering-timer login") from None
            raise TimerError(text or "Timer error %d" % e.code) from None
        except (OSError, ValueError):
            raise TimerError("Could not reach the timer at " + self.address) from None

    def login(self, password):
        headers, _ = self._call("login", {"password": password})
        m = re.match(r"wt=([0-9a-f]{32});", headers.get("Set-Cookie", ""))
        if not m:
            raise TimerError("That address did not answer like a watering timer")
        self.token = m.group(1)

    def state(self):
        _, text = self._call("state")
        try:
            return json.loads(text)
        except ValueError:
            raise TimerError("The timer sent an unreadable answer") from None

    def run(self, zone, minutes):
        if not 1 <= minutes <= 60:
            raise TimerError("Run time must be 1 to 60 minutes")
        self._call("run", {"id": zone, "minutes": minutes})

    def stop(self, zone):
        self._call("run", {"id": zone, "minutes": 0})

    def pause(self, on):
        self._call("pause", {"on": int(on)})

    def drought(self, on):
        # Sends the saved rules back unchanged.
        rules = dict(self.state()["drought"])
        rules.update(on=int(on), manual=int(rules["manual"]))
        self._call("drought", rules)

    def logout(self):
        self._call("logout", {})
        self.token = ""


def describe(z, s):
    if z["tripped"]:
        return "Shut by safety limit"
    if z["open"]:
        return "Watering"
    if s["paused"]:
        return "Schedules paused"
    if s["drought"]["on"] and z["block"]:
        return "Drought hold"
    if not z["enabled"]:
        return "Automatic watering off"
    if z["mode"] == 1 and z["pct"] < 0:
        return "Probe not ready"
    sun = not z["drip"] and (s["harsh"] or not s["evening"])
    if z["wait"] == 1 or (sun and (z["mode"] == 0 or (z["mode"] == 1 and z["thirsty"]))):
        return "Waiting for evening and softer sun"
    return "Waiting" if z["wait"] else "Ready"


def moisture(z):
    return "%d%%" % z["pct"] if z["pct"] >= 0 else "--"


def light(s):
    text = "No light reading" if s["lux"] < 0 else "{:,} lux".format(s["lux"])
    if s["uv"] >= 0:
        text += ", UV %.1f" % s["uv"]
    return text
