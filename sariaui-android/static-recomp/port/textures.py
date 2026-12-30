# SPDX-License-Identifier: GPL-2.0-or-later
import ctypes
import hashlib
import os
from pathlib import Path
import struct
import subprocess
from cartridge import check
from geometry import prepare_meshes
from sound import convert
from sequences import compile_cues


class Converter:
    # Includes the full native mesh stream and the authored RGBA mip chains.
    max_derived_bytes = 768*1024**2

    def __init__(self, folder, lib=None):
        self.image = folder / 'initial.bin'
        if lib is None:
            lib = folder / 'textures.so'
            subprocess.run([os.getenv('HOST_CXX', 'c++'), '-std=c++20', '-O3', '-shared', '-fPIC',
                            Path(__file__).parent / 'host/textures.cpp',
                            Path(__file__).parent / 'host/geometry.cpp', '-o', lib], check=True)
        self.decode = ctypes.CDLL(str(lib)).convertTexture
        self.decode.argtypes = [ctypes.c_void_p] + [ctypes.c_uint32]*4 + [ctypes.c_void_p]*2
        self.decode.restype = ctypes.c_int
        self.primitive = ctypes.CDLL(str(lib)).convertPrimitive
        self.primitive.argtypes = self.decode.argtypes
        self.primitive.restype = ctypes.c_uint32
        self.primitives = self.vertices = self.indices = 0
        self.count = self.models = self.model_textures = 0
        self.cues = self.variants = self.waves = self.rejected = self.rests = 0
        self.names = set()
        self.mips = set()
        self.levels = 0

    def __call__(self, name, raw):
        if name.endswith(b'.bcsar'):
            for path, pcm in convert(name, raw):
                self.waves += 1
                yield path, pcm
            if name == b'sound/QueenSound.bcsar':
                for path, notes in compile_cues(raw, self.image.read_bytes()):
                    if path == b'@audio/rejections':
                        self.rejected = len(notes)-notes.count(0)
                    if not path.startswith(b'@cue/'):
                        yield path, notes
                        continue
                    if path.count(b'/') == 1:
                        if notes.startswith(b'SARREST2'):
                            self.rests += 1
                        else:
                            self.cues += 1
                    else:
                        self.variants += 1
                    yield path, notes
            return
        # One sorted directory per source archive. Model offsets refer to
        # the decompressed file. Texture names follow in original CMB order.
        models, keys, mip_keys = [], [], []
        prior_end = 0
        for tag, version in ((b'ctxb', 1), (b'cmb ', 6)):
            at = -1
            while (at := raw.find(tag, at+1)) != -1:
                if at+24 > len(raw):
                    break
                size, v = struct.unpack_from('<II', raw, at+4)
                if v != version or not 24 <= size <= len(raw)-at:
                    continue
                if version == 1:
                    directory, data = struct.unpack_from('<II', raw, at+16)
                else:
                    check(size >= 68, 'short CMB header')
                    directory, data = struct.unpack_from('<I16xI', raw, at+44)
                check(directory+12 <= size and raw[at+directory:at+directory+4] == b'tex ',
                      'invalid texture table')
                length, entries = struct.unpack_from('<II', raw, at+directory+4)
                check(directory+length <= size and length == 12+36*entries, 'invalid texture count')
                if version == 6:
                    check(at >= prior_end, 'overlapping CMB records')
                    prior_end = at+size
                    models.append(struct.pack('<4I', at, size, len(keys), entries))
                for j in range(entries):
                    n, levels, w, h, fmt, offset = struct.unpack_from('<IH2xHHII', raw, at+directory+12+36*j)
                    check(data+offset+n <= size and 0 < w <= 1024 and 0 < h <= 1024, 'texture range')
                    start = at+data+offset
                    key = ctypes.create_string_buffer(64)
                    pixels = ctypes.create_string_buffer(w*h*4)
                    check(self.decode(bytes(raw[start:start+n]), n, w, h, fmt, key, pixels),
                          f'unsupported texture {fmt:x} {w}x{h}')
                    if version == 6:
                        keys.append(key.raw)
                        mip = b''
                        if levels > 1:
                            check(levels <= 4, 'unexpected mip count')
                            # In Rev 1, all mips remain complete multiples of an
                            # 8x8 tile. They follow level zero without padding.
                            pixels_total = sum((w >> i)*(h >> i) for i in range(levels))
                            check(n*8 % pixels_total == 0, 'invalid mip layout')
                            bits = n*8 // pixels_total
                            at_level = start + w*h*bits//8
                            chain = bytearray()
                            for i in range(1, levels):
                                x, y = w >> i, h >> i
                                level_bytes = x*y*bits//8
                                rgba = ctypes.create_string_buffer(x*y*4)
                                check(self.decode(bytes(raw[at_level:at_level+level_bytes]), level_bytes, x, y, fmt,
                                                  ctypes.create_string_buffer(64), rgba), 'invalid mip')
                                chain.extend(rgba.raw)
                                at_level += level_bytes
                                self.levels += 1
                            mip = b'@mip/' + hashlib.sha256(chain).hexdigest()[:48].encode()
                            if mip not in self.mips:
                                self.mips.add(mip)
                                yield mip, chain
                        mip_keys.append(mip.ljust(64, b'\0'))
                    self.count += 1
                    if key.value not in self.names:
                        self.names.add(key.value)
                        yield key.value, pixels.raw
        if models:
            geometry = prepare_meshes(self.primitive, raw, models)
            if geometry:
                payload, draws, vertices, indices = geometry
                self.primitives += draws
                self.vertices += vertices
                self.indices += indices
                yield b'@geo/'+name, payload
            self.models += len(models)
            self.model_textures += len(keys)
            yield b'@cmb/'+name, (struct.pack('<8sII', b'SARCMB02', len(models), len(keys))
                                  + b''.join(models) + b''.join(keys) + b''.join(mip_keys))
