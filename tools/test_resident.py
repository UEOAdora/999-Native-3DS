import unittest

from resident import PAGE, partition


class ResidentTests(unittest.TestCase):
    def test_shared_pages_and_alignment(self):
        data = bytes(i % 251 for i in range(6 * PAGE + 23))
        resident, media, pages = partition(
            data,
            [(4, PAGE + 1), (PAGE + 8, 2 * PAGE), (4 * PAGE, 2 * PAGE)],
        )
        self.assertEqual(pages, [0, -1, -2, 1, -3, -4, 2])
        for i, index in enumerate(pages):
            src, pos = (media, ~index) if index < 0 else (resident, index)
            self.assertEqual(
                src[pos * PAGE:(pos + 1) * PAGE], data[i * PAGE:(i + 1) * PAGE]
            )

    def test_invalid_ranges(self):
        for ranges in [[(0, 6), (5, 4)], [(1, PAGE)], [(1, 0)]]:
            with self.assertRaises(ValueError):
                partition(bytes(PAGE), ranges)
