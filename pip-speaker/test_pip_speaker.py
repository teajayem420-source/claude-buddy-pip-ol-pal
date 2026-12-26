"""Pretend ears and gadgets, no hardware needed:  python3 -m unittest"""
import hashlib
import hmac
import json
import math
import os
import random
import struct
import threading
import unittest
import urllib.error
import urllib.request

import pip_locate as p
from pip_signatures import BASE_UUID, Signatures

SIGS = Signatures(os.path.join(p.HERE, "pip-gadgets.json"))
KEY = bytes(range(16))
AIRTAG = bytes.fromhex("1eff4c001219") + bytes(25)
ROOM = {"Left": (0, 0), "Right": (4, 0), "Back left": (0, 5), "Back right": (4, 5)}


def packet(name, records, key=KEY):
    b = b"PIP1" + bytes([len(name)]) + name.encode()
    for gid, rssi, maker, data in records:
        b += gid + struct.pack("b", rssi) + (b"\1" + maker if maker else bytes(4)) + bytes([len(data)]) + data
    return b + hmac.new(key, b, hashlib.sha256).digest()[:16]


def signal(spot, ear, at_1m=-62, wobble=0.0, rng=random):
    return at_1m - 25 * math.log10(max(0.3, math.dist(spot, ear))) + rng.gauss(0, wobble)


def field(kind, value):
    return bytes([len(value) + 1, kind]) + value


class Recognise(unittest.TestCase):
    def kind(self, data, public=False, addr="C1:22:33"):
        s = SIGS.match(public, addr, data)
        return s and s["type"]

    def test_gadgets(self):
        self.assertEqual(self.kind(AIRTAG), "AIRTAG")
        self.assertEqual(self.kind(field(0x16, b"\xaa\xfe\x40" + bytes(20))), "GOOGLE_TAG")
        self.assertEqual(self.kind(field(0x16, b"\x5a\xfd" + bytes(20))), "SAMSUNG_TAG")
        self.assertEqual(self.kind(field(0x03, b"\xed\xfe")), "TILE")
        self.assertEqual(self.kind(field(0x07, BASE_UUID + struct.pack("<I", 0x3100))), "RAVEN")
        maker = next(iter(SIGS.oui))
        self.assertTrue(self.kind(b"", True, maker))
        self.assertIsNone(self.kind(b"", False, maker))

    def test_ordinary_things_ignored(self):
        self.assertIsNone(self.kind(bytes.fromhex("0aff4c001005031c000000")))   # an iPhone
        self.assertIsNone(self.kind(bytes.fromhex("06ff4c00120200")))            # AirTag with its owner
        self.assertIsNone(self.kind(field(0x16, b"\xaa\xfe\x10" + bytes(8))))   # a web-link beacon
        self.assertIsNone(self.kind(field(0x09, b"JBL Flip 6")))


class Locate(unittest.TestCase):
    def test_finds_spot(self):
        for spot in ((1, 1), (3, 4), (2, 2.5)):
            for strength in (-72, -62, -52):   # weak and strong gadgets land in the same place
                got = p.locate({n: signal(spot, e, strength) for n, e in ROOM.items()}, ROOM)
                self.assertLess(math.dist(spot, (got["x"], got["y"])), 1.3)

    def test_few_ears(self):
        self.assertIsNone(p.locate({}, ROOM))
        self.assertEqual(p.locate({"Left": -60, "Right": -50}, ROOM), {"near": "Right"})

    def test_radius_is_honest(self):
        rng, inside = random.Random(1), 0
        for _ in range(60):
            spot, strength = (rng.uniform(-2, 6), rng.uniform(-2, 7)), rng.gauss(-62, 8)
            got = p.locate({n: signal(spot, e, strength, 6, rng) for n, e in ROOM.items()}, ROOM)
            inside += math.dist(spot, (got["x"], got["y"])) <= got["within"]
        self.assertGreater(inside / 60, 0.55)


class Packets(unittest.TestCase):
    REC = [(b"ABCDEFGH", -61, b"\x00\x25\xdf", AIRTAG), (b"12345678", -90, None, b"")]

    def test_round_trip(self):
        self.assertEqual(p.unpack(packet("Left", self.REC), KEY),
                         ("Left", [(b"ABCDEFGH", -61, "00:25:DF", AIRTAG), (b"12345678", -90, None, b"")]))

    def test_bad_ones_refused(self):
        good = packet("Left", self.REC)
        self.assertIsNone(p.unpack(packet("Left", self.REC, bytes(16)), KEY))
        for n in range(len(good)):
            self.assertIsNone(p.unpack(good[:n], KEY))
        body = b"PIP1\x04Left" + b"ABCDEFGH" + bytes(5) + b"\xff"   # sealed, but claims more data than it has
        self.assertIsNone(p.unpack(body + hmac.new(KEY, body, hashlib.sha256).digest()[:16], KEY))


class Whole(unittest.TestCase):
    def test_ears_to_map(self):
        m = p.Map(SIGS, ROOM)
        for n, e in ROOM.items():
            m.add(*p.unpack(packet(n, [(b"ABCDEFGH", round(signal((3, 4), e)), None, AIRTAG)]), KEY), 1000)
        m.add("Stranger", [(b"ABCDEFGH", -10, None, AIRTAG)], 1000)
        d = m.listing(1001)
        self.assertEqual(len(d["gadgets"]), 1)
        self.assertEqual(d["gadgets"][0]["place"]["near"], "Back right")
        self.assertTrue(all(e["on"] for e in d["ears"]))
        later = m.listing(1100)["gadgets"][0]      # gone quiet: keeps its last place
        self.assertFalse(later["now"])
        self.assertEqual(later["place"], d["gadgets"][0]["place"])
        m.add("Left", [], 1000 + p.KEEP_S + 1)
        self.assertEqual(m.listing(1000 + p.KEEP_S + 1)["gadgets"], [])

    def test_page_needs_code(self):
        srv = p.page_server(p.Map(SIGS, ROOM), "sesame-code", 0)
        threading.Thread(target=srv.serve_forever, daemon=True).start()
        base = "http://127.0.0.1:%d" % srv.server_port
        opener = urllib.request.build_opener(urllib.request.ProxyHandler({}))
        with self.assertRaises(urllib.error.HTTPError) as e:
            opener.open(base + "/map.json?code=wrong")
        e.exception.close()
        with opener.open(base + "/map.json?code=sesame-code") as r:
            self.assertEqual(len(json.load(r)["ears"]), 4)
        srv.shutdown()
        srv.server_close()


if __name__ == "__main__":
    unittest.main()
