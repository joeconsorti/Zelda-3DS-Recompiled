# SPDX-License-Identifier: GPL-2.0-or-later
"""Run from the shader folder with verify_gpu and a clean boot capture folder."""
import os
from pathlib import Path
import struct
import subprocess
import sys
from tempfile import TemporaryDirectory

gpu, capture = map(Path, sys.argv[1:])
first = (capture / 'frame-1.bin').read_bytes()
blank = (capture / 'frame-7.bin').read_bytes()
assert struct.unpack_from('<8sII', blank) == (b'MMFRAME2', 0, 0)
words, = struct.unpack_from('<I', blank, 16)
assert struct.unpack_from('<III', blank, 20 + words * 4) == (0, 0, 0)
assert struct.unpack_from('<I', first, 12) == (1,)
# This capture has a six-vertex UI quad, no indices and no mesh slots.
end = len(first) - 6 * 56 - 12
assert struct.unpack_from('<I', first, end) == (6,) and first[-8:] == bytes(8)

with TemporaryDirectory() as tmp:
    root = Path(tmp)
    def write(name, data):
        path = root / name
        path.write_bytes(data)
        return path
    red = write('clear.bin', struct.pack('<8s6I', b'MMFRAME2', 0xff000000, 0, 0, 0, 0, 0))
    black = write('frame-7.bin', blank)
    valid = write('frame-1.bin', first)
    malformed = write('missing-vertices.bin', first[:end] + bytes(12))
    env = dict(os.environ, MM_ATLAS='1', MM_PICTURE='28 2 3 100 65 100 1 100 100 100 100')
    env.pop('MM_TOP_ONLY',None)
    subprocess.run([gpu,valid,red,black,valid],env=env,check=True)
    assert Path(str(black)+'.rgba').read_bytes() == bytes((0,0,0,255))*400*480
    top = Path(str(red)+'.rgba').read_bytes()
    assert top[:400*240*4] == bytes((255,0,0,255))*400*240
    assert top[400*240*4:] == bytes((0,0,0,255))*400*240
    assert subprocess.run([gpu,malformed],env=env).returncode == 4
    print('PASS colored upper clear, full black clear, subsequent quad, rejected missing geometry')
