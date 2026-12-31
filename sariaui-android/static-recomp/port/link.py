# SPDX-License-Identifier: GPL-2.0-or-later
"""Build private ARM64 target objects and asset pack. Does not sign or release an app."""
import argparse
import os
import shutil
from pathlib import Path
import re
import sys
import tempfile

PORT = Path(__file__).resolve().parent
sys.path.insert(0, str(PORT.parent / "offline"))
from build import HERE, ROOT, bake, check, emit, read_input, run, sources, vertices
from materials import generate as compile_materials, add_render_shaders
from preparation import digest, identity, prepare, publish


from layout import layouts


def link(folder, python=None):
    layouts(folder)
    tools = Path(os.environ['ANDROID_NDK_HOME']).resolve() / 'toolchains/llvm/prebuilt/linux-x86_64/bin'
    target = folder / 'libsaria_port.so'
    inputs = sources(folder, local=bool(python))
    if python:
        renderer=PORT.parents[2]/'tools/renderer'
        inputs=['-DZELDA_LOCAL_RENDERER','-I',folder/'common','-I',renderer,*inputs,renderer/'runtime.cpp']
        inputs += ['-DSARIA_LOCAL_IMPORT', '-DSARIA_PORT', '-I', python / 'include/python3.14',
                   PORT / 'local/android.cpp', HERE.parent / 'phone/compiler.cpp',
                   '-L', python / 'lib', '-lpython3.14']
    run(folder, tools / 'aarch64-linux-android28-clang++', *inputs, '-I', ROOT / 'src', '-fexceptions',
        # Leave headroom for nested calls on the native Android game thread.
        # In particular, artwork decoders must not put full atlases on its stack.
        '-Wframe-larger-than=196608', '-Werror=frame-larger-than',
        '-DANDROID', '-DSARIA_EMERGENCY_JIT', PORT / 'emergency.cpp', PORT / 'plus_assets.cpp', ROOT / 'src/oot3d/hd_rupee_font.cpp',
        ROOT / 'src/oot3d/hd_font_artwork.cpp', ROOT / 'src/oot3d/hd_system_font.cpp',
        HERE / 'compute.cpp', HERE / 'graphics.cpp', PORT / 'platform.cpp', PORT / 'frame.cpp', PORT / 'files.cpp',
        PORT / 'audio.cpp', PORT / 'sources.cpp', PORT / 'saves.cpp', PORT / 'android/session.cpp', PORT / 'render/device.cpp', PORT / 'render/effects.cpp',
        '-shared', '-fPIC', '-static-libstdc++', '-fvisibility=hidden', '-fvisibility-inlines-hidden',
        '-lvulkan', '-landroid', '-llog', '-laaudio', '-lm',
        '-Wl,-z,defs,-z,relro,-z,now,-z,noexecstack,-z,max-page-size=16384',
        '-Wl,-soname,libsaria_port.so', '-o', target)
    elf = run(folder, tools / 'llvm-readelf', '-W', '-h', '-l', '-d', target)
    check('AArch64' in elf and 'DYN' in elf and 'TEXTREL' not in elf, 'invalid ARM64 ELF')
    for line in elf.splitlines():
        if line.strip().startswith(('LOAD ', 'GNU_STACK ')):
            check('W' not in line or 'E' not in line, 'writable executable segment')
        if line.strip().startswith('LOAD '):
            check(int(line.split()[-1], 16) >= 16384, 'incorrect page alignment')
    libs = sorted(re.findall(r'Shared library: \[(.*?)\]', elf))
    check({'libaaudio.so', 'libandroid.so', 'libvulkan.so'} <= set(libs), 'missing Android library')
    symbols = run(folder, tools / 'llvm-nm', target)
    check(not re.search(r'dynarmic|citra|glslang|shaderc', symbols, re.I),
          'unexpected compiler or emulator symbol')
    check(('compile_game' in symbols) == bool(python), 'incorrect compiler configuration')
    check('mprotect' in symbols and 'Emergency' in symbols, 'missing emergency CPU path')
    exports = run(folder, tools / 'llvm-nm', '-D', target)
    for method in ('start', 'surface', 'active', 'input', 'trim', 'outputLevel', 'trace', 'statistics', 'configure', 'orbit', 'shortcuts', 'tune', 'equipment', 'touchSlots', 'menuHit', 'countGlyphs', 'moveChart', 'setHyrule', 'atlas', 'stop'):
        check(f' T Java_org_saria_port_GameActivity_{method}\n' in exports, f'missing JNI method {method}')
    for name in ('create', 'resume', 'input', 'destroy'):
        check(f' T saria_{name}\n' in exports, f'missing export saria_{name}')
    return target, libs


