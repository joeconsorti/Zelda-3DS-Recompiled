# SPDX-License-Identifier: GPL-2.0-or-later
"""Test CMB directories from a synthetic archive or a private full preparation."""
import argparse
import ctypes
import hashlib
import json
import mmap
from pathlib import Path
import struct
import sys
import tempfile

port = Path(__file__).resolve().parents[1]
sys.path[:0] = [str(port), str(port.parent)]
from textures import Converter
sys.path.insert(0, str(port.parent / "offline"))
from assets import HEADER, RECORD, MAGIC


def model(intensity):
    raw = bytearray(192)
    struct.pack_into('<4sII', raw, 0, b'cmb ', len(raw), 6)
    struct.pack_into('<I16xI', raw, 44, 80, 128)
    struct.pack_into('<4sII', raw, 80, b'tex ', 48, 1)
    struct.pack_into('<I4xHHII', raw, 92, 64, 8, 8, 0x14016756, 0)
    raw[128:] = bytes([intensity])*64
    return raw


def triangle():
    """Minimal US-format model with a nonzero index offset and repeated corners."""
    raw = bytearray(640)
    mesh, shapes, shape = 96, 112, 132
    group, draw = shape+268, shape+296
    vatr, elements = 456, 568
    struct.pack_into('<4sII', raw, 0, b'cmb ', len(raw), 6)
    struct.pack_into('<II4xIII', raw, 44, 72, mesh, vatr, elements, 600)
    struct.pack_into('<4sII', raw, 72, b'tex ', 12, 0)
    struct.pack_into('<4s8xI', raw, mesh, b'sklm', shapes-mesh)
    struct.pack_into('<4s4xI4xH', raw, shapes, b'shp ', 1, shape-shapes)
    struct.pack_into('<4s4xHH', raw, shape, b'sepd', 1, 1)
    struct.pack_into('<IfI', raw, shape+36, 0, .5, 0x1406)
    struct.pack_into('<H', raw, shape+264, group-shape)
    struct.pack_into('<4s4xI8xI', raw, group, b'prms', 1, draw-group)
    struct.pack_into('<4s12xIHH', raw, draw, b'prm ', 0x1403, 6, 1)
    struct.pack_into('<4s8xII', raw, vatr, b'vatr', 36, 76)
    struct.pack_into('<9f', raw, vatr+76, *range(2,20,2))
    struct.pack_into('<7H', raw, elements, 123, 2,1,0,0,1,2)
    return raw


def check():
    with tempfile.TemporaryDirectory() as tmp:
        converter = Converter(Path(tmp))
        source = bytes(16) + model(37) + model(200) + model(37)
        assets = dict(converter(b'actor/example.zar', source))
        directory = assets.pop(b'@cmb/actor/example.zar')
        assert struct.unpack_from('<8sII', directory) == (b'SARCMB02', 3, 3)
        assert len(assets) == 2 and len(directory) == 64 + 3*128
        for i, level in enumerate((37, 200, 37)):
            record = struct.unpack_from('<4I', directory, 16+i*16)
            assert record == (16+192*i, 192, i, 1)
            key = directory[64+i*64:128+i*64].rstrip(b'\0')
            assert assets[key] == bytes([level]*3+[255])*64
        # A second file can refer to the same immutable texture even if
        # its pixels were emitted while packing another archive.
        later = dict(converter(b'actor/next.zar', model(37)))
        assert len(later) == 1 and later[b'@cmb/actor/next.zar'][32:] == directory[64:128]+bytes(64)
        assert converter.models == converter.model_textures == 4
        mesh = triangle()
        geometry = dict(converter(b'actor/triangle.zar', mesh))[b'@geo/actor/triangle.zar']
        assert struct.unpack_from('<8sII5I', geometry) == (b'SARGEO03', 1, 180, 132, 2, 6, 3, 0)
        assert struct.unpack_from('<3f', geometry, 36) == (7,8,9)
        assert struct.unpack_from('<6H', geometry, 36+168) == (0,1,2,2,1,0)
        struct.pack_into('<H', mesh, 570, 3)
        assert not converter.primitive(bytes(mesh), len(mesh), 132, 2, 6,
                                       ctypes.create_string_buffer(6*56), ctypes.create_string_buffer(12))
    print('Packed model offsets, texture order and cross-archive reuse passed')


