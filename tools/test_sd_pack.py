"""Synthetic split volume tests. No game inputs required."""
import hashlib
import json
from pathlib import Path
import shutil
import struct
import tempfile
import unittest
from unittest.mock import patch

import sd_pack
from sd_update import DIRECTORY, run


class SplitTest(unittest.TestCase):
    def setUp(self):
        work = tempfile.TemporaryDirectory()
        self.addCleanup(work.cleanup)
        self.base = Path(work.name)
        self.old = self.base / "old"
        self.new = self.base / "new"
        self.delta = self.base / "delta"
        self.source = self.base / "source"
        self.demo = self.base / "demo"
        self.demo.write_bytes(b"movie")
        self.content = bytearray(32768)
        struct.pack_into("<4I", self.content, 4096, 0x3953464E, 1, len(self.content), 2)
        struct.pack_into("<5I", self.content, 4112, 8192, 9472, 9472, 0, 0)
        struct.pack_into("<5I", self.content, 4132, 17664, 15104, 15104, 0, 0)
        self.content[8192:] = hashlib.shake_128(b"test").digest(len(self.content)-8192)
        self.make(self.old)
        self.manifest = self.old / DIRECTORY / "jp.json"

    def make(self, root):
        self.source.write_bytes(self.content)
        with patch.object(sd_pack, "CHUNK", 8192):
            sd_pack.pack(root / DIRECTORY, self.source, self.demo, bytes(4096),
                         ["voice", "art"], "jp")

    def test_delta(self):
        self.make(self.new)
        run("jp", self.new, self.manifest, self.delta)
        self.assertFalse(self.delta.exists())
        self.content[16384] ^= 1
        self.make(self.new)
        run("jp", self.new, self.manifest, self.delta)
        self.assertEqual(len(list(self.delta.rglob("*.bin"))), 1)
        shutil.copytree(self.delta, self.old, dirs_exist_ok=True)
        run("jp", self.old)
        data = b"".join((self.old / DIRECTORY / (part["sha256"] + ".bin")).read_bytes()[40:]
                        for part in json.loads(self.manifest.read_text())["parts"])
        self.assertEqual(data, self.content + self.demo.read_bytes())

    def test_bad_data(self):
        self.make(self.new)
        wrong = self.base / "en.json"
        wrong.write_text(self.manifest.read_text().replace('"jp"', '"en"'))
        with self.assertRaises(ValueError):
            run("jp", self.new, wrong, self.delta)
        part = next(self.old.rglob("*.bin"))
        buf = bytearray(part.read_bytes())
        for pos in (0, -1):
            buf[pos] ^= 1
            part.write_bytes(buf)
            with self.assertRaises(ValueError):
                run("jp", self.old)
            buf[pos] ^= 1
        part.unlink()
        with self.assertRaises(FileNotFoundError):
            run("jp", self.old)


if __name__ == "__main__":
    unittest.main()
