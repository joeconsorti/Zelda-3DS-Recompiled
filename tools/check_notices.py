# SPDX-License-Identifier: GPL-2.0-or-later
"""Check the exact license files inside each APK and Windows package."""
import argparse
from pathlib import Path
from zipfile import ZipFile

ROOT = Path(__file__).resolve().parents[1]
EXPECTED = {
    'Runtime.txt': ('Matsumoto', 'Nishimura', 'INRIA', 'HACL* Contributors', 'Anthony Green',
                    'Stefan Krah', 'Expat maintainers', 'liblzma', 'Julian Seward'),
    'Compiler.txt': ('glslang', 'SPIRV-Tools', 'SPIRV-Headers'),
    'Windows.txt': ('winpthreads', 'Lockless', 'GCC Runtime Library Exception'),
    'ImGui.txt': ('Omar Cornut', 'Sean Barrett'),
}


def validate(path):
    with ZipFile(path) as z:
        names=z.namelist()
        if len(set(names))!=len(names) or z.testzip():raise ValueError('duplicate or broken entry')
        mobile='AndroidManifest.xml' in names
        moon=any(n.endswith('/DekUI.txt') or n.endswith('MM3D.exe') for n in names)
        if mobile:
            prefix='assets/licenses/'
            if 'assets/python314.zip' not in names:raise ValueError('missing Python archive')
        else:
            prefix=next(n[:-len('play.dll')] for n in names if n.endswith('play.dll'))+'licenses/'
        expected=['Runtime.txt','Compiler.txt']
        if moon or not mobile:expected.append('ImGui.txt')
        if not mobile:expected.append('Windows.txt')
        for name in expected:
            data=z.read(prefix+name)
            if data!=(ROOT/'notices'/name).read_bytes():raise ValueError('stale notice '+name)
            for needle in EXPECTED[name]:
                if needle.lower() not in data.decode().lower():raise ValueError(name+' missing '+needle)
        print(path.name,'verified',', '.join(expected))


if __name__=='__main__':
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('package',type=Path,nargs='+')
    for archive in parser.parse_args().package:validate(archive)
