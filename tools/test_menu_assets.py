"""Check the menu atlas against the native bottom-screen button widths."""

import struct
import unittest
from pathlib import Path

import menu_assets


@unittest.skipUnless(
    all(Path("C:/Windows/Fonts", f).is_file() for f in ("simsun.ttc", "msyh.ttc")),
    "Windows UI fonts required",
)
class MenuAssets(unittest.TestCase):
    def test_native_sizes(self):
        data, header = menu_assets.menu_atlas()
        for line in header.splitlines():
            if not line.startswith("#define UI_"):
                continue
            _, name, pos = line.split()
            pos = int(pos)
            w, h = struct.unpack_from("<HB", data, pos)
            mask = data[pos + 3 : pos + 3 + w * h]
            self.assertEqual(len(mask), w * h, name)
            self.assertIn(255, mask, name)
            if name.startswith("UI_TITLE_"):
                self.assertLessEqual(w, 206, name)
                self.assertLessEqual(h, 26, name)
                self.assertGreater(len(set(mask)), 2, name)
            else:
                self.assertLessEqual(h, 18, name)
                self.assertLessEqual(set(mask), {0, 255}, name)
            if name.startswith(("UI_SLOT", "UI_AUTO")):
                self.assertLessEqual(w, 66, name)
            if name.startswith("UI_N") and name[4:].isdigit():
                self.assertLessEqual(w, 8, name)


if __name__ == "__main__":
    unittest.main()