def activity(folder):
    jar = Path(os.environ['ANDROID_JAR']).resolve()
    tools = Path(os.environ['ANDROID_BUILD_TOOLS']).resolve()
    classes = folder / 'classes'
    classes.mkdir()
    run(folder, 'java', '-m', 'jdk.compiler/com.sun.tools.javac.Main', '-source', '11', '-target', '11',
        '-Xlint:-options', '-classpath', jar, '-d', classes, *sorted((PORT / 'android').glob('*.java')),
        *sorted((PORT.parents[2] / 'tools/updates').glob('*.java')),
        ROOT / 'src/android/app/src/main/java/org/citra/citra_emu/overlay/SariaTouchArt.java')
    run(folder, tools / 'd8', '--release', '--min-api', '28', '--lib', jar, '--output', folder,
        *sorted(classes.rglob('*.class')))
    shutil.copyfile(PORT / 'android/AndroidManifest.xml', folder / 'AndroidManifest.xml')
    run(folder, tools / 'aapt2', 'compile', '--dir', PORT / 'android/res', '-o', folder / 'resources.zip')
    # Explicit artwork allowlist for the touch controls, launcher and pause map.
    target = folder / 'assets'
    target.mkdir(exist_ok=True)
    res = ROOT / 'src/android/app/src/main/res/drawable-xxxhdpi'
    buttons = ['button_' + key for key in ('start','select')]
    buttons.append('stick_main')
    files = [res / (key + state + '.png') for key in buttons for state in ('', '_pressed')]
    files += [res / (key + '.png') for key in ('stick_main_range','stick_c_range','stick_c_pressed')]
    files.extend([PORT / 'android/grove.webp', PORT / 'android/hyrule.jpg'])
    for file in files:
        shutil.copyfile(file, target / file.name)
    names = ['classes.dex', 'AndroidManifest.xml', 'resources.zip', *['assets/'+file.name for file in files]]
    return {name: digest(folder / name) for name in names}


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('input', type=Path)
    parser.add_argument('output', type=Path)
    parser.add_argument('--link-only', action='store_true', help='allow code-only compiler input')
    parser.add_argument('--reuse', type=Path, help='previous private preparation directory')
    args = parser.parse_args()
    out = args.output.resolve()
    check(not out.exists() and not out.is_relative_to(ROOT), 'choose a new private output outside the repo')
    text, data, programs, rom = read_input(args.input, False)
    check(rom or args.link_only, 'asset integration requires the complete CCI')
    inputs = identity(rom, data) if rom else None
    os.umask(0o077)
    # Keep build and publication on one filesystem so the final pack
    # can be renamed into the stage even on space-limited hosts.
    out.parent.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory(dir=out.parent) as tmp:
        folder = Path(tmp)
        report = emit(folder, text, data, port=True)
        shaders = vertices(folder / 'vertex', programs, rom)
        check(shaders, 'missing game shaders')
        report['input'] = inputs
        report['assets'] = prepare(folder, rom, inputs, args.reuse) if rom and not args.link_only else None
        if report['assets']:
            report['materials'] = compile_materials(folder, shaders)
        add_render_shaders(folder, shaders)
        report['shaders'] = bake(folder, extra=PORT / 'render', translated=shaders)
        library, report['dependencies'] = link(folder)
        report['library_sha256'] = digest(library)
        if not args.link_only:
            report['activity'] = activity(folder)
        publish(out, library, report)
        print('Linked', library.name, 'with', len(report['shaders']), 'shaders.', report['assets'] or 'Code-only build.')


if __name__ == '__main__':
    main()
