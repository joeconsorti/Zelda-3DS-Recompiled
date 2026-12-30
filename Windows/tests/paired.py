# SPDX-License-Identifier: GPL-2.0-or-later
"""Check a private release and its download links without opening a server."""
from io import BytesIO
from pathlib import Path
from tempfile import TemporaryDirectory
from zipfile import ZipFile
import runpy
import sys

root=Path(__file__).resolve().parents[1]
sys.path.insert(0,str(root/"tools"))
import channel
from paired_routes import prepare

folder=Path(sys.argv[1]).resolve()
legacy=runpy.run_path(str(root/'tools/download.py'))
page=legacy['page']
routes=prepare(folder,page)
assert routes['/']==routes['/windows/']
assert routes['/checksums.txt'][1]==(folder/'SHA256SUMS').read_bytes()
assert legacy['android']['Handler'].do_GET.__globals__['routes'] is legacy['routes']
for game,v in channel.versions().items():
    tag=f'/{game}-{channel.build(game)}'
    win='/windows/'+game+'-'+v+'.zip'
    apk=tag+'.apk'
    backup=tag+'.zip'
    for path in [win,apk,backup]:
        assert f'href="{path}"'.encode() in routes['/'][1]
    assert routes[apk][2]==channel.apk_name(game)
    with ZipFile(BytesIO(routes[backup][1])) as bundle:
        assert bundle.namelist()==[routes[apk][2]]
        assert bundle.read(routes[apk][2])==routes[apk][1]
    with ZipFile(BytesIO(routes[win][1])) as bundle:
        assert f'{game}/play.dll' in bundle.namelist()
        assert ('BUILDS = '+repr(channel.versions())).encode() in bundle.read(game+'/runtime/session_log.py')
        assert not any(n.lower().endswith(('.3ds','.cci','.cia','/initial.bin','/pack','/scene.bin','/arm64.bin')) for n in bundle.namelist())
    print(game,v,'APK, backup, Windows executable and diagnostics version verified')

with TemporaryDirectory() as path:
    bad=Path(path)
    manifest=bad/'SHA256SUMS'
    manifest.write_bytes((folder/'SHA256SUMS').read_bytes())
    for game in channel.TITLES:
        (bad/channel.apk_name(game)).write_bytes(b'wrong package')
    for label in ['wrong checksum','missing files']:
        if label=='missing files':
            manifest.write_text('')
        try:prepare(bad,page)
        except ValueError:continue
        raise AssertionError(f'Accepted release with {label}')
print('Incomplete and corrupt inputs rejected')
