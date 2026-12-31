# SPDX-License-Identifier: GPL-2.0-or-later
"""Stage the two approved import pipelines without bundling any player's files."""
import hashlib
import os
import channel
import io
from pathlib import Path
import shutil
import sys
import zipfile

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0,str(ROOT.parent/'tools/renderer'))
import archive as renderer_archive
RELEASES = {
    'OOT3D': ('Ocarina-of-Time-3D-Recompiled-159.apk',
              '1a3b49fae62b6b5b10cd891bb430400589d4a66643531cc3082472fb12c38b6f',
              'preparation textures geometry'),
    'MM3D': ('Majoras-Mask-3D-Recompiled-56.apk',
             'af53f078c4eb7287b9eec0935d0c453baf2c6f64976a6a164bc6dfea40da87c0',
             'prepare_assets mm_geometry mm_materials mm_meadow materials joker_groups joker_streams')
}
PYTHON = '8d4d3590c10449d78aa4375f534e6d5f3027d67fdc362dd1a882279db6f90fdf'

def verified(path, digest):
    if hashlib.sha256(path.read_bytes()).hexdigest() != digest:
        raise ValueError(f'Unexpected release: {path}')
    return path

def stage(out, python, apks):
    if os.environ.get("PAIRED_RELEASE")!="1" and any(channel.apk_name(g)!=row[0] for g,row in RELEASES.items()):
        raise ValueError("Android revision changed. Use tools/paired.py with matching signed packages.")
    for game, (name, digest, extra) in RELEASES.items():
        dest = out / game
        runtime = dest / 'runtime'
        runtime.mkdir(parents=True, exist_ok=True)
        with zipfile.ZipFile(verified(python, PYTHON)) as bundle:
            bundle.extractall(runtime)
        (runtime / 'python314._pth').write_text('python314.zip\n.\nport.zip\n', encoding='ascii')
        files = [m+'.py' for m in ('import_game assets cartridge sound sequences '+extra).split()]
        if game == 'MM3D':
            files.extend(['sites.dat', 'local_thumb.py','thunks.py', 'dispatch.dat'])
        if os.environ.get('PAIRED_RELEASE')=='1':
            source=channel.validate(game,apks)
        elif not (apks/name).exists() and apks.name=='Android-56-159':
            from release_storage import restore
            old=name.replace('-159.apk','-158.apk').replace('-56.apk','-55.apk')
            data=restore(apks.parent/'Android-55-158'/old,apks/(game+'-'+name.rsplit('-',1)[1][:-4]+'.delta'))
            if hashlib.sha256(data).hexdigest()!=digest:raise ValueError(name)
            source=io.BytesIO(data)
        else:source=verified(apks / name, digest)
        with zipfile.ZipFile(source) as apk:
            blob = apk.read('assets/python314.zip')
        with zipfile.ZipFile(io.BytesIO(blob)) as src, zipfile.ZipFile(runtime/'port.zip','w') as z:
            if game == 'MM3D':
                z.write(ROOT/'src'/'mm_import.py', 'mm_import.py')
            for entry in files:
                data = src.read(entry)
                if entry == 'sequences.py':
                    # The Windows CRT rounds 2**(11/12) one ULP above the
                    # reference. Round the slide ratio once from high precision.
                    expr = b'2**max(-4., min(4., slide/(64*12)))'
                    if data.count(expr) != 1:
                        raise ValueError('Sequence generator changed')
                    data = data.replace(expr, b'float(Decimal(2)**Decimal(max(-4., min(4., slide/(64*12)))))')
                    data += b'\nfrom decimal import Decimal\n'
                z.writestr(entry, data)
            renderer_archive.add(z,'mm' if game=='MM3D' else 'oot-win')
        shutil.copyfile(renderer_archive.compiler(True),dest/'localglsl.dll')
        report=(ROOT/'src'/'session_log.py').read_text()
        version='BUILDS = '+repr(channel.versions())
        original=next(line for line in report.splitlines() if line.startswith('BUILDS = '))
        (runtime/'session_log.py').write_text(report.replace(original,version))
        shutil.copyfile(ROOT/'src'/'prepare.py', runtime/'prepare.py')
        shutil.copyfile(ROOT/'src'/'release_update.py', runtime/'release_update.py')
        shutil.copyfile(ROOT.parent/'sariaui-android'/'license.txt',dest/'LICENSE.txt')

if __name__ == '__main__':
    stage(Path(sys.argv[1]), Path(sys.argv[2]), Path(sys.argv[3]) if len(sys.argv)>3 else ROOT.parent/'Android-56-159')
