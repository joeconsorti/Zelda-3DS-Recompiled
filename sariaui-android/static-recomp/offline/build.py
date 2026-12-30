# SPDX-License-Identifier: GPL-2.0-or-later
"""Produce a local ARM64 Android shared library. No game data goes into the source tree."""
import argparse
import hashlib
import json
import os
from pathlib import Path
import re
import shutil
import struct
import subprocess
import sys
import tempfile

HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[1]
PHONE = HERE.parent / 'phone'
sys.path.insert(0, str(HERE.parent))
from cartridge import application, check, expand, romfs_extent
from initializers import TEXT_SHA


def bundle(path):
    with path.open('rb') as f:
        if f.read(8) != b'SARIA001':
            return None
        def read(n):
            data = f.read(n)
            check(len(data) == n, 'truncated compiler input')
            return data
        def word():
            return struct.unpack('<I', read(4))[0]
        compressed, size = word(), word()
        check(compressed in (0, 1) and 0 < size <= 4567040, 'invalid executable size')
        data = read(size)
        if compressed:
            data = expand(data, 4567040)
        count = word()
        check(count <= 65536 and path.stat().st_size <= 32*1024*1024, 'oversized input')
        programs = []
        for _ in range(count):
            n = word()
            check(1 <= n <= 1048576, 'invalid shader length')
            programs.append(struct.pack('<I', n) + read(n))
        check(not f.read(1), 'trailing input data')
        return data, b''.join(programs)


def read_input(path, raw):
    programs = b''
    rom = None
    if raw:
        check(0 < path.stat().st_size <= 0x900000, 'invalid test input size')
        text = data = path.read_bytes()
    else:
        packed = bundle(path)
        if packed is not None:
            data, programs = packed
        else:
            title, base, length, data = application(path)
            check((title, base, length) == (0x0004000000033500, 0x100000, 3971496), 'unknown revision')
            rom = (path.resolve(), *map(str, romfs_extent(path)))
        text = data[:3971496]
        check(len(data) == 4567040
              and hashlib.sha256(text).hexdigest() == TEXT_SHA
              and hashlib.sha256(data).hexdigest() ==
              'ef210566e1d9d16879a746dfb063fcbad232f0171d860de906531ecc526cc020',
              'unrecognized executable')
    check(len(text) % 4 == 0, 'expected whole A32 words')
    return text, data, programs, rom


def run(folder, *args):
    return subprocess.run(args, cwd=folder, check=True, stdout=subprocess.PIPE, text=True).stdout


def vertices(folder, programs, rom):
    src = ROOT / 'src'
    folder.mkdir()
    (folder / 'programs.bin').write_bytes(programs)
    run(folder, os.getenv('HOST_CXX', 'c++'), '-std=c++20', '-O1', '-DFMT_HEADER_ONLY',
        '-DSARIA_OFFLINE_COMPILER', '-I', ROOT / 'externals/fmt/include',
        '-I', ROOT / 'externals/nihstro/include', '-I', src, HERE / 'vertex.cpp',
        src / 'video_core/shader/generator/glsl_shader_decompiler.cpp', '-o', 'translate')
    with (folder / 'shader-scan.log').open('w') as log:
        result = subprocess.run([folder / 'translate', 'programs.bin', *(rom or ())],
                                cwd=folder, stdout=subprocess.PIPE, stderr=log, text=True)
    if result.returncode:
        errors = (folder / 'shader-scan.log').read_text().splitlines()
        raise ValueError('Vertex scan failed\n' + '\n'.join(
            [line for line in errors if not line.startswith('asset record ')][-12:]))
    paths = sorted(folder.glob('*.comp'))
    check(int(result.stdout) == len(paths), 'incorrect vertex count')
    modules = {'vertex/' + p.name: p for p in paths}
    modules.update({'draw/' + p.with_suffix('.vert').name: p.with_suffix('.vert') for p in paths})
    return modules


def bake(folder, extra=None, translated=None):
    tools = ROOT / 'tools/oot3d'
    video = ROOT / 'src/video_core'
    host = video / 'host_shaders'
    modules = {}
    for name, inputs in (
        ('grass', [ROOT / 'src/oot3d/grass_blade_vk_shader.h']),
        ('scene', [video / 'renderer_vulkan/vk_scene_effects.cpp', host]),
        ('vulkan', [host]),
    ):
        # Reuse the release renderer's shader sources and variant selection.
        header = folder / (name + '.h')
        run(folder, sys.executable, tools / f'bake_{name}_shaders.py',
            'glslangValidator', *inputs, header)
        src = header.read_text()
        arrays = re.findall(r'uint32_t (\w+)_optimized\[\] = \{([^}]+)\}', src)
        check(arrays and len(arrays) == src.count('inline constexpr Module '),
              f'unexpected {name} header format')
        for key, words in arrays:
            modules[f'{name}/{key}'] = b''.join(
                struct.pack('<I', int(v, 16)) for v in words.split(','))
    sources = {'startup/' + name: HERE / name for name in
               ('detile.comp', 'solid.frag', 'texture.frag')}
    sources.update(translated or {})
    if extra:
        check(extra.is_dir(), 'expected shader directory')
        for path in sorted(extra.rglob('*')):
            if path.suffix in {'.vert', '.frag', '.comp', '.geom'}:
                name = path.relative_to(extra).as_posix()
                check(re.fullmatch(r'[A-Za-z0-9_./-]+', name), 'invalid shader path')
                sources['custom/' + name] = path.resolve()
        check(any(key.startswith('custom/') for key in sources), 'no custom shader sources found')
    spv = folder / 'one.spv'
    for name, path in sources.items():
        run(folder, 'glslangValidator', '-V', '--target-env', 'vulkan1.1', '-Os', path, '-o', spv)
        modules[name] = spv.read_bytes()
        if name == 'custom/lighting.frag' and '#ifdef FOG_TRACE' in path.read_text():
            run(folder, 'glslangValidator', '-V', '--target-env', 'vulkan1.1', '-Os',
                '-DFOG_TRACE=1', path, '-o', spv)
            modules['custom/fog_trace.frag'] = spv.read_bytes()
    with (folder / 'shaders.inc').open('w') as index, (folder / 'shaders.bin').open('wb') as out:
        for name, code in sorted(modules.items()):
            spv.write_bytes(code)
            run(folder, 'spirv-val', '--target-env', 'vulkan1.1', spv)
            index.write(f'{{"{name}", {out.tell() // 4}, {len(code)}}},\n')
            out.write(code)
    return {name: hashlib.sha256(code).hexdigest() for name, code in sorted(modules.items())}


