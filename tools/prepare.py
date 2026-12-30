# SPDX-License-Identifier: GPL-2.0-or-later
"""Prepare reference compiler inputs in an empty directory outside the checkout."""
import argparse
import os
from pathlib import Path
import subprocess
import sys

ROOT = Path(__file__).resolve().parents[1]

def ocarina(cart, work):
    base = ROOT / 'sariaui-android/static-recomp'
    sys.path[:0] = [str(base/'port'), str(base/'offline'), str(base)]
    from local.import_game import prepare
    from local_release import rebuild_renderer
    data = work/'oot'
    data.mkdir()
    (data/'source.cci').symlink_to(cart)
    prepare(data, None)
    rebuild_renderer(data, work/'android/renderer')

def majora(cart, work, prefix):
    base = ROOT / 'Termina134/static-recomp'
    sys.path[:0] = [str(base), str(base/'port/local')]
    from port.local import import_game
    from thunks import lift
    from thumb_lift import translate
    from prepare_renderer import prepare
    data = work/'mm/data'
    data.mkdir(parents=True)
    image = import_game.validate(cart)
    program, _ = lift(image[:5361588])
    (data/'initial.bin').write_bytes(image)
    (data/'text.bin').write_bytes(program)
    (data/'thumb.txt').write_text(''.join(f'{pc+1} {dest}\n' for pc,dest in translate.table.items()))
    library = work/'mm/host.so'
    subprocess.run(['g++','-std=c++20','-O2','-ffp-contract=off','-shared','-fPIC',
                    '-DTERMINA_BOOT','-DTERMINA_DIRECT','-DTERMINA_OBSERVE','phone/compiler.cpp',
                    'port/local/mm_compile.cpp','port/host/geometry.cpp','mm_pixels.cpp','-o',library],
                   cwd=base,check=True)
    staging = work/'mm/android'
    subprocess.run([sys.executable, '-B', 'port/local/build_import.py',prefix,data,staging],
                   cwd=base,check=True)
    import_game.__loader__.archive = str(staging/'python314.zip')
    import_game.compile_native(data, image, library)
    files,_ = import_game.pack(cart,image,data/'pack',*import_game.decoders(library))
    if files != 6388:
        raise ValueError('Unexpected asset count')
    prepare(data/'pack',data,ROOT/'sariaui-android',jobs=3)

if __name__ == '__main__':
    os.umask(0o077)
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('title', choices=('oot','mm'))
    parser.add_argument('cartridge', type=Path)
    parser.add_argument('work', type=Path)
    args = parser.parse_args()
    work = args.work.resolve()
    if work.is_relative_to(ROOT):
        parser.error('Choose a private directory outside the checkout')
    work.mkdir(exist_ok=True,parents=True)
    if args.title=='oot':
        ocarina(args.cartridge.resolve(strict=True), work)
    else:
        majora(args.cartridge.resolve(strict=True),work,Path(os.environ['PY']).resolve())
