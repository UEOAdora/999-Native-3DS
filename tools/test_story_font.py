import unittest
from pathlib import Path

import story_font


class StoryFontTests(unittest.TestCase):
    def test_private_codes(self):
        codes = story_font.read_codes()
        self.assertEqual(len(codes), len(set(codes.values())))
        for index, expected in [(107, None), (418, "一"), (1245, "平"),
                                (1561, "握"), (1941, "淳"), (2333, "紧"),
                                (2994, "门"), (3061, "需")]:
            self.assertEqual(codes.get(index), expected)

    def test_private_signs(self):
        self.assertEqual(story_font.fallback([0]*11), [0]*16)
        for i in range(11):
            rows = story_font.fallback([1 << i]*11)
            self.assertEqual(len(rows), 16)
            self.assertEqual(sum(x.bit_count() for x in rows), 14)
            self.assertLess(max(rows), 1 << 15)

    @unittest.skipUnless(Path("C:/Windows/Fonts/simsun.ttc").exists(), "Windows font")
    def test_same_menu_pixels(self):
        face = story_font.menu_face()
        for c in "对话记录系统设置保存淳平握门。":
            rows = story_font.strike(face, c)
            mask = face.getmask(c, mode="1")
            x, y, _, _ = face.getbbox(c, mode="1")
            w, h = mask.size
            actual = {(i, j) for j, row in enumerate(rows)
                      for i in range(16) if row & (1 << i)}
            expected = {(x+i, y+j) for j in range(h) for i in range(w)
                        if mask[j*w+i]}
            self.assertEqual(actual, expected, c)
