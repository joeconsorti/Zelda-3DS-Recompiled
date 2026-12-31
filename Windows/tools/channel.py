# SPDX-License-Identifier: GPL-2.0-or-later
"""One release identity shared by staging, diagnostics and both packagers."""
import hashlib
import os
from pathlib import Path
import re
import subprocess
import zipfile

ROOT=Path(__file__).resolve().parents[1]
RELEASE="Alpha 0.1.3"
SIGNER="f2e1c8e3f5d838326a7d0655f49a47ca9c741b36679c83316bb2426d7e2674e1"
TITLES={
    'OOT3D': ('O','sariaui-android','org.saria.port','Ocarina-of-Time-3D-Recompiled','oot'),
    'MM3D': ('M','Termina134','org.saria.termina','Majoras-Mask-3D-Recompiled','native'),
}

def source(game):
    env,folder,*_=TITLES[game]
    return Path(os.getenv(env,ROOT.parent/folder/'static-recomp')).resolve()

def build(game):
    label=(source(game)/'port/android/RecoveryLog.java').read_text()
    return int(re.search(r'BUILD_LABEL="[^"]*Build (\d+)"',label)[1])

def versions():
    return {game:RELEASE.replace(' ','-') for game in TITLES}

def apk_name(game):
    return f'{TITLES[game][3]}-{build(game)}.apk'

def generated(game):
    return TITLES[game][4]+str(build(game))

def digest(p):
    with p.open('rb') as f:return hashlib.file_digest(f,'sha256').hexdigest()

def validate(game,apks):
    """Require the original Android signer, app ID, UI assets and native module."""
    path=apks/apk_name(game)
    tools=Path(os.environ['ANDROID_BUILD_TOOLS'])
    def run(*cmd):
        return subprocess.check_output([tools/cmd[0],*cmd[1:],path],text=True)
    signatures=run('apksigner','verify','--print-certs')
    if re.findall(r'certificate SHA-256 digest: (\w+)',signatures)!=[SIGNER]:
        raise ValueError(f'{game} signer differs from the Android baseline')
    code=(1000000000 if game=='OOT3D' else 0)+build(game)
    prefix=f"package: name='{TITLES[game][2]}' versionCode='{code}' versionName='{RELEASE}'"
    if not run('aapt2','dump','badging').startswith(prefix):
        raise ValueError(f'{game} APK identity or revision mismatch')
    android=source(game)/'port/android'
    assets={'lib/arm64-v8a/libsaria_port.so':apks/generated(game)/'libsaria_port.so',
            'assets/grove.webp':android/'grove.webp'}
    if game=='MM3D':
        for line in (source(game)/'verification/atlas.sha256').read_text().splitlines():
            digest,asset_path=line.split()
            if asset_path.endswith('.png'):
                asset=source(game)/asset_path
                if hashlib.sha256(asset.read_bytes()).hexdigest()!=digest:
                    raise ValueError(f'Unexpected map artwork: {asset_path}')
                assets['assets/map/'+asset.name]=asset
        assets['assets/map/latin.ttf']=source(game)/'vendor/dekui/externals/rocknroll-one/latin.ttf'
    else:
        assets['assets/hyrule.jpg']=android/'hyrule.jpg'
    controls=source('OOT3D').parent/'src/android/app/src/main/res/drawable-xxxhdpi'
    with zipfile.ZipFile(path) as z:
        if z.testzip() or len(z.namelist())!=len(set(z.namelist())):raise ValueError(path)
        for name in z.namelist():
            if name.startswith(('assets/button_', 'assets/stick_')):
                assets[name]=controls/Path(name).name
            if name.endswith(('.cci','.3ds','.cia','.pack','/pack','/initial.bin','/arm64.bin','/scene.bin')):
                raise ValueError('Unexpected content '+name)
        for name,ref in assets.items():
            if z.read(name)!=ref.read_bytes():raise ValueError(f'{game} mismatched {name}')
    return path
