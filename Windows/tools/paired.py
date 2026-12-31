# SPDX-License-Identifier: GPL-2.0-or-later
"""Build a complete offline drop using the signed Android releases as inputs."""
import argparse
from pathlib import Path
import os
import shutil
import subprocess
import sys
import tempfile

import channel
from package import package

def run(android, runtime, destination, scratch):
    destination.parent.mkdir(parents=True, exist_ok=True)
    if os.path.lexists(destination):
        raise FileExistsError(destination)
    env = dict(os.environ, PAIRED_RELEASE="1", PYTHONDONTWRITEBYTECODE="1")
    apks = {}
    versions = channel.versions()
    for game in versions:
        source = channel.validate(game, android)
        apks[source] = channel.digest(source)
        key = channel.TITLES[game][0]
        env[key] = str(channel.source(game))
        env[game[:-2]+"_NATIVE"] = str(android/channel.generated(game))
    def checked(*args):
        subprocess.run(args, cwd=channel.ROOT, env=env, check=True)
    checked(sys.executable, "-B", "tests/settings_parity.py")
    with tempfile.TemporaryDirectory(dir=scratch) as work, \
         tempfile.TemporaryDirectory(dir=destination.parent, prefix=".pair-") as staging:
        build = Path(work)/"build"
        env["TMPDIR"] = work
        checked("bash", "tools/build.sh", build, runtime, android)
        output = Path(staging)
        if versions != channel.versions():
            raise ValueError("Android revision changed during build")
        package(build, runtime, output)
        for source, expected in apks.items():
            target = output/source.name
            shutil.copyfile(source, target)
            if channel.digest(target) != expected:
                raise ValueError(f"Android package changed during build: {target.name}")
        verifier=channel.ROOT.parent/'tools/renderer/verify_package.py'
        mm=android/channel.generated('MM3D')
        oot=android/channel.generated('OOT3D')
        host=Path(env['W'])
        for game,platform,tables,modules in (
                ('MM3D','mm',host/'mm/data',mm),
                ('OOT3D','oot',oot,oot)):
            checked(sys.executable,'-B',verifier,platform,tables,modules,output/channel.apk_name(game))
            if game=='OOT3D':
                modules=host/'play/oot/groups'
                platform='oot-win'
            checked(sys.executable,'-B',verifier,platform,tables,modules,
                    output/f'{game}-{versions[game]}-Windows-x64.zip')
        names = {f"{g}-{v}-Windows-x64.zip" for g,v in versions.items()} | {p.name for p in apks}
        if {p.name for p in output.iterdir()} != names:
            raise ValueError("Unexpected release contents")
        (output/"SHA256SUMS").write_text("".join(
            f"{channel.digest(output/name)}  {name}\n" for name in sorted(names)))
        if os.path.lexists(destination):
            raise FileExistsError(destination)
        output.rename(destination)
    print("Ready for local review",destination)

if __name__=="__main__":
    parser=argparse.ArgumentParser(description=__doc__)
    for name in ("android","runtime","destination"):
        parser.add_argument(name,type=lambda p:Path(p).resolve())
    parser.add_argument("--scratch",type=lambda p:Path(p).resolve())
    run(**vars(parser.parse_args()))
