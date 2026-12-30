# SPDX-License-Identifier: GPL-2.0-or-later
"""Compile US model materials into Vulkan shader expressions and pipeline states.

The generated table is local to one private pack. Each entry is keyed by
the immutable material's file offset, independent of the game's allocator.
"""
from collections import Counter
import mmap
from pathlib import Path
import struct

from assets import HEADER, RECORD
from cartridge import check

PORT = Path(__file__).resolve().parent
STAGE = struct.Struct('<20H')
FORMULAS = {
    0x1e01: (1, '{0}'),
    0x2100: (2, '{0}*{1}'),
    0x0104: (2, '{0}+{1}'),
    0x8574: (2, '{0}+{1}-.5'),
    0x84e7: (2, '{0}-{1}'),
    0x8575: (3, 'mix({1},{0},{2})'),
    0x6401: (3, '{0}*{1}+{2}'),
    0x6402: (3, 'min({0}+{1},1.)*{2}'),
}
SOURCES = {0x8577: 'tint', 0x8578: 'prev', 0x8579: 'saved',
           0x6210: 'diffuse', 0x6211: 'specular',
           # The wall material's unused fourth unit only feeds unblended alpha.
           0x84c3: 'vec4(1.)',
           0x84c0: 't0', 0x84c1: 't1', 0x84c2: 't2'}
CHANNEL = {0x300: 'rgb', 0x302: 'a', 0x8580: 'r', 0x8582: 'g', 0x8584: 'b'}


def component(source, operand, constant, alpha):
    if source == 0x8576:
        check(constant < 6, 'invalid material color')
        name = f'constantColor(base,{constant}u)'
    else:
        name = SOURCES[source]
    field = CHANNEL[operand & ~1]
    if not alpha and len(field) == 1:
        field *= 3
    expr = f'{name}.{field}'
    return f'(1.-{expr})' if operand & 1 else expr


def expression(stage, alpha):
    if not alpha and stage[0] == 0x86ae:  # GL_DOT3_RGB
        a, b = (component(stage[6+i], stage[9+i], stage[18], False) for i in range(2))
        return f'vec3(4.*dot({a}-.5,{b}-.5))'
    start = 12 if alpha else 6
    count, template = FORMULAS[stage[int(alpha)]]
    return template.format(*(component(stage[start+i], stage[start+3+i], stage[18], alpha)
                             for i in range(count)))


def formula(stages):
    lines = []
    for stage in stages:
        rgb, alpha = expression(stage, False), expression(stage, True)
        scale = f'vec4({stage[2]}.,{stage[2]}.,{stage[2]}.,{stage[3]}.)'
        lines.append(f'prev=clamp(quantizeColor(vec4({rgb},{alpha}))*{scale},0.,1.);')
        # A saved channel is read two stages after the stage that wrote it.
        lines.append('saved=pending;')
        if stage[4] == 0x8578:
            lines.append('pending.rgb=prev.rgb;')
        if stage[5] == 0x8578:
            lines.append('pending.a=prev.a;')
    if not any('saved.' in line for line in lines):
        lines = [line for line in lines if line.startswith('prev=')]
    return '\n'.join(lines)


def scene_formula(stages):
    # CMB effect materials can animate the bound image independently of
    # the combiner. An alpha-only image decoded as (1,1,1,A) has no RGB
    # detail. If a stage reads color but no stage reads that slot's alpha,
    # use its single stored channel for intensity (also for R/G/B operands
    # driving alpha). Preserve white RGB for normal opacity masks and
    # glyphs. UI records have a different layout and use formula directly.
    code = formula(stages)
    prefix = []
    for i in range(3):
        if f't{i}.' in code and f't{i}.a' not in code:
            fmt = f'rgba[base+{129+i}u]'
            prefix.append(f'if({fmt}==0x14016757u || {fmt}==0x67616757u)t{i}.rgb=t{i}.aaa;')
    return '\n'.join([*prefix, code])


