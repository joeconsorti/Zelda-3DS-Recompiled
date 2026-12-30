# SPDX-License-Identifier: GPL-2.0-or-later
"""Validate and index the prepared shader set from the renderer directory."""
from pathlib import Path
import re
import sys
folder,out,data=map(Path,sys.argv[1:])
names=set(re.findall(r'"([a-z0-9_./-]+)"',(data/'material_shaders.inc').read_text()))
if not names:
    raise ValueError('no material shader references')
for path in ('port/render/device.cpp','port/render/effects.cpp'):
    names.update(re.findall(r'"((?:custom|scene|port)/[a-z0-9_./-]+)"',Path(path).read_text()))
with (out/'shaders.bin').open('wb') as blob, (out/'shaders.inc').open('w') as index:
    for name in sorted(names):
        content=(folder/(name+'.spv')).read_bytes()
        if len(content)<20 or len(content)%4 or content[:4]!=bytes.fromhex('03022307'):
            raise ValueError(f'invalid module {name}')
        print('{"%s",%d,%d},'%(name,blob.tell()//4,len(content)),file=index)
        blob.write(content)
    print('Embedded',len(names),'referenced shader modules,',blob.tell(),'bytes')