def emit(folder, text, data, *, port=False, verify_views=False):
    (folder / 'text.bin').write_bytes(text)
    (folder / 'initial.bin').write_bytes(data)
    run(folder, os.getenv('HOST_CXX', 'c++'), '-std=c++20', '-O2',
        *(['-DSARIA_PORT','-I',ROOT/'src'] if port else []), *(['-DSARIA_VERIFY_VIEWS'] if verify_views else []),
        HERE / 'emit.cpp',
        PHONE / 'compiler.cpp', '-o', 'emit')
    return json.loads(run(folder, folder / 'emit', str(len(text))))


def sources(folder, *, local=False):
    initial = 4567040 if local else (folder / 'initial.bin').stat().st_size
    entries = 992874 if local else (folder / 'entries.bin').stat().st_size // 4
    return ['-std=c++20', '-O3', '-ffp-contract=off', '-fno-exceptions', '-fno-rtti',
            '-DSARIA_GAME_RECOMP', '-I', folder,
            f'-DSARIA_INITIAL_BYTES={initial}',
            f'-DSARIA_ENTRY_COUNT={entries}',
            HERE / 'entry.cpp', HERE / 'assets.cpp', *([] if local else [HERE / 'image.S']), PHONE / 'helpers.cpp', PHONE / 'bridge.S',
            HERE / 'shaders.cpp', HERE / 'shaders.S']


def android(folder):
    ndk = os.environ.get('ANDROID_NDK_HOME')
    check(ndk, 'set ANDROID_NDK_HOME to the Linux Android NDK')
    tools = Path(ndk).resolve() / 'toolchains/llvm/prebuilt/linux-x86_64/bin'
    target = folder / 'libsaria_image.so'
    run(folder, tools / 'aarch64-linux-android28-clang++', *sources(folder), HERE / 'compute.cpp', HERE / 'graphics.cpp', '-lvulkan',
        '-fPIC', '-shared', '-fvisibility=hidden', '-fvisibility-inlines-hidden', '-nostdlib++',
        '-Wl,-z,defs,-z,relro,-z,now,-z,noexecstack,-z,max-page-size=16384',
        '-Wl,-soname,libsaria_image.so', '-lm', '-o', target)
    info = run(folder, tools / 'llvm-readelf', '-W', '-h', '-l', '-d', target)
    check('AArch64' in info and 'DYN' in info and 'TEXTREL' not in info, 'invalid Android ELF')
    for line in info.splitlines():
        if line.strip().startswith(('LOAD ', 'GNU_STACK ')):
            check('W' not in line or 'E' not in line, 'writable executable segment')
    symbols = run(folder, tools / 'llvm-nm', '-D', target)
    check(not re.search('mmap|mprotect|compile_game|dynarmic|glslang|shaderc', symbols, re.I),
          'runtime compiler or executable mapping dependency')
    for name in ('run', 'start', 'initial_size', 'initialize', 'shader_count', 'shader_name', 'shader',
                 'prepare', 'release', 'record', 'graphics', 'free_graphics', 'open_assets', 'asset'):
        check(f' T saria_{name}\n' in symbols, f'missing export saria_{name}')
    return target


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('input', type=Path)
    parser.add_argument('output', type=Path, help='new private directory outside the checkout')
    parser.add_argument('--raw', action='store_true', help='test only, flat A32 instructions at 0x100000')
    parser.add_argument('--shaders', type=Path, help='additional Vulkan GLSL directory')
    args = parser.parse_args()
    out = args.output.resolve()
    check(not out.is_relative_to(ROOT) and not out.exists(), 'choose a new directory outside the repo')
    text, data, programs, rom = read_input(args.input, args.raw)
    with tempfile.TemporaryDirectory() as tmp:
        folder = Path(tmp)
        report = emit(folder, text, data)
        report['input'] = 'raw-test' if args.raw else 'us-rev1'
        report['text_sha256'] = hashlib.sha256(text).hexdigest()
        translated = vertices(folder / 'vertex', programs, rom) if programs or rom else {}
        report['vertex_entries'] = sum(k.startswith('vertex/') for k in translated)
        report['shaders'] = bake(folder, args.shaders, translated)
        target = android(folder)
        report['library_sha256'] = hashlib.sha256(target.read_bytes()).hexdigest()
        out.mkdir(mode=0o700, parents=True)
        shutil.copyfile(target, out / target.name)
        (out / 'manifest.json').write_text(json.dumps(report, indent=2) + '\n')
        print(f"Built {target.name} with {len(report['shaders'])} SPIR-V modules in {out}")


if __name__ == '__main__':
    main()
