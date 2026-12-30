# SPDX-License-Identifier: GPL-2.0-or-later
"""Generate a private CMB10 pack and executable-specific Vulkan pipelines."""
import argparse
from concurrent.futures import ThreadPoolExecutor
import json
import os
from pathlib import Path
import subprocess
import tempfile

from mm_geometry import compile_scene
from mm_materials import generate, ROOT


def prepare(archive, output, saria, jobs=4):
    if not (output/'initial.bin').is_file():
        raise ValueError('missing executable image initial.bin in renderer directory')
    stats, shaders = generate(output, archive, saria)
    def compile_shader(item):
        key, source = item
        dest = output/(key+'.spv')
        dest.parent.mkdir(parents=True, exist_ok=True)
        subprocess.run(['glslangValidator', '--quiet', '-V', source, '-o', dest], check=True)
        if dest.read_bytes()[:4] != bytes.fromhex('03022307'):
            raise ValueError(f'invalid shader {dest}')
    with ThreadPoolExecutor(max_workers=jobs) as pool:
        list(pool.map(compile_shader, shaders.items()))
    stats['modules'] = len(shaders)
    # The compiler plug-in needs an executable mount even with TMPDIR on tmpfs.
    with tempfile.TemporaryDirectory(dir=ROOT) as temp:
        library = Path(temp)/'geometry.so'
        subprocess.run([os.getenv('HOST_CXX','g++'), '-std=c++20', '-O2', '-fPIC', '-shared',
                        ROOT/'port/host/geometry.cpp', ROOT/'mm_pixels.cpp', '-o', library], check=True)
        stats.update(compile_scene(archive, output, library))
    print(json.dumps(stats, sort_keys=True), flush=True)
    return stats


if __name__ == '__main__':
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('archive', type=Path)
    parser.add_argument('output', type=Path)
    parser.add_argument('saria', type=Path, help='root containing src/oot3d')
    parser.add_argument('-j', type=int, default=4)
    args=parser.parse_args()
    prepare(args.archive, args.output, args.saria, args.j)