def half(data, at):
    return struct.unpack_from('<H', data, at)[0]


def word(data, at):
    return struct.unpack_from('<I', data, at)[0]


def distribution(pack, origin, size, material, curves):
    """Resolve the model's distribution 0 table before the pack is mapped."""
    if not pack[material] or pack[material+0xf1] == 255:
        return 0
    slot = pack[material+0xf1]
    source = half(pack, material+0xf2)
    check(source in (0x62a0, 0x62a2) and pack[material+0xf0] == 1 and
          word(pack, material+0xf4) == 0x3f800000, 'unsupported distribution input')
    at = origin + word(pack, origin+52)
    check(at+16 <= origin+size and pack[at:at+4] == b'luts', 'model lighting table')
    end = at + word(pack, at+4)
    check(end <= origin+size and at+20+slot*4 <= end and slot < word(pack, at+8),
          'model lighting slot')
    table = at + word(pack, at+16+slot*4)
    check(table+16 <= end and word(pack, table) == 0x10102, 'lighting interpolation')
    count = word(pack, table+4)
    check(1 < count <= 256 and table+16+count*16 <= end, 'lighting curve size')
    keys = tuple(struct.iter_unpack('<ifff', pack[table+16:table+16+count*16]))
    check(keys[0][0] == 0 and keys[-1][0] <= 255 and
          all(a[0] < b[0] for a, b in zip(keys, keys[1:])), 'lighting curve domain')
    profile = curves.setdefault(keys, len(curves)+1)
    check(profile <= 63, 'too many lighting curves')
    # The high bit selects normal-view instead of normal-halfway.
    return profile | (64 if source == 0x62a2 else 0)


def lighting_key(pack, origin, size, material, curves):
    # The low seven bits select the light distribution and its input.
    # Normal maps use a one-based texture unit and an optional reconstructed
    # positive Z. 0x48f6fc in the US title inverts the reconstruction flag
    # when writing the hardware disable bit.
    curve = distribution(pack, origin, size, material, curves)
    mode = half(pack, material+0xde)
    if mode == 0x62c8:
        return curve
    unit = half(pack, material+0xdc)-0x84c0
    rebuild = pack[material+0xe0]
    check(mode == 0x62c9 and 0 <= unit < word(pack, material+8) <= 3 and
          pack[material] == 1 and rebuild in (0, 1), 'unsupported normal map')
    return curve | ((unit+1) << 7) | (rebuild << 9)


def distribution_shader(curves):
    # Compile the authored cubic Hermite knots into polynomials. The
    # stored in/out slopes are derivatives per table step.
    lines = []
    for keys, profile in curves.items():
        lines.append(f'case {profile}u: {{')
        for (x, y, _, outgoing), (end, target, incoming, _) in zip(keys, keys[1:]):
            span = end-x
            delta = target-y
            a = (span*(outgoing+incoming)-2*delta)/(span**3)
            b = (3*delta-span*(2*outgoing+incoming))/(span**2)
            lines.append(f'if(x<{end}.){{float t=x-{x}.;')
            lines.append(f'return clamp((({a}*t+({b}))*t+({outgoing}))*t+({y}),0.,1.);}}')
        lines.append(f'return {keys[-1][1]};}}')
    return '\n'.join(lines)


def fingerprint(data):
    key = 14695981039346656037
    for octet in data:
        key = ((key ^ octet)*1099511628211) & 0xffffffffffffffff
    return key


