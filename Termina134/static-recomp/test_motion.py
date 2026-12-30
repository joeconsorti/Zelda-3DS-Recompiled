# SPDX-License-Identifier: GPL-2.0-or-later
"""Fixture and readback checks without a cartridge or a graphics driver."""
from pathlib import Path
from tempfile import TemporaryDirectory
import unittest

from check_saved_route import MASKS, controls, mask_frames, motion_report


class MotionReplay(unittest.TestCase):
    def test_mask_selection_and_recording(self):
        with TemporaryDirectory() as temp:
            directory = Path(temp)
            for route, mask in MASKS.items():
                with self.subTest(route=route):
                    end = controls(route, directory)
                    _, x, y = mask
                    at = 1385 if y == 173 else 700
                    self.assertIn(f'{at} {0x80000000 | y << 16 | x:x}',
                                  (directory/'touch').read_text().splitlines())
                    self.assertIn(f'{at+70} 400', (directory/'pad').read_text().splitlines())
                    frames = mask_frames(mask)
                    self.assertLess(frames[-1], end)
                    self.assertLess(frames[0], at+103)
                    self.assertGreater(frames[-1], at+206)

    def test_history_report(self):
        with TemporaryDirectory() as temp:
            log = Path(temp)/'gpu.log'
            csv = Path(temp)/'motion.csv'
            def report(pattern):
                rows = ['Verified repeat abcdef']*len(pattern)
                for i, mark in enumerate(pattern):
                    h, changed, delta = {'-': (0,0,0), 'x': (1,20,4),
                                         '~': (1,18,0), '!': (0,1,1)}[mark]
                    rows.append(f'Motion /t/frame-{i+1}.bin history={h} changed={changed} significant={delta}')
                log.write_text('\n'.join(rows))
                return motion_report(log, range(1, 1+len(pattern)), csv)
            self.assertEqual(report('-xx~-'), ([2,3,4], [2,3]))
            for pattern in ['-x-x-', 'xx-', '-xx', '-~~-', '----', '-!x-']:
                with self.subTest(pattern=pattern), self.assertRaises(RuntimeError):
                    report(pattern)


if __name__ == '__main__':
    unittest.main()
