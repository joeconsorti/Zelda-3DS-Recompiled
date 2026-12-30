# SPDX-License-Identifier: GPL-2.0-or-later
"""Run compiled ARM64 startup to known file boundaries using a private Rev 1 code bundle."""
import argparse
import hashlib
import json
import os
from pathlib import Path
import re
import shlex
import struct
import subprocess
import sys
import tempfile

PORT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(PORT.parent / 'offline'))
from build import HERE, PHONE, bake, check, emit, read_input
from sound_test import fixture
sys.path.insert(0, str(PORT))
from layout import layouts
from materials import generate as compile_materials, add_render_shaders


def archive(path, files):
    pos = 16 + 24 * len(files)
    offset = 16384
    with path.open('wb') as stream:
        stream.write(struct.pack('<8sII', b'SARPCK01', len(files), offset))
        for name, data in sorted(files.items()):
            stream.write(struct.pack('<IIQQ', pos, len(name), offset, len(data)))
            cursor = stream.tell()
            stream.seek(offset)
            stream.write(data)
            stream.seek(cursor)
            offset = (offset + len(data) + 15) & ~15
            pos += len(name)
        stream.writelines(sorted(files))
        stream.truncate(offset)


def integration(folder, output, runner, roundtrip, forest, explore, resave, resume_slot, materials, faults):
    """Execute the compiled image, mix audio and replay captured frames through Vulkan."""
    assets = output.resolve() / 'assets.pack'
    manifest = json.loads((output / 'manifest.json').read_text())
    with assets.open('rb') as stream:
        check(hashlib.file_digest(stream, 'sha256').hexdigest() == manifest['assets']['sha256'],
              'prepared pack failed verification')

    def check_services(log):
        counts = re.search(r'Native calls (\d+), compiled entries (\d+), unbound kernel calls (\d+), tick reads (\d+)', log)
        check(counts and int(counts[1]) > int(counts[2]) > 0 and int(counts[3]) == 0 and int(counts[4]) > 0,
              'unexpected system call or missing native import coverage')
        check(re.search(r'Direct uniform uploads [1-9]\d*', log), 'compiled uniform path was not used')
        # Positive upload waits used to occur thousands of times. This
        # counter excludes the independent frame pacing clock.
        check(re.search(r'sleeps \d+ \(0 ns\)', log), 'unexpected timed sleep during replay')

    def check_geometry(log):
        counts = re.search(r'Geometry bytes scene (\d+), cache writes (\d+), transient (\d+)', log)
        check(counts and 0 < int(counts[2]) < int(counts[1]) and int(counts[3]) > 0,
              'scene geometry was not reused')
        images = re.search(r'UI images (\d+) hits (\d+) misses', log)
        check(images and int(images[1]) > 0 and int(images[2]) > 0, 'no UI image reuse')
        atlas = re.search(r'UI atlas bytes referenced (\d+), uploaded (\d+)', log)
        check(atlas and 0 < int(atlas[2]) < int(atlas[1]), 'no UI atlas reuse')
        coverage = re.search(r'Prepared geometry (\d+)/(\d+)', log)
        if manifest['assets'].get('primitives'):
            check(coverage and int(coverage[1]) > 0 and coverage[1] == coverage[2],
                  'incomplete prepared geometry coverage')

    subprocess.run([*runner, './startup', assets, '--verify-banks'], cwd=folder, check=True, timeout=60)
    saves = folder / 'saves'
    saves.mkdir()
    env = dict(os.environ, SARIA_FRAMES='160', SARIA_ROUTE='menu', SARIA_CAPTURE='frame',
               SARIA_CHECK_MUSIC='1')
    result = subprocess.run([*runner, './startup', assets, saves], cwd=folder, env=env,
                            capture_output=True, text=True, timeout=180)
    check(result.returncode == 0 and re.search(
        r'Presented 160 frames [1-9]\d* draws, [1-9]\d* cues started 0 unavailable, [1-9]\d* audible frames',
        result.stdout), result.stdout + result.stderr)
    check('Sound sources started ' in result.stdout and
          re.search(r'Sound sources started [1-9]\d*, refreshed [1-9]\d*, released [1-9]\d*', result.stdout),
          'no live source activity in title scene')
    check_services(result.stdout)
    check_geometry(result.stdout)
    print(result.stdout.strip())
    env.pop('SARIA_CHECK_MUSIC')
    slot = saves / 'save00.bin'
    if resume_slot:
        updated = resume_slot.read_bytes()
        check(len(updated) == 5340, 'expected a complete forest test slot')
        slot.write_bytes(updated)
    if roundtrip:
        # Keep all saves inside this new test directory.
        env.update(SARIA_ROUTE='new', SARIA_FRAMES='330')
        env.pop('SARIA_CAPTURE')
        subprocess.run([*runner, './startup', assets, saves], cwd=folder, env=env,
                       check=True, timeout=300)
        check(slot.stat().st_size == 5340, 'new game failed to create the first slot')
        prior = slot.read_bytes()
        env.update(SARIA_ROUTE='menu', SARIA_FRAMES='160', SARIA_CAPTURE='reload')
        subprocess.run([*runner, './startup', assets, saves], cwd=folder, env=env,
                       check=True, timeout=180)
        check(slot.read_bytes() == prior, 'unexpected save change after relaunch')
        check((folder / 'frame135').read_bytes() != (folder / 'reload135').read_bytes(),
              'unchanged file menu after creating save')
    if forest:
        route, frames = 'forest', '5842'
        if resave:
            route, frames = 'resave', '6331'
        elif explore:
            route, frames = 'explore', '6951'
        env.update(SARIA_ROUTE=route, SARIA_FRAMES=frames, SARIA_CAPTURE='forest')
        run = subprocess.run([*runner, './startup', assets, saves], cwd=folder, env=env,
                             stdout=subprocess.PIPE, text=True, timeout=1500)
        print(run.stdout.strip())
        check(run.returncode == 0 and re.search(
            rf'Presented {frames} frames [1-9]\d* draws, [1-9]\d* cues started 0 unavailable, [1-9]\d* audible frames',
            run.stdout), 'forest route failed or requested unavailable audio')
        check_services(run.stdout)
        check_geometry(run.stdout)
        sources = re.search(r'Sound sources started (\d+), refreshed (\d+), released (\d+)', run.stdout)
        check(sources and int(sources[1]) > 32 and int(sources[2]) > 1000 and int(sources[3]) > 32,
              'forest sound players were not being recycled')
        check('Weather channels started 3, lightning triggers 6' in run.stdout,
              'forest weather events changed')
        if resave:
            updated = slot.read_bytes()
            check(len(updated) == len(prior) and updated != prior, 'save prompt did not update the slot')
            env.update(SARIA_ROUTE='menu', SARIA_FRAMES='160', SARIA_CAPTURE='persist')
            subprocess.run([*runner, './startup', assets, saves], cwd=folder, env=env,
                           check=True, timeout=180)
            check(slot.read_bytes() == updated, 'updated save changed on restart')
        if explore:
            check(int(sources[1]) > 150 and int(sources[3]) > 130,
                  'missing live audio sources during forest gameplay')
            check(slot.read_bytes() == prior, 'dismissing the prompt overwrote the save')
    if resave or resume_slot:
        # Enter gameplay from the actual bytes written outside the house.
        # The slot must survive this second startup and the load unchanged.
        env.update(SARIA_ROUTE='load', SARIA_FRAMES='1351', SARIA_CAPTURE='return')
        loaded = subprocess.run([*runner, './startup', assets, saves], cwd=folder, env=env,
                                stdout=subprocess.PIPE, text=True, timeout=420)
        print(loaded.stdout.strip())
        check(loaded.returncode == 0 and re.search(
            r'Presented 1351 frames [1-9]\d* draws, [1-9]\d* cues started 0 unavailable, [1-9]\d* audible frames',
            loaded.stdout), 'saved gameplay failed to load or requested unavailable audio')
        check('Reload frame 600 scene 0034' in loaded.stdout and
              'Reload frame 800 scene 0055' in loaded.stdout and
              'Reload frame 1000 scene 0034' in loaded.stdout and
              'Reload frame 1200 scene 0055' in loaded.stdout,
              'saved gameplay did not reach the forest')
        check_services(loaded.stdout)
        check_geometry(loaded.stdout)
        check(slot.read_bytes() == updated, 'loading gameplay modified the save')
    add_render_shaders(folder, materials)
    shaders = bake(folder, extra=PORT / 'render', translated=materials)
    for name in ('custom/ui.frag', 'custom/ui.vert', *materials):
        check(shaders[name] == manifest['shaders'].get(name), f'rebuild after changes to {name}')
    host = shlex.split(os.getenv('HOST_CXX', 'c++'))
    flags = shlex.split(os.getenv('VULKAN_FLAGS', '-lvulkan'))
    common = [*host, '-std=c++20', '-O2', '-I.', '-I', PORT.parents[1] / 'src', PORT / 'render/device.cpp', PORT / 'render/effects.cpp',
              HERE / 'assets.cpp', HERE / 'shaders.cpp', HERE / 'shaders.S']
    subprocess.run([*common, PORT / 'tests/render.cpp', *flags, '-o', 'render'], cwd=folder, check=True)
    if faults:
        wrap = ['-Wl,--wrap=' + f for f in ('vkGetDeviceProcAddr', 'vkAllocateMemory', 'vkFreeMemory', 'vkQueueSubmit')]
        subprocess.run([*common, PORT / 'tests/vulkan_faults.cpp', *wrap, *flags, '-o', 'faults'],
                       cwd=folder, check=True)
        subprocess.run(['./faults'], cwd=folder, check=True)
        if os.getenv('SARIA_TEST_HEADLESS') == '1':
            wrappers = ['-Wl,--wrap=vkCreateGraphicsPipelines', '-Wl,--wrap=vkAcquireNextImageKHR']
            subprocess.run([*common, '-DSARIA_TEST_HEADLESS', PORT / 'tests/swapchain.cpp',
                            *wrappers, *flags, '-o', 'swapchain'], cwd=folder, check=True)
            subprocess.run(['./swapchain'], cwd=folder, check=True)
    captures = ['frame0', 'frame45', 'frame135']
    if roundtrip:
        captures.append('persist135' if resave else 'reload135')
    if forest:
        captures.extend(['forest5500', 'forest5771', 'forest5841'])
    if resave:
        captures.extend(f'forest{n}' for n in (6050, 6150, 6220, 6300, 6330))
    if explore:
        captures.extend(f'forest{n}' for n in (6050, 6150, 6250, 6300, 6450, 6500, 6800, 6850, 6950))
    if resave or resume_slot:
        captures.extend(['return600', 'return800', 'return1000', 'return1200', 'return1350'])
    subprocess.run(['./render', assets, *captures], cwd=folder, check=True)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('bundle', type=Path)
    parser.add_argument('--prepared', type=Path, help='also verify a complete prepared asset pack')
    parser.add_argument('--roundtrip', action='store_true', help='create and reload a private game save')
    parser.add_argument('--verify-views', action='store_true',
                        help='check native screen assignments and uploads against the original display queue')
    parser.add_argument('--verify-geometry', action='store_true',
                        help='compare prepared scene vertices and indices with the live CMB decoder')
    parser.add_argument('--forest', action='store_true', help='also walk a new game into Kokiri Forest')
    modes = parser.add_mutually_exclusive_group()
    modes.add_argument('--resave', action='store_true',
                       help='save again outside the house and verify the slot after a fresh launch')
    modes.add_argument('--explore', action='store_true',
                       help='continue outside through the save prompt, movement and dialogue')
    modes.add_argument('--resume-slot', type=Path,
                       help='load a private copy of a previously confirmed forest test slot')
    parser.add_argument('--vulkan-faults', action='store_true',
                        help='inject Vulkan device loss and dedicated buffer requirements on Linux')
    args = parser.parse_args()
    if args.vulkan_faults and not args.prepared:
        parser.error('--vulkan-faults requires --prepared')
    if args.resume_slot and (not args.prepared or args.roundtrip or args.forest):
        parser.error('--resume-slot requires --prepared and a separate run from --roundtrip or --forest')
    args.forest |= args.explore or args.resave
    args.roundtrip |= args.forest
    if args.verify_views and not args.prepared:
        parser.error('--verify-views requires --prepared')
    if args.verify_geometry and (not args.prepared or
            not json.loads((args.prepared / 'manifest.json').read_text())['assets'].get('primitives')):
        parser.error('--verify-geometry requires a pack with prepared geometry')
    if args.roundtrip and not args.prepared:
        parser.error('--roundtrip requires --prepared')
    text, data, programs, _ = read_input(args.bundle, False)
    check(programs, 'expected a code and shader bundle')
    size = struct.unpack_from('<I', programs)[0]
    vertex = programs[4:size+4]
    check(b'CmbVShader.vsh' in vertex, 'expected the main vertex program')
    with tempfile.TemporaryDirectory() as tmp:
        folder = Path(tmp)
        report = emit(folder, text, data, port=True, verify_views=args.verify_views)
        # Use this exact pack for both capture and replay. Even audio
        # changes can move the material offsets in the sorted archive.
        materials = {}
        if args.prepared:
            compiled = compile_materials(folder, materials, args.prepared / 'assets.pack')
            manifest = json.loads((args.prepared / 'manifest.json').read_text())
            check(compiled == manifest.get('materials'), 'rebuild after material compiler changes')
        layouts(folder)
        cmd = shlex.split(os.getenv('ARM64_CXX', 'aarch64-linux-gnu-g++'))
        if args.verify_views:
            cmd.append('-DSARIA_VERIFY_VIEWS')
        if args.verify_geometry:
            cmd.append('-DSARIA_VERIFY_MESH')
        subprocess.run([*cmd, '-I.', '-I', PORT.parents[1] / 'src', '-std=c++20', '-O2', '-static', '-ffp-contract=off',
                        '-DANDROID', PORT.parents[1] / 'src/oot3d/hd_rupee_font.cpp',
                        PORT.parents[1] / 'src/oot3d/hd_font_artwork.cpp', PORT.parents[1] / 'src/oot3d/hd_system_font.cpp',
                        '-DSARIA_GAME_RECOMP', '-DSARIA_EMERGENCY_JIT', f'-DSARIA_ENTRY_COUNT={report["input_words"]}',
                        f'-DSARIA_INITIAL_BYTES={len(data)}', HERE / 'image.S', HERE / 'entry.cpp',
                        HERE / 'assets.cpp', PHONE / 'helpers.cpp', PHONE / 'bridge.S',
                        *sorted(PORT.glob('*.cpp')), '-o', 'startup'], cwd=folder, check=True)
        # Match Android's native worker stack. A larger host stack hid a
        # pre-frame overflow while preparing the file-select artwork.
        runner = shlex.split(os.getenv('ARM64_RUN', 'qemu-aarch64 -s 1048576'))
        subprocess.run([*runner, './startup', '--verify-uploads'], cwd=folder, check=True, timeout=60)
        if args.prepared:
            integration(folder, args.prepared, runner, args.roundtrip, args.forest, args.explore, args.resave,
                        args.resume_slot, materials, args.vulkan_faults)
        assets = {b'misc/throbber.ctxb': bytes(1024)}
        def expect(reason, last):
            archive(folder / 'test.pack', assets)
            result = subprocess.run([*runner,
                                     './startup', 'test.pack'], cwd=folder, timeout=15,
                                    capture_output=True, text=True)
            check(result.returncode == 1 and 'status=5 ' in result.stdout and
                  reason in result.stdout and f'Last request {last}\n' in result.stdout,
                  result.stdout + result.stderr)
            print('Verified', reason, 'at', last)
        expect('missing archive', 'sound/QueenSound.bcsar')
        assets[b'sound/QueenSound.bcsar'] = bytes(128)
        expect('invalid QueenSound archive', 'sound/QueenSound.bcsar')
        # A minimal directory exercises the file transfer only. Stop before
        # the audio player interprets entries or any drawing can occur.
        csar = fixture(b'CSAR', [(b'STRG', bytes(8)), (b'INFO', bytes(8)), (b'FILE', bytes(8))])
        for i in range(3):
            struct.pack_into('<H', csar, 20+12*i, 0x2000+i)
        assets[b'sound/QueenSound.bcsar'] = csar
        expect('missing packaged file', 'CmbVShader.shbin')
        assets[b'CmbVShader.shbin'] = vertex
        expect('missing or invalid packaged asset', 'misc/hint/list.qhm')


if __name__ == '__main__':
    main()
