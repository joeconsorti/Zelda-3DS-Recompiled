# SPDX-License-Identifier: GPL-2.0-or-later
from pathlib import Path
import os
import struct
import subprocess
import tempfile
from compile import translate

root = Path(__file__).resolve().parent
def image(*ops):
    return struct.pack('<'+'I'*len(ops), *ops)

# Original test program: save LR, call a summation loop, write a result,
# request a host callback and return via the saved PC.
program = image(0xe92d4010, 0xeb000002, 0xe5812000, 0xef000007, 0xe8bd8010,
                0xe3a02000, 0xe0802002, 0xe2500001, 0x1afffffc, 0xe12fff1e)
source = translate(program, 0x1000, 0x1000, [7])
assert 'switch' not in source and 'fn_00001014(c,' in source
for bad in (image(0xe12fff10), image(0xeaffffff), image(0xef000001),
            image(0xe12fff33), image(0xe3a0f000), image(0x0a000000,0xe12fff1e,0xffffffff),
            image(0xe12fff1e)+b'x'):
    try:
        translate(bad, 0x1000, 0x1000)
    except ValueError:
        continue
    raise AssertionError(bad)
with tempfile.TemporaryDirectory() as tmp:
    d = Path(tmp)
    (d/'example.bin').write_bytes(program)
    subprocess.run(['python3',root/'compile.py',d/'example.bin',d/'unit.cpp',
                    '--base','0x1000','--entry','0x1000','--service','7'],check=True)
    assert (d/'unit.cpp').read_text() == source
    # A second independently compiled routine checks carry, overflow and predication.
    (d/'flags.cpp').write_text(translate(image(0xe0902001,0x63a03005,0x23a04006,0xe12fff1e),
                                        0x8000,0x8000).replace('saria_run','test_flags'))
    flags=['-std=c++20','-Wall','-Wextra','-Werror','-O2','-I',root]
    subprocess.run([os.environ.get('CXX','g++'),*flags,d/'unit.cpp',d/'flags.cpp',
                    root/'test.cpp','-o',d/'verify'],check=True)
    subprocess.run([d/'verify'],check=True)
    if 'ANDROID_NDK_HOME' in os.environ:
        subprocess.run(['bash',root/'android.sh',d/'example.bin',d/'libexample.so',
                        '--base','0x1000','--entry','0x1000','--service','7'],check=True)
        # A rejected input must not replace the last successful output.
        prior = (d/'libexample.so').read_bytes()
        (d/'example.bin').write_bytes(image(0xe12fff10))
        assert subprocess.run(['bash',root/'android.sh',d/'example.bin',d/'libexample.so',
                              '--base','0x1000','--entry','0x1000']).returncode != 0
        assert (d/'libexample.so').read_bytes() == prior
        print('Android ARM64 link and rejection passed')
