"""Check compatibility without importing game data."""

import unittest

from save_layout import save_version


class SaveLayout(unittest.TestCase):
    def test_references(self):
        def version(text=32, voice=2, jump=1, symbols=("x", "y"), scene=16):
            return save_version(
                "A01", [[53, jump]], symbols, [(text, voice, 0)], [scene]
            )

        current = version()
        self.assertEqual(current, version(text=1024))
        self.assertNotEqual(current, version(voice=3))
        self.assertNotEqual(current, version(jump=0))
        self.assertNotEqual(current, version(symbols=("y", "x")))
        self.assertNotEqual(current, version(scene=64))


if __name__ == "__main__":
    unittest.main()
