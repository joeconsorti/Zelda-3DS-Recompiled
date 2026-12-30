# SPDX-License-Identifier: GPL-2.0-or-later
"""Feed CMB revision 10 and MM UI records to Saria's offline Vulkan compiler."""
from pathlib import Path
import struct
import sys
from cartridge import check
ROOT = Path(__file__).resolve().parent
sys.path[:0] = [str(ROOT / 'offline'), str(ROOT / 'port')]
import materials as m
from materials import word, half, STAGE


def models(pack):
    for i in range(m.HEADER.unpack_from(pack)[1]):
        name, length, start, size = m.RECORD.unpack_from(pack, m.HEADER.size + m.RECORD.size*i)
        if pack[name:name+1] == b'@':
            continue
        end = start + size
        while (c := pack.find(b'cmb ', start, end)) >= 0:
            start = c + 4
            if c+76 > end or word(pack, c+8) != 10:
                continue
            size = word(pack, c+4)
            check(76 <= size <= end-c, 'truncated CMB10')
            for i, tag in enumerate((b'skl ', b'qtrs', b'mats', b'tex ', b'sklm', b'luts', b'vatr')):
                p = c + word(pack, c+36+i*4)
                check(c+76 <= p <= c+size-8 and pack[p:p+4] == tag, f'CMB10 {tag!r}')
            yield c, size
            start = c+size


def lighting(pack, c, size, at, curves):
    value = 0
    if not pack[at]:
        return 0
    slot = pack[at+0xf1]
    if slot != 255:
        src = half(pack, at+0xf2)
        scale, = struct.unpack_from('<f', pack, at+0xf4)
        check(src in (0x62a0, 0x62a1, 0x62a2) and scale in (.25, .5, 1, 2, 4, 8), f'light source {src:x} {scale}')
        p = c+word(pack, c+56)
        end = p+word(pack, p+4)
        check(end <= c+size and p+20+4*slot <= end and slot < word(pack, p+8), 'light slot')
        q = p+word(pack, p+16+4*slot)
        check(q+16 <= end and half(pack, q) == 2, 'light curve')
        n = half(pack, q+2)
        check(1 < n <= 256 and q+16+n*16 <= end, 'light knots')
        keys = tuple(struct.iter_unpack('<ifff', pack[q+16:q+16+n*16]))
        check(all(a[0] <= b[0] for a,b in zip(keys,keys[1:])), "light domain")
        index = curves.setdefault((keys, scale), len(curves)+1)
        check(index <= 511, 'light overflow')
        value = (index & 63) | ((index >> 6) << 10) | (64 if src == 0x62a2 else 16384 if src == 0x62a1 else 0)
    if half(pack, at+0xde) != 0x62c8:
        unit = half(pack, at+0xdc)-0x84c0
        check(half(pack, at+0xde) == 0x62c9 and 0 <= unit < 3 and pack[at+0xe0] <= 1, 'normal map')
        value |= ((unit+1)<<7) | (pack[at+0xe0]<<9)
    return value


def samples(keys, scale):
    # Same cubic Hermite interpolation as distribution_shader, at PICA LUT spacing.
    i = 0
    for x in range(256):
        while i+1 < len(keys) and keys[i+1][0] <= x:
            i += 1
        start, y, _, outgoing = keys[i]
        if x > start and i+1 < len(keys):
            end, target, incoming, _ = keys[i+1]
            span = end-start
            t = (x-start)/span
            y += (target-y)*(3-2*t)*t*t + span*t*(1-t)*(outgoing*(1-t)-incoming*t)
        yield round(65535*max(0, min(1, y*scale)))


scene_formula = m.scene_formula


def entries(pack, curves):
    for c,size in models(pack):
        p = c+word(pack, c+44)
        end = c+word(pack, c+48)
        table = p+12+364*word(pack, p+8)
        check(table <= end <= c+size and (end-table)%40 == 0, 'CMB10 material table')
        for at in range(p+12,table,364):
            n = word(pack, at+0x120)
            check(1 <= n <= 6, 'CMB10 stage count')
            stages = []
            for i in range(n):
                s = table+40*half(pack, at+0x124+2*i)
                check(s+40 <= end, 'CMB10 stage index')
                stages.append(STAGE.unpack_from(pack,s))
            raw = pack[at:at+364]
            fixed = raw[:1]+raw[4:5]+raw[0xdc:0xe1]+raw[0xf0:0xf8]+raw[0x134:0x142]
            key = m.fingerprint(fixed+b''.join(STAGE.pack(*s) for s in stages))
            yield at, scene_formula(stages), m.pipeline(pack, at), lighting(pack,c,size,at,curves), key


def interfaces(initial):
    # UI materials have inline stages. The descriptor's upper flag bits
    # and virtual address range differ from the US OoT executable.
    for at in range(0, len(initial)-79, 4):
        n = word(initial,at+36)
        if not 1 <= n <= 6 or at+40+n*40 > len(initial):
            continue
        if word(initial,at+48) != 0x85798579:
            continue
        stages = list(STAGE.iter_unpack(initial[at+40:at+40+n*40]))
        if not all(stage[0] in m.FORMULAS or stage[0] == 0x86ae for stage in stages):
            continue
        yield m.fingerprint(b''.join(STAGE.pack(*s)[:38] for s in stages)), m.formula(stages)


def post_shaders(folder, source):
    # Bake the same fullscreen vertex program and filters as the OoT host.
    vertex = folder / 'fullscreen.vert'
    shared = source / 'src/video_core/host_shaders/full_screen_triangle.vert'
    vertex.write_text('#version 450\n'+shared.read_text())
    result = {'scene/fullscreen': vertex}
    for name in ('bloom', 'glow', 'lighting', 'resolve'):
        key = name + '.frag'
        result['custom/'+key] = m.PORT/'render'/key
    return result


def generate(folder, archive, source):
    shaders = {'custom/ui.vert': m.PORT/'render/ui.vert', 'custom/ui.frag': m.PORT/'render/ui.frag'}
    shaders.update(post_shaders(folder, source))
    def scene(pack, curves):
        yield from entries(pack, curves)
        with (folder/'mm_curves.inc').open('w') as out:
            for keys,scale in curves:
                values = list(samples(keys,scale))
                out.write(''.join(f'{a+(b<<16)}u,' for a,b in zip(values[::2],values[1::2]))+'\n')
    stats = m.generate(folder,shaders,archive,models=scene,interfaces=interfaces,cmb10=True)
    m.add_render_shaders(folder,shaders,source,cmb10=True)
    return stats, shaders
