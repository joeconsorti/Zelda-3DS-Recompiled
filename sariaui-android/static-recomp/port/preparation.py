# SPDX-License-Identifier: GPL-2.0-or-later
"""Verify the logical US Rev 1 inputs and publish reusable private assets."""
import hashlib
import json
import os
from pathlib import Path
import re
import shutil
import tempfile

from cartridge import check, word

# Measured on the US Rev 1 input. These match Ocarina ReTuned's
# resources/native-inputs.json. Trailing cartridge padding is irrelevant.
EXHEADER = 'dbe5fa0174d73bffb75d7cf0fbaa05d3e0ee080df0e257afc58b6c45ae5de3d0'
ROMFS = 'dd6def65af151d40fcbba7202c36bbdd8ed5b5b431373dc6a8c89bfd708af690'
PORT = Path(__file__).resolve().parent


def digest(file):
    with file.open('rb') as f:
        return hashlib.file_digest(f, 'sha256').hexdigest()


def section(stream, offset, size):
    h = hashlib.sha256()
    stream.seek(offset)
    while size:
        chunk = stream.read(min(size, 1024**2))
        check(chunk, 'truncated cartridge section')
        h.update(chunk)
        size -= len(chunk)
    return h.hexdigest()


def identity(rom, data):
    # read_input already verified program ID, executable layout and SHA-256.
    source, start, size = rom
    with source.open('rb') as f:
        partition = 512*word(f.read(512), 288)
        f.seek(partition)
        header = f.read(512)
        base = partition + 512*word(header, 432)
        length = 512*word(header, 436)
        check(length == 473526272 and base <= int(start) and
              int(start)+int(size) <= base+length, 'unsupported US RomFS extent')
        check(section(f, partition+512, 2048) == EXHEADER, 'unrecognized US extended header')
        check(section(f, base, length) == ROMFS, 'unrecognized US RomFS')
    return dict(program_id='0004000000033500', code=hashlib.sha256(data).hexdigest(),
                exheader=EXHEADER, romfs=ROMFS)


def recipe():
    h = hashlib.sha256()
    for name in ('preparation.py', 'sound.py', 'sequences.py', 'textures.py', 'textures.hpp', 'pixels.hpp', 'host/textures.cpp',
                 'frame.hpp', 'geometry.py', 'host/geometry.cpp',
                 '../offline/assets.py', '../cartridge.py'):
        h.update(bytes.fromhex(digest(PORT / name)))
    return h.hexdigest()


def prepare(folder, rom, inputs, reuse):
    from assets import pack
    from textures import Converter
    target = folder / 'assets.pack'
    version = recipe()
    if reuse:
        manifest = json.loads((reuse / 'manifest.json').read_text())
        old = manifest.get('assets')
        if old and manifest.get('input') == inputs and old.get('recipe') == version:
            shutil.copyfile(reuse / 'assets.pack', target)
            check(digest(target) == old['sha256'], 'damaged prepared asset pack')
            print('Reused verified asset pack')
            return old
    source, start, size = rom
    convert = Converter(folder)
    with source.open('rb') as src, target.open('wb') as dst:
        count, expanded = pack(src, int(start), int(size), dst, convert=convert)
    return dict(files=count, converted=expanded, texture_entries=convert.count,
                primitives=convert.primitives, vertices=convert.vertices, indices=convert.indices,
                models=convert.models, model_textures=convert.model_textures,
                unique_textures=len(convert.names), mip_levels=convert.levels,
                mip_chains=len(convert.mips), waves=convert.waves, cues=convert.cues,
                variants=convert.variants, silent_cues=convert.rests,
                cues_with_rejected_keys=convert.rejected, sha256=digest(target), recipe=version)


def renderer(render, out):
    for name in ('material_index', 'material_keys', 'material_states', 'material_shaders',
                 'simple_materials', 'ui_materials'):
        shutil.copyfile(render / (name+'.inc'), out / (name+'.inc'))
    # Only generated Vulkan renderer stages. No translated game programs.
    blob = (render / 'shaders.bin').read_bytes()
    with (out / 'shaders.bin').open('wb') as binary, (out / 'shaders.inc').open('w') as index:
        for name, start, count in re.findall(r'\{"([^"]+)", (\d+), (\d+)\},', (render / 'shaders.inc').read_text()):
            if name.startswith(('port/', 'custom/', 'scene/')):
                offset = int(start)*4
                index.write(f'{{"{name}", {binary.tell()//4}, {count}}},\n')
                binary.write(blob[offset:offset+int(count)])
    return {p.name: digest(p) for p in out.iterdir() if p.suffix in (".bin", ".inc")}


def publish(out, library, report):
    out.parent.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory(dir=out.parent) as tmp:
        stage = Path(tmp) / 'prepared'
        stage.mkdir(mode=0o700)
        shutil.copyfile(library, stage / library.name)
        for name in report.get('activity', {}):
            (stage / name).parent.mkdir(exist_ok=True)
            shutil.copyfile(library.parent / name, stage / name)
        if report['assets']:
            (stage / 'renderer').mkdir()
            report['renderer'] = renderer(library.parent, stage / 'renderer')
            # This file belongs to the private build directory. Reuse
            # already made and verified its own copy. Move that temporary
            # copy into the stage without duplicating the entire pack.
            shutil.move(library.parent / 'assets.pack', stage / 'assets.pack')
        (stage / 'manifest.json').write_text(json.dumps(report, indent=2) + '\n')
        os.rename(stage, out)
