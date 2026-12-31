# SPDX-License-Identifier: GPL-2.0-or-later
"""Build the offline importer from renderer resources and official Android Python."""
from pathlib import Path
import argparse

import zipfile
import os
import shutil
import re
import struct
import tempfile
from link import PORT, HERE, ROOT, activity, link, run, check


def rebuild_renderer(inputs, output):
    """Recompile the tables and the programs that consume their local IDs together."""
    from link import bake, compile_materials, add_render_shaders
    from preparation import renderer
    output.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory(dir=output.parent) as work:
        folder = Path(work)
        shutil.copyfile(inputs / 'initial.bin', folder / 'initial.bin')
        shaders = {}
        compile_materials(folder, shaders, inputs / 'assets.pack')
        add_render_shaders(folder, shaders)
        bake(folder, extra=PORT / 'render', translated=shaders)
        renderer(folder, output)
    check_ui_programs(output)


def check_ui_programs(render):
    # A stale table can select an unrelated combiner or silently fall
    # through to the default material. Check the actual SPIR-V switch.
    index = (render / 'shaders.inc').read_text()
    match = re.search(r'\{"port/ui-materials.frag",\s*(\d+),\s*(\d+)\}', index)
    check(match, 'missing UI material shader')
    start, size = map(int, match.groups())
    data = (render / 'shaders.bin').read_bytes()
    words = struct.unpack_from(f'<{size//4}I', data, start*4)
    check(words[0] == 0x07230203, 'invalid UI shader header')
    expected = {int(x) for x in re.findall(r'ull,\s*(\d+),', (render / 'ui_materials.inc').read_text())}
    pos = 5
    while pos < len(words):
        length, opcode = divmod(words[pos], 65536)
        check(length and pos+length <= len(words), 'malformed UI shader instruction')
        if opcode == 251 and expected and set(words[pos+3:pos+length:2]) == expected:
            return
        pos += length
    check(False, 'UI shader and material table disagree. Rebuild them from the same assets.')


def native(render, prefix, out):
    check_ui_programs(render)
    out.mkdir(parents=True, exist_ok=True)
    from preparation import renderer
    renderer(render, out)
    import sys
    sys.path.insert(0,str(PORT.parents[2]/'tools/renderer'))
    from profile_build import build
    build('oot',out,out,out/'common')
    tools = Path(os.environ['ANDROID_NDK_HOME']) / 'toolchains/llvm/prebuilt/linux-x86_64/bin'
    run(out, tools / 'aarch64-linux-android28-clang++', '-O3', '-ffp-contract=off', '-std=c++20',
        '-static-libstdc++', '-Wl,-z,max-page-size=16384', '-shared', '-fPIC',
        PORT / 'host/textures.cpp', PORT / 'host/geometry.cpp', '-o', 'libconvert.so')
    link(out, prefix)


def modules(out, prefix):
    root = prefix / 'lib/python3.14'
    # Stored entries let CPython boot from the zip before zlib is imported.
    with zipfile.ZipFile(out / 'python314.zip', 'w', zipfile.ZIP_STORED) as archive:
        folders = {'encodings', 'collections', 'concurrent', 'ctypes', 'importlib',
                   'json', 'logging', 'string', 'pathlib', 're', 'urllib', 'zipfile', '_pyrepl'}
        for file in sorted(root.rglob('*.py')):
            name = file.relative_to(root)
            if (len(name.parts) == 1 or name.parts[0] in folders) and 'test' not in name.parts:
                archive.write(file, str(name))
        archive.write(root / 'LICENSE.txt', 'LICENSE.txt')
        from archive import add
        add(archive,'oot')
        for file in [HERE / 'assets.py', HERE.parent / 'cartridge.py', PORT / 'local/import_game.py',
                     PORT / 'local/bootstrap.py', *[PORT / (name+'.py') for name in
                     ('preparation','textures','geometry','sequences','sound')]]:
            archive.write(file, file.name)


def package(out, prefix, dest, store, alias, version_code=1000000169, version_name='Alpha 0.1.2'):
    tools = Path(os.environ['ANDROID_BUILD_TOOLS'])
    files = activity(out)
    modules(out, prefix)
    run(out, tools / 'aapt2', 'link', '-I', os.environ['ANDROID_JAR'], '--manifest', 'AndroidManifest.xml',
        '--version-code', str(version_code), '--version-name', version_name, '-o', 'base.apk', 'resources.zip')
    runtime = prefix / 'lib'
    from archive import compiler
    libs = [compiler(), out / 'libsaria_port.so', out / 'libconvert.so', runtime / 'libpython3.14.so']
    with zipfile.ZipFile(out / 'base.apk', 'a', zipfile.ZIP_DEFLATED) as apk:
        for name in files:
            if name.startswith('assets/') or name == 'classes.dex':
                apk.write(out / name, name)
        apk.write(PORT.parents[1] / 'license.txt', 'assets/licenses/SariaUI.txt')
        apk.write(PORT.parents[2] / 'CREDITS-Alpha.txt', 'assets/licenses/Credits.txt')
        for notice in ("Runtime.txt","Compiler.txt"):
            apk.write(PORT.parents[2]/"notices"/notice,"assets/licenses/"+notice)
        apk.write(out / 'python314.zip', 'assets/python314.zip')
        for lib in libs:
            apk.write(lib, 'lib/arm64-v8a/'+lib.name)
        from local.bootstrap import Extensions
        finder = Extensions('')
        for lib in sorted((runtime / 'python3.14/lib-dynload').glob('*.so')):
            spec = finder.find_spec(lib.name.split('.')[0], None)
            if spec:
                apk.write(lib, 'lib/arm64-v8a'+spec.origin)
        check('assets/assets.pack' not in apk.namelist(), 'unexpected game archive')
    run(out, tools / 'zipalign', '-f', '-P', '16', '4', 'base.apk', 'aligned.apk')
    run(out, tools / 'apksigner', 'sign', '--ks', store, '--ks-key-alias', alias, '--ks-pass', 'stdin',
        '--v4-signing-enabled', 'false', '--out', dest, 'aligned.apk')
    print(run(out, tools / 'apksigner', 'verify', '--verbose', '--print-certs', dest))


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    for arg in ('render', 'prefix', 'out', 'dest', 'keystore'):
        parser.add_argument(arg, type=lambda s: Path(s).resolve())
    parser.add_argument('alias')
    parser.add_argument('--rebuild-renderer', type=Path, metavar='INPUTS',
                        help='regenerate renderer from prepared assets.pack and initial.bin')
    args = parser.parse_args()
    check(not args.out.exists(), 'use a fresh work directory')
    check(not args.dest.exists() and not args.dest.is_relative_to(ROOT), 'choose a new private APK path')
    os.umask(0o077)
    if args.rebuild_renderer:
        rebuild_renderer(args.rebuild_renderer.resolve(), args.render)
    native(args.render, args.prefix, args.out)
    package(args.out, args.prefix, args.dest, args.keystore, args.alias)
