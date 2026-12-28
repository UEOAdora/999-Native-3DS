"""Check the imported clock pixels, including the silent zero after the beeps."""
import re
import struct
import unittest
from pathlib import Path


LOCAL = Path(__file__).resolve().parents[1] / "local"
# Centre of each red bar, clockwise from the top, then the middle.
BARS = [(32, 10), (45, 20), (42, 43), (32, 54), (18, 43), (22, 20), (32, 32)]
MASKS = (0x3F, 0x06, 0x5B, 0x4F, 0x66, 0x6D, 0x7D, 0x07, 0x7F, 0x6F)


@unittest.skipUnless((LOCAL / "game.h").exists(), "Local import required")
class OpeningClock(unittest.TestCase):
    def test_digits(self):
        header = (LOCAL / "game.h").read_text("utf8")
        table = header.split(" clockDigits[]={", 1)[1].split("};", 1)[0]
        offsets = re.findall(r"\{64,64,(\d+)\}", table)
        self.assertEqual(len(offsets), 10)
        with (LOCAL / "assets.bin").open("rb") as art:
            for index, offset in enumerate(offsets):
                art.seek(int(offset))
                pixels = struct.unpack("<4096H", art.read(8192))
                mask = sum(
                    1 << i for i, (x, y) in enumerate(BARS)
                    if pixels[y * 64 + x] >> 11 > 12
                )
                self.assertEqual(mask, MASKS[9 - index], f"digit {9 - index}")
