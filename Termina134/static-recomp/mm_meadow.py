# SPDX-License-Identifier: GPL-2.0-or-later
"""Associate MM ground planes with the shared blade rules at asset preparation."""
import mmap
import struct

from mm_materials import check, m


# Exact base mips only. Mixed textures carry paths, roots and stone edging
# alongside grass. Never classify a whole material by its name or colour.
# name -> (width, height, format, decoded FNV-1a, Saria rule, mixed terrain)
GROUND = {
    'clnorth_yuka_02': (128, 128, 0x675a, 0x3cd82d9a5c1af540, 1, False),
    'clnorth_yuka_03': (256, 256, 0x675b, 0x51ff92175112507d, 8, True),
    'clwash_yuka_01':  (256, 256, 0x675a, 0x5f1022ecbdc44f85, 8, True),
    'clwash_yuka_02':  (256, 256, 0x675a, 0x06166f489e17bf23, 8, True),
    'dog_yuka_01':     (256, 256, 0x675a, 0x00e38be77556066a, 8, True),
    'dog_yuka_02':     (256, 256, 0x675a, 0x5305f60ea81d9369, 8, True),
    'gb_yuka_01':      (256, 256, 0x675a, 0x2009f51fb046174d, 8, True),
    'gb_yuka_01c':     (128, 128, 0x675a, 0x1f7c3f2719815064, 8, True),
    'milk_yuka_01':    (256, 256, 0x675a, 0x798eac482bea3a62, 8, True),
    'milk_yuka_02':    (256, 256, 0x675a, 0xbe26773e8e914952, 8, True),
    'tl_yuka_02':      (128, 128, 0x675a, 0x354a3edde902b725, 1, False),
    'tl_tunagi_03':    (128, 64,  0x675a, 0xb8793bf02da46f80, 8, True),
    # The mounted opening and the clearing use different floor images.
    'op_yuka_01':      (256, 256, 0x675a, 0xe2798ee658da4444, 1, True),
    'lw_yuka_02':      (256, 256, 0x675a, 0xc7d8b7912049c357, 1, True),
    'km_yuka_01':      (256, 256, 0x675a, 0xf4ddd7ccf9d59e6c, 1, True),
    'km_yuka_02':      (256, 256, 0x675a, 0x5cc209d5d0979c9b, 1, True),
    'km_yuka_05':      (128, 256, 0x675a, 0xb53a75d907f35070, 1, True),
    'nm_yuka_03':      (128, 256, 0x675a, 0x4922f999b85f4467, 1, True),
    'turi_n_yuka_01':  (128, 128, 0x675a, 0x13cb4c4148dff8ff, 1, True),
    'turi_n_yuka_02':  (128, 128, 0x675a, 0x866eda4e2db1692d, 1, True),
}

# Both materials span dry bank and lake bed. The water mesh in this room
# lies at zero in the ground meshes' coordinate system.
SHORE = {'turi_n_yuka_01', 'turi_n_yuka_02'}

# Zero is reserved for the beginning of the fairy pass, ahead of the
# transient halo sprites. Ground rules are one-based.
FOREGROUND = {'chat_00': (64, 128, 0x14016758, 0x458e0fc90a3807a9, 0, False)}


def resolve(pack, scene):
    total, end, models, shapes, count, size = struct.unpack_from('<6I', scene, 8)
    start = end + (models + shapes) * 16
    check(scene[:8] == b'MM10GPU1' and size == len(pack) and
          32 <= end and start + count * 12 == total == len(scene), 'grass index')
    mapped = {}
    for pos in range(start, total, 12):
        info, offset, words = struct.unpack_from('<III', scene, pos)
        check(info + 36 <= size, 'grass texture header')
        name = pack[info+20:info+36].split(b'\0', 1)[0].decode('ascii', 'replace')
        entry = GROUND.get(name) or FOREGROUND.get(name)
        if not entry or offset in mapped:
            continue
        w, h, fmt, signature, rule, mixed = entry
        if struct.unpack_from('<HHI', pack, info+8) != (w, h, fmt):
            continue
        check(32 <= offset and offset % 4 == 0 and w*h <= words and
              offset + 4*words <= end, 'grass base mip')
        if m.fingerprint(scene[offset:offset+4*w*h]) == signature:
            mapped[offset] = (w, h, signature, rule, mixed, name in SHORE)
    return mapped


def generate(archive, directory, scene_path=None):
    with archive.open('rb') as src, (scene_path or directory/'scene.bin').open('rb') as compiled, \
            mmap.mmap(src.fileno(), 0, access=mmap.ACCESS_READ) as pack, \
            mmap.mmap(compiled.fileno(), 0, access=mmap.ACCESS_READ) as scene:
        mapped = resolve(pack, scene)
    temp = directory/'mm_meadow.tmp'
    with temp.open('w') as out:
        for offset, (w, h, sig, rule, mixed, shore) in sorted(mapped.items()):
            out.write(f'{{{offset}u,{w},{h},0x{sig:016x}ull,{rule},{int(mixed)},{int(shore)}}},\n')
    temp.replace(directory/'mm_meadow.inc')
    return sum(rule != 0 for _, _, _, rule, _, _ in mapped.values())