def entries(pack, curves):
    assets = {}
    for i in range(HEADER.unpack_from(pack)[1]):
        key, length, offset, size = RECORD.unpack_from(pack, HEADER.size+RECORD.size*i)
        assets[pack[key:key+length]] = offset
    for name, directory in assets.items():
        if not name.startswith(b'@cmb/'):
            continue
        for i in range(word(pack, directory+8)):
            rel, size = struct.unpack_from('<II', pack, directory+16+i*16)
            origin = assets[name[5:]] + rel
            mats = origin + word(pack, origin+40)
            end = origin + word(pack, origin+44)
            count = word(pack, mats+8)
            table = mats + 12 + count*348
            check(pack[mats:mats+4] == b'mats' and table <= end <= origin+size, 'material table')
            for j in range(count):
                offset = mats+12+348*j
                total = word(pack, offset+0x120)
                check(1 <= total <= 6, 'material stage count')
                stages = []
                for k in range(total):
                    at = table + STAGE.size * half(pack, offset+0x124+2*k)
                    check(at + STAGE.size <= end, 'material stage reference')
                    stages.append(STAGE.unpack_from(pack, at))
                lighting = lighting_key(pack, origin, size, offset, curves)
                # Copied bindings can lose the owning file offset. Key
                # only shader and pipeline inputs, including the actual
                # referenced stages rather than file-local stage numbers.
                material = pack[offset:offset+348]
                fixed = (material[:1]+material[4:5]+material[0xdc:0xe1]+
                         material[0xf0:0xf8]+material[0x134:0x142])
                key = fingerprint(fixed+b''.join(STAGE.pack(*s) for s in stages))
                yield offset, scene_formula(stages), pipeline(pack, offset), lighting, key


# Convert at build time to VkBlendFactor, VkBlendOp and VkCompareOp.
FACTORS = {0: 0, 1: 1, 0x300: 2, 0x301: 3, 0x302: 6, 0x303: 7, 0x304: 8,
           0x305: 9, 0x306: 4, 0x307: 5, 0x8003: 12, 0x8004: 13}


def pipeline(pack, at):
    depth, write, compare, blend = struct.unpack_from('<BBHB', pack, at+0x134)
    source, dest, op = struct.unpack_from('<HHH', pack, at+0x13c)
    return (depth, write, compare-0x200 if depth else 7, blend,
            FACTORS[source] if blend else 1, FACTORS[dest] if blend else 0,
            {0x8006: 0, 0x800b: 2}[op] if blend else 0, int(pack[at+4] == 1))


def ui_programs(initial):
    """Compile embedded UI draw descriptors, including writable initial data.

    These records use inline stages instead of indices into CMB tables.
    Key the active stages by value so that copied descriptors work too.
    """
    records = {}

    def compiled(active):
        stages = list(STAGE.iter_unpack(active))
        # The last halfword in each 40-byte stage is padding. When the
        # game fills a writable descriptor it can still contain unrelated
        # values (including part of the old floating-point state).
        fields = b''.join(STAGE.pack(*stage)[:38] for stage in stages)
        key = fingerprint(fields)
        check(records.setdefault(key, fields) == fields, 'UI material fingerprint collision')
        return key, formula(stages)

    for at in range(0x4cf0e4-0x100000, 0x535e9c-0x100000+1, 4):
        count = word(initial, at+36)
        if not 1 <= count <= 6 or word(initial, at+24) not in (0, 2):
            continue
        if word(initial, at+28) > 0x1ff or max(half(initial, at+32), half(initial, at+34)) > 3:
            continue
        active = initial[at+40:at+40+count*STAGE.size]
        stages = list(STAGE.iter_unpack(active))
        if stages[0][4:6] != (0x8579, 0x8579):
            continue
        yield compiled(active)

    # The text renderer also builds an inline record by copying from
    # standalone stage arrays. These have no preceding descriptor header.
    for address, count in ((0x4fa528, 3), (0x4fa5a0, 3), (0x4fa618, 1)):
        at = address-0x100000
        yield compiled(initial[at:at+count*STAGE.size])

    # The alpha-only glyph variant of the base modulate stage substitutes
    # texture alpha for the second RGB operand without changing alpha math.
    glyph = list(STAGE.unpack_from(initial, 0x4cf224-0x100000))
    check(glyph[:2] == [0x2100, 0x2100] and glyph[7] == 0x84c0 and glyph[10] == 0x300,
          'unexpected UI glyph material')
    glyph[10] = 0x302
    yield compiled(STAGE.pack(*glyph))


