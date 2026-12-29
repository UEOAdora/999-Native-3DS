import json
import struct
import tempfile
import unittest
from pathlib import Path

from pinned_art import ART, LAYOUT, digest, validate


class PinnedArtTests(unittest.TestCase):
    def setUp(self):
        tmp = tempfile.TemporaryDirectory()
        self.addCleanup(tmp.cleanup)
        self.local = Path(tmp.name)
        self.base = self.local / "release-art"
        self.base.mkdir()
        for name in LAYOUT + ART:
            (self.local / name).write_bytes(b"local")
            (self.base / name).write_bytes(b"asset")
        rom = bytearray(8208)
        struct.pack_into("<4I", rom, 4096, 0x3953464E, 1, len(rom), 10)
        struct.pack_into("<II", rom, 4112 + 7 * 20, 8192, 16)
        struct.pack_into("<III", rom, 8192, 0x3154534E, 123, 16)
        (self.base / "base.romfs").write_bytes(rom)
        manifest = {n: digest(self.local / n) for n in LAYOUT}
        manifest.update({n: digest(self.base / n) for n in ART})
        (self.local / "pinned-art.json").write_text(json.dumps(manifest))

    def test_original_tag(self):
        validate(self.local)
        self.assertIn("#define EXHIBITS_TAG 123u", (self.local / "pinned_art.h").read_text())

    def test_reject_layout_change(self):
        (self.local / "supplement.h").write_bytes(b"changed")
        with self.assertRaisesRegex(ValueError, "supplement.h"):
            validate(self.local)

    def test_reject_fallback(self):
        (self.base / "room-hud.bin").write_bytes(b"local")
        with self.assertRaisesRegex(ValueError, "room-hud.bin"):
            validate(self.local)

    def test_missing_romfs(self):
        (self.base / "base.romfs").unlink()
        with self.assertRaises(FileNotFoundError):
            validate(self.local)
