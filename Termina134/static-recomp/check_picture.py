# SPDX-License-Identifier: GPL-2.0-or-later
"""Run controlled comparisons on a private check_saved_route swamp capture."""
import argparse
import os
from pathlib import Path
import re
import subprocess

from check_saved_route import SWAMP_CHECKPOINTS


FRAME = 400*240*4
CONTROLS = (100, 65, 100, 1, 100, 100, 100, 100)
FIELD = (665, 1297, 1621, 1797)


def require(condition, description):
    if not condition:
        raise RuntimeError(description)


def render(gpu, scene, src, dest, frames, mask, shadow=3, controls=CONTROLS, scale=1):
    dest.mkdir()
    files = []
    for number in frames:
        target = dest/f'frame-{number}.bin'
        target.symlink_to((src/target.name).resolve(strict=True))
        files.append(target.absolute())
    env = {k: v for k, v in os.environ.items() if not k.startswith('MM_')}
    if mask is not None:
        env['MM_PICTURE'] = ' '.join(map(str, (mask, scale, shadow, *controls)))
    with (dest/'gpu.log').open('w') as log:
        subprocess.run([gpu.absolute(), *files], cwd=scene, env=env, check=True,
                       stdout=log, stderr=subprocess.STDOUT)
    text = (dest/'gpu.log').read_text()
    require(text.count('Verified repeat ') == len(files), f'incomplete repeats in {dest}')
    print(dest.name, env.get('MM_PICTURE', 'native'), 'repeated', len(files), flush=True)
    return {int(n): int(k) for n, k in re.findall(r'Grass frame-(\d+)\.bin roots=(\d+)', text)}


def image(directory, number):
    data = (directory/f'frame-{number}.bin.rgba').read_bytes()
    require(len(data) == 2*FRAME, 'truncated readback')
    return data


def changed(a, b):
    require(a[FRAME:] == b[FRAME:], 'upper-screen effect changed the lower screen')
    return {i//4 for i in range(0, FRAME, 4) if a[i:i+3] != b[i:i+3]}


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('gpu', type=Path)
    parser.add_argument('scene', type=Path, help='folder containing scene.bin and shaders')
    parser.add_argument('captures', type=Path)
    parser.add_argument('output', type=Path, help='new directory for independent comparisons')
    parser.add_argument('--baseline', type=Path, help='earlier cold route with RGBA readbacks')
    parser.add_argument('--field-only', action='store_true')
    parser.add_argument('--scale', type=int, choices=range(1, 7), default=1,
                        help='internal resolution multiplier for the combined effects pass')
    parser.add_argument('--tuning-only', action='store_true',
                        help='isolate the independent picture controls')
    args = parser.parse_args()
    dest = args.output
    dest.mkdir()

    def run(tag, mask, frames=FIELD, **kwargs):
        return render(args.gpu, args.scene, args.captures, dest/tag, frames, mask, **kwargs)

    if args.tuning_only:
        samples = (665, 1297, 1797)
        run('plain', 0, samples)
        run('faint', 2, samples, controls=(40, *CONTROLS[1:]))
        run('bright', 2, samples, controls=(160, *CONTROLS[1:]))
        run('contact', 4, samples)
        run('fxaa', 1, samples)
        run('scale2', 31, samples, scale=2)
        for n in samples:
            normal = image(dest/'plain', n)
            images = [image(dest/tag, n) for tag in ('faint', 'bright', 'contact', 'fxaa', 'scale2')]
            deltas = [len(changed(normal, im)) for im in images]
            intensity = len(changed(*images[:2]))
            print(n, 'changed pixels', *deltas, 'bloom intensity', intensity, flush=True)
            require(all(deltas) and intensity, f'inactive picture control at {n}')
        return

    frames = FIELD if args.field_only else (*SWAMP_CHECKPOINTS, 4091)
    run('original', None, frames)
    if args.baseline:
        for n in frames:
            require(image(args.baseline, n) == image(dest/'original', n), f'baseline changed at {n}')
        print('Original matched baseline', len(frames), flush=True)
    counts = run('enhanced', 31, frames, scale=args.scale)
    require(set(counts) == set(frames), 'missing grass diagnostics')
    require(not counts[665] and not counts[1297] and counts[1797] > 0, 'terrain selection')
    for n in frames:
        diff = changed(image(dest/'original', n), image(dest/'enhanced', n))
        print(n, 'visible roots', counts[n], 'changed RGB pixels', len(diff), flush=True)
    run('grass', 16)
    run('shaded', 24)
    run('plain', 0)
    run('sun', 8)
    run('low', 8, shadow=0)
    run('high', 8, shadow=5)
    run('disabled', 14, controls=(0, 65, 100, 1, 0, 0, 100, 100))
    for n in FIELD:
        def compare(first, second):
            return changed(image(dest/first, n), image(dest/second, n))
        require(not compare('plain', 'disabled'), f'zero intensity at {n}')
        resolution = compare('low', 'high')
        grass = compare('plain', 'grass')
        shade = compare('plain', 'sun')
        overlap = grass & compare('grass', 'shaded')
        print(n, 'sun', len(shade), 'resolution', len(resolution), 'grass', len(grass),
              'shadow on grass', len(overlap), flush=True)
        require(shade and resolution, f'no shadow response at {n}')
        if n == 1797:
            require(overlap, 'no grass pixels receive shadows')
        if n in (665, 1297):
            require(not grass, 'grass on stone')


if __name__ == '__main__':
    main()
