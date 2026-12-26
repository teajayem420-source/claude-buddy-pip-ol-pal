"""Recognises gadgets from their Bluetooth broadcasts, using the list in pip-gadgets.json."""
import json
import struct

LABELS = {"AIRTAG": "Find My tracker", "GOOGLE_TAG": "Find Hub tracker", "SAMSUNG_TAG": "Samsung SmartTag",
          "TILE": "Tile tracker", "CAMERA": "Camera", "RING": "Ring camera", "FLOCK": "Flock camera",
          "ALPR": "Licence plate camera", "RAVEN": "Gunshot sensor", "AXON": "Body camera gear",
          "META": "Smart glasses", "SKIMMER": "Possible card skimmer", "HACKER": "Hacker gadget",
          "DRONE": "Drone", "LISTENER": "Smart speaker or recorder"}
BASE_UUID = bytes.fromhex("fb349b5f8000008000100000")   # the standard Bluetooth ID, minus its first 4 bytes


class Signatures:
    def __init__(self, path):
        with open(path, encoding="utf-8-sig") as f:
            d = json.load(f)
        self.uuid = {u["id"]: u for u in d["uuid"]}
        self.mfg = {m["id"]: m for m in d["mfg"]}
        self.names = {n["name"].lower(): n for n in d["names"]}
        # LOW entries are makers of ordinary parts too, so on their own they'd be false alarms
        self.oui = {o["p"].upper(): o for o in d["oui"] if o["conf"] != "LOW"}

    def match(self, public, addr, data):
        """The signature this broadcast fits, or None. addr is 'AA:BB:CC:DD:EE:FF'."""
        for kind, value in ad_fields(data):
            if kind in (0x02, 0x03):
                ids = [i[0] for i in struct.iter_unpack("<H", value[:len(value) // 2 * 2])]
            elif kind in (0x06, 0x07):
                ids = [struct.unpack_from("<I", value, i + 12)[0] for i in range(0, len(value) - 15, 16)
                       if value[i:i + 12] == BASE_UUID]
            elif kind == 0x16 and len(value) >= 2:
                ids = [struct.unpack_from("<H", value)[0]]
            else:
                ids = []
            for i in ids:
                # FEAA is shared with ordinary beacons: only frames 0x40 and 0x41 are Find Hub trackers
                if i == 0xFEAA and not (kind == 0x16 and len(value) > 2 and value[2] in (0x40, 0x41)):
                    continue
                if i in self.uuid:
                    return self.uuid[i]
            if kind == 0xFF and len(value) >= 2:
                maker = struct.unpack_from("<H", value)[0]
                # Every Apple device uses this maker ID: only 12 19 is a Find My signal away from its owner
                if maker in self.mfg and (maker != 0x004C or value[2:4] == b"\x12\x19"):
                    return self.mfg[maker]
            if kind in (0x08, 0x09):
                name = value.decode("utf-8", "replace").strip("\0 ").lower()
                if name in self.names:
                    return self.names[name]
        return self.oui.get(addr[:8]) if public else None


def ad_fields(data):
    i = 0
    while i < len(data) and data[i]:
        n = data[i]
        if i + 1 + n > len(data):
            return
        yield data[i + 1], data[i + 2:i + 1 + n]
        i += 1 + n
