# SPDX-License-Identifier: GPL-2.0-or-later
"""Prepare immutable US CMB vertices and local triangle indices by archive."""
import ctypes
import struct
from cartridge import check


def primitives(model):
    def word(at):
        return struct.unpack_from('<I', model, at)[0]

    def half(at):
        return struct.unpack_from('<H', model, at)[0]

    mesh = word(48)
    if not mesh:
        return
    check(model[mesh:mesh+4] == b'sklm', 'invalid skeleton mesh')
    shapes = mesh + word(mesh+12)
    check(model[shapes:shapes+4] == b'shp ', 'invalid shape table')
    for i in range(word(shapes+8)):
        shape = shapes + half(shapes+16+i*2)
        check(model[shape:shape+4] == b'sepd', 'invalid shape')
        for j in range(half(shape+8)):
            group = shape + half(shape+264+j*2)
            check(model[group:group+4] == b'prms' and word(group+8) == 1, 'invalid primitive group')
            draw = group + word(group+20)
            check(model[draw:draw+4] == b'prm ' and half(draw+16) == 0x1403, 'expected 16-bit indices')
            count, start = struct.unpack_from('<HH', model, draw+20)
            check(count and count % 3 == 0, 'invalid triangle count')
            yield shape, start*2, count


def prepare_meshes(convert, raw, models):
    records = []
    data = bytearray()
    total_vertices = total_indices = 0
    for entry in models:
        at, size = struct.unpack_from('<II', entry)
        model = bytes(raw[at:at+size])
        for shape, start, count in primitives(model):
            vertices = ctypes.create_string_buffer(count*56)
            indices = ctypes.create_string_buffer(count*2)
            used = convert(model, size, shape, start, count, vertices, indices)
            check(0 < used <= count, f'invalid CMB vertex data at {at+shape:x}')
            records.append((at+shape, start, count, used, len(data)))
            data.extend(vertices.raw[:used*56])
            data.extend(indices.raw)
            if count % 2:
                data.extend(bytes(2))
            total_vertices += used
            total_indices += count
    if not records:
        return
    records.sort()
    check(all(a[:3] != b[:3] for a,b in zip(records, records[1:])), 'duplicate primitive')
    header = struct.pack('<8sII', b'SARGEO03', len(records), len(data))
    directory = b''.join(struct.pack('<5I', *record) for record in records)
    return header + directory + data, len(records), total_vertices, total_indices
