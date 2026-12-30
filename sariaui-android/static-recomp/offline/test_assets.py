# SPDX-License-Identifier: GPL-2.0-or-later
"""Exercise the native asset lookup using a small synthetic directory tree."""
import ctypes as c
import io
from pathlib import Path
import struct
import subprocess
import tempfile
from assets import decode, pack

HERE = Path(__file__).resolve().parent


def fixture():
    tree = bytearray(320)
    struct.pack_into('<I', tree, 0, 40)
    struct.pack_into('<II', tree, 12, 40, 56)
    struct.pack_into('<III', tree, 28, 96, 76, 192)
    struct.pack_into('<I', tree, 64 + 20, 8)
    tree[88:96] = 'data'.encode('utf-16le')
    for pos, parent, name, off, n in ((96, 24, 'hero', 0, 22), (136, 0, 'aa', 32, 4)):
        struct.pack_into('<I', tree, pos, parent)
        struct.pack_into('<QQ', tree, pos + 8, off, n)
        encoded = name.encode('utf-16le')
        struct.pack_into('<I', tree, pos + 28, len(encoded))
        tree[pos + 32:pos + 32 + len(encoded)] = encoded
    tree[192:214] = b'LzS\1' + struct.pack('<III', 0, 6, 6) + b'\x07abc\xee\xf0'
    tree[224:228] = b'test'
    return tree


class Assets(c.Structure):
    _fields_ = [('data', c.c_void_p), ('count', c.c_uint32), ('bytes', c.c_uint64)]


def test():
    with tempfile.TemporaryDirectory() as tmp:
        lib = Path(tmp) / 'assets.so'
        subprocess.run(['c++', '-std=c++20', '-fPIC', '-shared', HERE / 'assets.cpp',
                        '-o', lib], check=True)
        module = c.CDLL(str(lib))
        load = module.saria_open_assets
        load.argtypes = [c.POINTER(Assets), c.c_void_p, c.c_uint64]
        load.restype = c.c_bool
        asset = module.saria_asset
        asset.argtypes = [c.POINTER(Assets), c.c_char_p, c.POINTER(c.c_uint64)]
        asset.restype = c.c_void_p
        tree = fixture()
        out = Path(tmp) / 'pack.bin'
        with out.open('wb') as f:
            assert pack(io.BytesIO(tree), 0, len(tree), f) == (2, 1)
        image = out.read_bytes()
        # Exercise the phone's disk-backed conversion in a different order
        # from the sorted output directory.
        models = bytearray(tree)
        models[128:136] = '.zar'.encode('utf-16le')
        def derived(name, data):
            assert name == b'data/.zar' and data == b'abcabc'
            yield b'@z', b'last'
            yield b'@a', b'first'
        cache = Path(tmp) / 'generated'
        for spool in (None, io.BytesIO()):
            with cache.open('wb') as f:
                assert pack(io.BytesIO(models), 0, len(models), f, convert=derived, spool=spool) == (4, 3)
            if spool is None:
                reference = cache.read_bytes()
            else:
                assert reference == cache.read_bytes()
        index = Assets()
        assert load(index, image, len(image))
        size = c.c_uint64()
        for path, value in ((b'aa', b'test'), (b'data/hero', b'abcabc')):
            p = asset(index, path, size)
            assert p and size.value == len(value) and c.string_at(p, size.value) == value
        assert not asset(index, b'missing', size) and size.value == 0
        for offset in (0, 11, 15, 16, 23, 31, 39, 40, 47, 55, 63):
            bad = bytearray(image)
            bad[offset] ^= 255
            assert not load(index, bytes(bad), len(image)) and not index.data
        assert not load(index, image, 16385)
        try:
            decode(tree[192:213])
        except ValueError:
            pass
        else:
            raise AssertionError('accepted truncated asset')
        print('Asset packaging, expansion, lookup, ordering and bounds checks passed')


if __name__ == '__main__':
    test()
