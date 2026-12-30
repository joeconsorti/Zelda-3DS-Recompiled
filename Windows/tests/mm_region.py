# SPDX-License-Identifier: GPL-2.0-or-later
"""Run with a built MM3D/runtime folder and a local supported US reference.
Tests cartridge ID routing and data integrity, not actual European localization.
"""
import sys
import struct
from pathlib import Path
from tempfile import TemporaryDirectory
import shutil

runtime, original = map(Path, sys.argv[1:])
sys.path[:0] = [str(runtime), str(runtime/'port.zip')]
from mm_import import EUROPE, USA, inspect, check_program, romfs_extent

with TemporaryDirectory() as temp:
    copy = Path(temp)/'fixture.3ds'
    shutil.copyfile(original, copy)
    title, program, files = inspect(copy, [])
    assert title == USA
    check_program(program)
    with copy.open('r+b') as f:
        f.seek(288)
        start = int.from_bytes(f.read(4), 'little')*512
        f.seek(start+280)
        f.write(struct.pack('<Q', EUROPE))
    title, actual, regional_files = inspect(copy, [])
    assert title == EUROPE and actual == program and files == regional_files
    offset, size = romfs_extent(copy)
    with copy.open('r+b') as f:
        f.seek(offset+size-1)
        byte = f.read(1)[0]
        f.seek(offset+size-1)
        f.write(bytes([byte ^ 1]))
    try:
        inspect(copy, [])
    except ValueError as error:
        assert 'integrity verification at level 3' in str(error), error
        print('Damaged asset rejected:',error)
    else:
        raise AssertionError('Damaged RomFS passed')
