# SPDX-License-Identifier: GPL-2.0-or-later
"""Check the actual upper-view texture payload through the two title inputs."""
from pathlib import Path
from hashlib import sha256
import struct,sys

def inspect(folder):
    rows={int(r[1]):r for r in map(str.split,(folder/'live.log').read_text().splitlines()) if r and r[0]=='View'}
    logos=set()
    prompts=set()
    for n in range(1,65):
        row=rows[n]
        assert int(row[11])==0 and int(row[9])==0
        if int(row[12]):
            continue
        b=(folder/f'frame-{n}.bin').read_bytes()
        count=struct.unpack_from('<I',b,12)[0]
        px=16+count*216+4
        for i in range(count):
            o,w,h,_=struct.unpack_from('<4I',b,16+216*i+112)
            if o==0x81172f99:
                logos.add(n)
            if o<0x80000000 and w==256 and h==128:
                start=px+4*o
                if sha256(b[start:start+131072]).hexdigest().startswith('97f631238f11e065'):
                    prompts.add(n)
    print(folder.name,'logo',sorted(logos)[:2],'prompt',sorted(prompts)[:2],'early',sorted(prompts-logos))
    return logos,prompts

root=Path(sys.argv[1])
for route in ['base','fix','delay']:
    logos,prompts=inspect(root/route)
    if route=='base':
        assert prompts-logos==set(range(18,23))
    else:
        assert prompts and prompts<=logos