def verify_geometry(pack, offsets, name, base, entries):
    """Reconstruct the packed stream without the C++ converter."""
    from geometry import primitives
    location, size = offsets[b'@geo/'+name]
    magic, count, length = struct.unpack_from('<8sII', pack, location)
    assert magic == b'SARGEO03' and size == 16 + count*20 + length
    records = {}
    for i in range(count):
        shape, start, n, used, offset = struct.unpack_from('<5I', pack, location+16+i*20)
        assert 0 < used <= n <= 65535 and not offset % 4 and offset+56*used+2*n <= length
        records[shape, start, n] = used, location+16+count*20+offset
    assert len(records) == count
    vertices = indices = 0
    formats = {0x1400: 'b', 0x1401: 'B', 0x1402: 'h', 0x1403: 'H', 0x1406: 'f'}
    def f32(x):
        return struct.unpack('<f', struct.pack('<f', x))[0]
    for rel, span in entries:
        model = pack[base+rel:base+rel+span]
        vatr, elements = struct.unpack_from('<II', model, 56)
        for shape, start, n in primitives(model):
            used, at = records.pop((rel+shape, start, n))
            original = struct.unpack_from(f'<{n}H', model, elements+start)
            remap = dict.fromkeys(original)
            assert len(remap) == used
            for j, value in enumerate(remap):
                remap[value] = j
            assert struct.unpack_from(f'<{n}H', pack, at+56*used) == tuple(map(remap.get, original))
            mask, = struct.unpack_from('<H', model, shape+10)
            influence, = struct.unpack_from('<H', model, shape+260)

            def channel(slot, components):
                desc = shape+36+slot*28
                offset, scale, kind, constant = struct.unpack_from('<IfHH', model, desc)
                if constant or not (mask & (1 << slot)):
                    value = struct.unpack_from(f'<{components}f', model, desc+12)
                    return [value]*used
                pos, = struct.unpack_from('<I', model, vatr+16+8*slot)
                fmt = struct.Struct(f'<{components}{formats[kind]}')
                return [tuple(x*scale for x in fmt.unpack_from(model, vatr+pos+offset+id*fmt.size))
                        for id in remap]

            skin = [(0,)*8]*used
            if mask & 64:
                joints = channel(6, influence)
                weights = channel(7, influence) if mask & 128 else [(1,0,0,0)]*used
                skin = []
                for ids, factors in zip(joints, weights):
                    values = [0]*8
                    total = 0
                    for f in factors:
                        total = f32(total+f32(f))
                    for k, (joint, weight) in enumerate(zip(ids, factors)):
                        if weight:
                            values[k] = int(joint)
                            values[4+k] = int(f32(f32(f32(weight)*255)/total)+.5)
                    skin.append(tuple(values))
            secondary = channel(4,2) if mask & 16 else [(0,0)]*used
            normals = channel(1,3) if mask & 2 else [(0,0,0)]*used
            for i, (p, c, uv, bones) in enumerate(zip(channel(0,3), channel(2,4), channel(3,2), skin)):
                normal = [int(max(-1,min(1,f32(x)))*127+(.5 if x>0 else -.5)) for x in normals[i]]
                expected = struct.pack('<9f8B4b2f', *p, *c, *uv, *bones, *normal, 0, *secondary[i])
                assert expected == pack[at+56*i:at+56*i+56], (name, shape, i)
            vertices += used
            indices += n
    assert not records
    return count, vertices, indices


