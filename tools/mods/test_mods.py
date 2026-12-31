# SPDX-License-Identifier: GPL-2.0-or-later
"""Offline integration tests. No game input, saves or installed app required."""
from pathlib import Path
from struct import pack, pack_into
import os
import shlex
import subprocess
from tempfile import TemporaryDirectory
import unittest

from PIL import Image
import zmod

HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[1]


def fixture(game):
    rom = bytearray(16704)
    pack_into('<8sII', rom, 0, b'SARPCK01', 2, 16384)
    name = 64
    for i, (key, offset, length) in enumerate([
        (b'@rgba/0000675a/8x8/0000000000000000', 16384, 256),
        (b'layout/test.ctxb', 16640, 64),
    ]):
        pack_into('<IIQQ', rom, 16+i*24, name, len(key), offset, length)
        rom[name:name+len(key)] = key
        name += len(key)
    if game == 'oot':
        return rom, rom
    pack_into('<HH', rom, 16384+8, 8, 8)
    scene = pack('<8s6I', b'MM10GPU1', 300, 288, 0, 0, 1, len(rom))
    return rom, scene + bytes(256) + pack('<3I', 16384, 32, 64)


class Packs(unittest.TestCase):
    def test_naming_grid(self):
        vendor = ROOT/'Termina134/static-recomp/vendor/dekui'
        cxx = shlex.split(os.environ.get('CXX', 'g++'))
        runner = shlex.split(os.environ.get('MOD_TEST_RUNNER', ''))
        with TemporaryDirectory() as tmp:
            exe = Path(tmp)/'check_names'
            subprocess.run([*cxx, '-std=c++20', '-O1', '-I', ROOT/'sariaui-android/src',
                            '-I', vendor, '-I', vendor/'externals/mm3d-imgui',
                            HERE/'check_names.cpp', '-o', exe], check=True)
            subprocess.run([*runner, exe, vendor/'externals/rocknroll-one/latin.ttf'], check=True)

    def test_both_loaders(self):
        for game, project in [('oot', 'sariaui-android'), ('mm', 'Termina134')]:
            with self.subTest(game=game), TemporaryDirectory() as tmp:
                root = Path(tmp)
                rom, scene = fixture(game)
                (root/'rom').write_bytes(rom)
                (root/'scene').write_bytes(scene)
                catalog = zmod.catalog(game, rom, scene)
                self.assertEqual(len(catalog), 2)
                source, packs = root/'source', root/'textures'
                packs.mkdir()
                png = source/next(k for k in catalog if k.endswith('.png'))
                file = source/'romfs/layout/test.ctxb'
                for path in [file, png]:
                    path.parent.mkdir(parents=True)
                def build(name):
                    zmod.build(game, rom, scene, catalog, source, packs/name)
                for name, value in [('a.zmod', 30), ('b.zmod', 55), ('c.zmod', 90)]:
                    Image.new('RGBA', (32, 32), (value, 21, 33, 255)).save(png)
                    file.write_bytes(bytes([value+22])*64)
                    build(name)
                (packs/'c.zmod').rename(packs/'c.zmod.off')
                (packs/'bad.zmod').write_bytes(b'truncated')
                good = (packs/'a.zmod').read_bytes()
                file.write_bytes(b'too small')
                with self.assertRaises(ValueError):
                    build('a.zmod')
                file.write_bytes(bytes([9])*64)
                for size in [(24, 24), (32, 16), (8, 8)]:
                    Image.new('RGBA', size, (0, 0, 0, 0)).save(png)
                    with self.assertRaises(ValueError):
                        build('a.zmod')
                self.assertEqual((packs/'a.zmod').read_bytes(), good)
                static = ROOT/project/'static-recomp'
                cxx = shlex.split(os.environ.get('CXX', 'g++'))
                runner = shlex.split(os.environ.get('MOD_TEST_RUNNER', ''))
                subprocess.run([*cxx, '-std=c++20', '-O1', '-I', static,
                                '-I', ROOT/'sariaui-android/src', HERE/'check.cpp',
                                static/'offline/assets.cpp', '-o', root/'check'], check=True)
                subprocess.run([*runner, root/'check', game], cwd=root, check=True)


if __name__ == '__main__':
    unittest.main()