def add_render_shaders(folder, shaders, root=PORT.parents[1], *, cmb10=False):
    """Bake the depth-only pose shader and native grass variants."""
    caster = folder / 'caster.vert'
    vertex = (PORT / 'render/ui.vert').read_text()
    caster.write_text(vertex.replace('#version 450', '#version 450\n#define SARIA_CASTER'))
    shaders['port/caster.vert'] = caster
    shared = (root / 'src/oot3d/grass_blade_vk_shader.h').read_text()
    for stage, suffix in [('Vertex', 'vert'), ('Fragment', 'frag')]:
        source = shared.split('auto ' + stage + 'Shader = R"(')[1].split(')";')[0]
        meadow = folder / ('meadow.' + suffix)
        defines = '#define SARIA_PORT'
        # Keep the native Saria ribbon geometry all the way to the lens.
        # The MM fragment variant accepts terrain tint separately from fog.
        if cmb10 and stage == 'Fragment':
            defines += '\n#define MM3D_RENDERER'
        meadow.write_text(source.replace('#version 450', '#version 450\n' + defines))
        shaders['port/' + meadow.name] = meadow


def generate(folder, shaders, archive=None, *, models=entries, interfaces=ui_programs, cmb10=False):
    programs, states, curves, directory, copied = {}, {}, {}, [], {}
    with (archive or folder / 'assets.pack').open('rb') as stream:
        with mmap.mmap(stream.fileno(), 0, access=mmap.ACCESS_READ) as pack:
            for offset, code, state, lighting, key in models(pack, curves):
                program = programs.setdefault(code, len(programs)+1)
                mode = states.setdefault(state, len(states))
                directory.append((offset, program, mode, lighting))
                copied.setdefault(key, set()).add((program, mode, lighting))
    # The draw environment can reverse winding or put an opaque object
    # through the translucent pass. Compile those state changes alongside
    # the original combinations, before the Android surface is created.
    # The same source material can be submitted with any of these
    # overrides. Record the complete set before assigning shader modules.
    routes = []
    for state in tuple(states):
        destinations = {states[state]}
        depth, write, compare, blend, src, dst, op, cull = state
        for side in ((1, 2) if cull else (0,)):
            destinations.add(states.setdefault((*state[:-1], side), len(states)))
            for mask in ((0, 1) if depth else (write,)):
                factors = (src, dst, op) if blend else (6, 7, 0)
                override = (depth, mask, compare, 1, *factors, side)
                destinations.add(states.setdefault(override, len(states)))
        routes.append(destinations)
    check(directory and len(states) <= 255, 'missing or oversized material directory')
    with (folder / 'material_index.inc').open('w') as out:
        for at, program, mode, lighting in sorted(directory):
            out.write(f'{{{at}u,{program},{mode},{lighting}}},\n')
    # A LUT number is local to its model. Keep the offset-based binding
    # authoritative if two models disagree about a distribution curve.
    unique = {key: next(iter(v)) for key, v in copied.items() if len(v) == 1}
    with (folder / 'material_keys.inc').open('w') as out:
        for key, (program, mode, lighting) in sorted(unique.items()):
            out.write(f'{{{key}ull,{{0,{program},{mode},{lighting}}}}},\n')
    with (folder / 'material_states.inc').open('w') as out:
        for state in states:
            out.write('{' + ','.join(map(str, state)) + '},\n')
    ui, ui_count = {}, 0
    for key, code in interfaces((folder / 'initial.bin').read_bytes()):
        ui_count += 1
        ui[key] = (programs.setdefault(code, len(programs)+1), int('t1.' in code))
    check(ui and len(programs) < 65536, 'invalid UI material directory')
    with (folder / 'ui_materials.inc').open('w') as out:
        for key, (program, second) in sorted(ui.items()):
            out.write(f'{{{key}ull,{program},{second}}},\n')
    # Compile a small UI shader and one scene module per distinct set of
    # reachable formulas. Global program numbers stay stable across passes.
    src = (PORT / 'render/ui.frag').read_text()
    marker = '// Compiled material functions'
    check(src.count(marker) == 1, 'missing material entry point')
    check(src.count('// Compiled distribution curves') == 1, 'missing lighting entry point')
    src = src.replace('// Compiled distribution curves', distribution_shader({} if cmb10 else curves))
    if cmb10:
        src = src.replace('#version 450', '#version 450\n#define TERMINA_CMB10', 1)
    by_id = {key: code for code, key in programs.items()}

    def module(name, active, define):
        cases = [f'case {key}u:\n{by_id[key]}\nreturn prev;' for key in sorted(active)]
        path = folder / name
        source = src.replace('#version 450', f'#version 450\n#define {define} 1', 1)
        path.write_text(source.replace(marker, '\n'.join(cases)))
        shaders['port/' + name] = path
        return 'port/' + name

    # Bake the common one-texture formulas separately. Generate the selector
    # from this pack so a different program numbering cannot select bad code.
    common = Counter(program for _, program, _, _ in directory
                     if not any(token in by_id[program] for token in
                                ('t1.', 't2.', 'diffuse.', 'specular.')))
    simple = {program for program, _ in common.most_common(16)}
    with (folder / 'simple_materials.inc').open('w') as out:
        for program in range(len(programs) + 1):
            out.write('1,' if program in simple else '0,')
        out.write('\n')
    module('simple.frag', simple, 'SARIA_SIMPLE')
    ui_ids = {program for program, _ in ui.values()}
    module('ui-materials.frag', ui_ids, 'SARIA_UI_ONLY')
    reachable = [set() for _ in states]
    for _, program, mode, _ in directory:
        for destination in routes[mode]:
            reachable[destination].add(program)
    if cmb10:
        # A CMB10 pipeline can see hundreds of different combiners. Bound
        # driver compilation cost per variant without altering formulas or
        # the public numbering of the original state and override routes.
        batch = 16
        groups = []
        extra = []
        for i, active in enumerate(reachable):
            codes = sorted(active)
            groups.append((codes[batch-1],len(states)+len(extra)) if len(codes)>batch else (65535,0))
            reachable[i] = set(codes[:batch])
            for pos in range(batch,len(codes),batch):
                extra.append((i,set(codes[pos:pos+batch]),pos+batch < len(codes)))
        with (folder / 'material_states.inc').open('a') as out:
            original = list(states)
            for i, part, more in extra:
                out.write('{' + ','.join(map(str, original[i])) + '},\n')
                groups.append((max(part),len(groups)+1) if more else (65535,0))
                reachable.append(part)
        with (folder / 'material_routes.inc').open('w') as out:
            for limit, slot in groups:
                out.write(f'{{{limit},{slot}}},\n')
    modules = {}
    with (folder / 'material_shaders.inc').open('w') as out:
        for active in reachable:
            key = frozenset(active)
            check(key, 'pipeline has no assigned materials')
            if key not in modules:
                name = f'material-{len(modules)}.frag'
                modules[key] = module(name, key, 'SARIA_SCENE_ONLY')
            out.write(f'"{modules[key]}",\n')
    return dict(materials=len(directory), copied_keys=len(unique), owner_required=len(copied)-len(unique),
                ui_materials=ui_count, ui_keys=len(ui), ui_functions=len(ui_ids),
                functions=len(programs), pipelines=len(states), lighting_curves=len(curves),
                normal_maps=sum(bool(entry[3] & 0x180) for entry in directory),
                scene_modules=len(modules), largest_module=max(map(len, modules)),
                scene_function_uses=sum(map(len, reachable)))
