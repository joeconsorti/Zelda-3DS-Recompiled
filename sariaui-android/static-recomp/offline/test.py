# SPDX-License-Identifier: GPL-2.0-or-later
"""Exercise the Android linker and the same native code in a static AArch64 test."""
import argparse
import os
from pathlib import Path
import shlex
import struct
import subprocess
import tempfile

from build import HERE, android, bake, emit, read_input, sources, vertices


def test():
    with tempfile.TemporaryDirectory() as tmp:
        folder = Path(tmp)
        src = folder / 'sample.bin'
        src.write_bytes(struct.pack('<13I',
            0xe3a0102a, 0xe5801000, 0xe5902000, 0xef000009,  # mov, str, ldr, svc
            0xe2823001, 0xef00000a, 0xeafffffe, 0xffffffff, 0xe5801000,
            0xe51f402c, 0xe55f502f, 0xef00000b, 0xe1a00000))
        try:
            read_input(src, False)
        except ValueError:
            pass
        else:
            raise AssertionError('invalid cartridge accepted')
        report = emit(folder, *read_input(src, True)[:2])
        assert report['direct_transfers'] == 3 and report['non_entries'] == 1, report
        assert report['direct_literals'] == 2
        # Synthetic DVLB forwards position and color.
        data = bytearray(124)
        for pos, value in ((0, 0x424c5644), (4, 1), (8, 40), (12, 0x504c5644), (20, 92),
                           (24, 3), (28, 104), (32, 1), (40, 0x454c5644), (104, 19 << 26),
                           (108, (19 << 26) | (1 << 21) | (1 << 12)), (112, 34 << 26), (116, 0x36f)):
            struct.pack_into('<I', data, pos, value)
        program = struct.pack('<I', len(data)) + data
        translated = vertices(folder / 'vertex', program, None)
        assert len(translated) == 2
        verify(folder, translated, False)
        # VCMP, VMRS, VCMPE against zero, signed and unsigned conversions,
        # a PC-relative VLDR and a pair of checked floating-point transfers.
        arithmetic = struct.pack('<13I',
            0xeeb40a60, 0xef000001, 0xeef1fa10, 0xeef54ac0,
            0xeeb81ac0, 0xeef81a60, 0xeebd2ac0, 0xeefc2ae0, 0xef000002,
            0xeddf3a01, 0xed904a00, 0xed814a00, 0xef000003)
        report = emit(folder, arithmetic, arithmetic)
        assert report['direct_literals'] == 1 and report['direct_transfers'] == 2, report
        cxx = shlex.split(os.getenv('ARM64_CXX', 'aarch64-linux-gnu-g++'))
        subprocess.run([*cxx, '-static', *sources(folder), HERE / 'test_scalar.cpp',
                        '-o', 'test_scalar'], cwd=folder, check=True)
        subprocess.run(['qemu-aarch64', './test_scalar'], cwd=folder, check=True)


def verify(folder, translated, real):
    shaders = bake(folder, translated=translated)
    assert {'startup/detile.comp', 'grass/vertex', 'scene/combined'} <= shaders.keys()
    print(f'Validated {len(shaders)} modules and built {android(folder).name}', flush=True)
    cxx = shlex.split(os.getenv('ARM64_CXX', 'aarch64-linux-gnu-g++'))
    source = 'check_game.cpp' if real else 'test_image.cpp'
    subprocess.run([*cxx, '-static', *sources(folder), '-fexceptions', HERE / source,
                    '-o', 'test_image'], cwd=folder, check=True)
    subprocess.run(['qemu-aarch64', './test_image'], cwd=folder, check=True)
    gpu(folder, real)


def gpu(folder, real=False):
    host = shlex.split(os.getenv('VK_CXX', 'c++'))
    libs = shlex.split(os.getenv('VK_LIBS', '-lvulkan'))
    subprocess.run([*host, '-std=c++20', '-O2', '-I', folder, HERE / 'shaders.cpp',
                    HERE / 'shaders.S', HERE / 'compute.cpp', HERE / 'graphics.cpp', HERE / 'test_gpu.cpp',
                    *libs, '-o', 'test_gpu'], cwd=folder, check=True)
    subprocess.run(['./test_gpu'] + (['game'] if real else []), cwd=folder, check=True)


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--game', type=Path, help='run with the private US Rev 1 input')
    args = parser.parse_args()
    if args.game:
        with tempfile.TemporaryDirectory() as tmp:
            folder = Path(tmp)
            text, data, programs, rom = read_input(args.game, False)
            print(emit(folder, text, data))
            verify(folder, vertices(folder / 'vertex', programs, rom), True)
    else:
        test()
