# SPDX-License-Identifier: GPL-2.0-or-later
"""Compare the same native pause captures on all output shapes and world scales.

Run from the prepared shader directory. Supply verify_gpu and five captures
in order (gameplay background, Items, Masks, Gear, Map). Original captures
and readbacks are never changed.
"""
import argparse
import os
from pathlib import Path
import subprocess
from tempfile import TemporaryDirectory


def verify(runner, captures, work):
    frames = []
    for page, capture in zip((0, 3, 2, 1, 4), captures, strict=True):
        dest = work / f'{page}.bin'
        dest.symlink_to(capture.resolve())
        for ext in ('.upper', '.page'):
            src = Path(str(capture)+ext)
            if page or ext == '.upper':
                assert src.is_file(), src
                if ext == '.page':
                    assert int(src.read_text()) == page, src
                Path(str(dest)+ext).symlink_to(src.resolve())
        frames.append(dest)
    for w in (960, 1280, 1680, 2560):
        header = {}
        for scale in range(1, 7):
            env = dict(os.environ, MM_WINDOW=f'{w} 720', MM_EXPAND='1', MM_ATLAS='1',
                       MM_PICTURE=f'0 {scale} 2 100 100 100 100 100 100 100 100')
            subprocess.run([runner, *frames], env=env, check=True)
            for page in frames[1:]:
                pixels = Path(str(page)+'.rgba').read_bytes()
                assert len(pixels) == w*720*4
                strip = pixels[:w*74*4]
                assert header.setdefault(page, strip) == strip, (page, w, scale)
                for x in (0, w-1):
                    i = (w*30+x)*4
                    assert sum(strip[i:i+3]) > 18, (page, w, x)
        print(f'PASS {w}x720 across 1x to 6x')


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('runner', type=Path)
    parser.add_argument('captures', type=Path, nargs=5)
    args = parser.parse_args()
    with TemporaryDirectory() as tmp:
        verify(args.runner.resolve(), args.captures, Path(tmp))
