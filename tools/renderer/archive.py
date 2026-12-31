# SPDX-License-Identifier: GPL-2.0-or-later
"""Package authored generator sources. Never package a prepared cache."""
from pathlib import Path
import os

HERE=Path(__file__).resolve().parent
ROOT=HERE.parents[1]


def add(archive,game):
    port=ROOT/('Termina134' if game=='mm' else 'sariaui-android')/'static-recomp/port'
    sources={'local_cache.py':HERE/'local_cache.py','materials.py':port/'materials.py'}
    for name,source in sources.items():
        if name not in archive.namelist():archive.write(source,name)
    ui=(port/'render/ui.frag').read_text()
    filt=(ROOT/'Windows/src/filter.glsl').read_text() if game=='oot-win' else None
    archive.writestr('renderer_sources.py',f'GAME={game!r}\nUI={ui!r}\nFILTER={filt!r}\n')


def compiler(windows=False):
    path=Path(os.environ['RENDERER_COMPILERS'])/('localglsl.dll' if windows else 'liblocalglsl.so')
    if not path.is_file():raise FileNotFoundError(path)
    return path
