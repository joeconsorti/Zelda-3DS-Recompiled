# SPDX-License-Identifier: GPL-2.0-or-later
"""Exercise terrain lookup without a game image."""
import struct
import unittest
from unittest.mock import patch

import mm_meadow


class MeadowTests(unittest.TestCase):
    def setUp(self):
        self.pack = bytearray(72)
        self.scene = bytearray(72)
        self.scene[:8] = b'MM10GPU1'
        struct.pack_into('<6I', self.scene, 8, 72, 48, 0, 0, 2, 72)
        for offset in (0, 36):
            struct.pack_into('<HHI', self.pack, offset+8, 2, 2, 0x675a)
        self.pack[56:70] = b'turi_n_yuka_01'
        # An unrelated alias comes first. The input's second header is
        # the recognized shoreline tile, pointing at the same pixels.
        struct.pack_into('<6I', self.scene, 48, 0, 32, 4, 36, 32, 4)
        self.sig = mm_meadow.m.fingerprint(bytes(16))
        self.item = (2, 2, 0x675a, self.sig, 1, True)

    def resolve(self):
        with patch.dict(mm_meadow.GROUND, {'turi_n_yuka_01': self.item}):
            return mm_meadow.resolve(self.pack, self.scene)

    def test_alias_order(self):
        expected = {32: (2, 2, self.sig, 1, True, True)}
        self.assertEqual(self.resolve(), expected)
        struct.pack_into('<6I', self.scene, 48, 36, 32, 4, 0, 32, 4)
        self.assertEqual(self.resolve(), expected)

    def test_different_plane_and_format(self):
        self.scene[32] = 1
        self.assertEqual(self.resolve(), {})
        self.scene[32] = 0
        self.pack[48] ^= 1
        self.assertEqual(self.resolve(), {})

    def test_truncated_span(self):
        for offset in (12, 60, 64, 68):
            with self.subTest(offset=offset):
                previous = self.scene[offset:offset+4]
                struct.pack_into('<I', self.scene, offset, 0xfffffff0)
                with self.assertRaises(ValueError):
                    self.resolve()
                self.scene[offset:offset+4] = previous


if __name__ == '__main__':
    unittest.main()