def verify(folder):
    """Resolve every packed texture key and compare the actual RGBA bytes."""
    counts = json.loads((folder / 'manifest.json').read_text())['assets']
    with tempfile.TemporaryDirectory() as tmp, (folder / 'assets.pack').open('rb') as stream, \
            mmap.mmap(stream.fileno(), 0, access=mmap.ACCESS_READ) as pack:
        decode = Converter(Path(tmp)).decode
        magic, count, payload = HEADER.unpack_from(pack)
        assert magic == MAGIC and count == counts['files']
        offsets = {}
        for i in range(count):
            p, length, at, size = RECORD.unpack_from(pack, HEADER.size+i*RECORD.size)
            assert p+length <= payload <= at <= at+size <= len(pack)
            offsets[pack[p:p+length]] = at, size
        models = textures = archives = 0
        chains = set()
        lower_levels = 0
        primitives = vertices = indices = 0
        for name, (at, size) in offsets.items():
            if not name.startswith(b'@cmb/'):
                continue
            archives += 1
            base, length = offsets[name[5:]]
            tag, n, total = struct.unpack_from('<8sII', pack, at)
            assert tag == b'SARCMB02' and size == 16 + n*16 + total*128
            keys = at+16+n*16
            first = end = 0
            spans = []
            for i in range(n):
                rel, span, start, entries = struct.unpack_from('<4I', pack, at+16+i*16)
                assert end <= rel and rel+span <= length and start == first
                spans.append((rel, span))
                cmb = base+rel
                assert struct.unpack_from('<4sII', pack, cmb) == (b'cmb ', span, 6)
                tex, data = struct.unpack_from('<I16xI', pack, cmb+44)
                assert struct.unpack_from('<4sII', pack, cmb+tex) == (b'tex ', 12+36*entries, entries)
                for j in range(entries):
                    size_in, levels, w, h, fmt, pos = struct.unpack_from('<IH2xHHII', pack, cmb+tex+12+36*j)
                    assert data+pos+size_in <= span and 0 < w <= 1024 and 0 < h <= 1024
                    offset = cmb+data+pos
                    key = ctypes.create_string_buffer(64)
                    pixels = ctypes.create_string_buffer(w*h*4)
                    assert decode(pack[offset:offset+size_in], size_in, w, h, fmt, key, pixels)
                    location = keys+64*(start+j)
                    assert pack[location:location+64] == key.raw, (name, i, j)
                    rgba, size_out = offsets[key.value]
                    assert pack[rgba:rgba+size_out] == pixels.raw, (name, i, j)
                    mip = location+64*total
                    mip_key = pack[mip:mip+64].rstrip(b'\0')
                    if levels <= 1:
                        assert not mip_key
                        continue
                    assert 2 <= levels <= 4
                    # Split the source independently by each level's area.
                    area = sum((w >> k)*(h >> k) for k in range(levels))
                    decoded = bytearray()
                    consumed = w*h*size_in//area
                    for k in range(1, levels):
                        x, y = w >> k, h >> k
                        chunk, remainder = divmod(x*y*size_in, area)
                        assert not remainder
                        tile = ctypes.create_string_buffer(4*x*y)
                        src = offset+consumed
                        assert decode(pack[src:src+chunk], chunk, x, y, fmt, key, tile)
                        consumed += chunk
                        decoded.extend(tile.raw)
                        lower_levels += 1
                    assert consumed == size_in
                    assert mip_key == b'@mip/'+hashlib.sha256(decoded).hexdigest()[:48].encode()
                    chains.add(mip_key)
                    chain, length_out = offsets[mip_key]
                    assert pack[chain:chain+length_out] == decoded, (name, i, j)
                first += entries
                end = rel+span
            assert first == total
            draws, v, ix = verify_geometry(pack, offsets, name[5:], base, spans)
            primitives += draws
            vertices += v
            indices += ix
            models += n
            textures += total
        assert (primitives, vertices, indices) == (counts['primitives'], counts['vertices'], counts['indices'])
        print(f'Verified {primitives} primitives, {vertices} vertices and {indices} indices')
        assert models == counts['models'] and textures == counts['model_textures']
        assert (len(chains), lower_levels) == (counts['mip_chains'], counts['mip_levels'])
        print(f'Verified {lower_levels} lower levels across {len(chains)} mip chains')
        print(f'Verified {textures} texture references across {models} models in {archives} archives')


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--prepared', type=Path)
    args = parser.parse_args()
    check()
    if args.prepared:
        verify(args.prepared)
