"""Asset-free regression checks for the A01 presentation import."""

import struct
import unittest

import countdown
import numpy as np
import tiles


def address(x, y, width):
    # Interleave the bottom three bits, as the GPU does inside an 8x8 tile.
    base = y // 8 * 8 * width + x // 8 * 64
    return base + sum(
        (((x >> i) & 1) + 2 * ((y >> i) & 1)) << (2 * i) for i in range(3)
    )


class Presentation(unittest.TestCase):
    def test_opening(self):
        original = np.arange(425)
        frames = list(original)
        # Exercise repeats before, on and after a clock cue, including the
        # fade-in and the transition to zero.
        frames[:42] = [0] * 42
        duplicates = [67, 72, 81, 229, 247, 281, 300, 355, 389, 410, 413, 416]
        for i in duplicates:
            frames[i] = frames[i - 1]
        frames[-2:] = [frames[-3]] * 2
        t, copy = countdown.schedule(frames)
        self.assertTrue(np.all(t[1:] > t[:-1]))
        self.assertTrue(np.array_equal(np.flatnonzero(copy)[41:-2], duplicates))
        self.assertLessEqual(np.max(abs(t - 4 * original)), 2)
        fixed = [
            0,
            *range(
                countdown.START, countdown.START + 10 * countdown.STEP, countdown.STEP
            ),
            424,
        ]
        np.testing.assert_array_equal(t[fixed], original[fixed] * 4)
        steady, _ = countdown.schedule(original)
        np.testing.assert_array_equal(steady, original * 4)

    def test_texture_layout(self):
        # Exercise both DXT1 palette branches and all selector combinations.
        w, h = tiles.WIDTH, tiles.HEIGHT
        rng = np.random.default_rng(999)
        raw = rng.integers(0, 256, (tiles.BLOCKS, 8), dtype=np.uint8).tobytes()
        rgb = rng.integers(0, 65536, (h, w), dtype="<u2")
        image = bytearray(b"DXT1" + raw)
        rgb_offset = len(image)
        image.extend(b"RGB5" + rgb.tobytes())
        layer_offset = len(image)
        image.extend(rgb[:16, :24].tobytes())

        def append(data):
            at = len(image)
            image.extend(data)
            return at

        tiles.prepare(
            image, [0, rgb_offset], [(0, 0, 8, 16, 24, 16, layer_offset)], append
        )
        for x, y in [(i, j) for j in range(16) for i in range(24)] + [
            (w - 1, h - 1),
            (w // 2, h // 2),
        ]:
            slot = address(x, y, w)
            pixel = struct.unpack_from("<H", image, rgb_offset + 4 + 2 * slot)[0]
            self.assertEqual(pixel, rgb[y, x])
            if x < 24 and y < 16:
                layer = struct.unpack_from(
                    "<H", image, layer_offset + 2 * address(x, y, 24)
                )[0]
                self.assertEqual(layer, rgb[y, x])
            a, b, bits = struct.unpack_from(
                "<HHI", raw, 8 * (y // 4 * (w // 4) + x // 4)
            )
            index = (bits >> (2 * (y % 4 * 4 + x % 4))) & 3

            def blend(p, q, a=a, b=b):
                return sum(
                    ((((a >> s) & m) * p + ((b >> s) & m) * q) // (p + q)) << s
                    for s, m in ((11, 31), (5, 63), (0, 31))
                )

            expected = [a, b, blend(2 if a > b else 1, 1), blend(1, 2) if a > b else 0][
                index
            ]
            offset, packed = struct.unpack_from("<II", image, 4 + 8 * (slot // 16))
            sel = packed >> (2 * (slot % 16)) & 3
            self.assertEqual(
                struct.unpack_from("<H", image, offset + 2 * sel)[0], expected
            )


if __name__ == "__main__":
    unittest.main()
