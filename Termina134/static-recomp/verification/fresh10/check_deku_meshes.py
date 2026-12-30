# SPDX-License-Identifier: GPL-2.0-or-later
"""Correlate captured MMFRAME2 draws with the original two Tatl traces."""
from pathlib import Path
import argparse, struct, math
from collections import Counter

def counts(path):
    return {int(r[1]):int(r[12]) for r in map(str.split,path.read_text().splitlines())
            if r and r[0]=='Fly'}

def inspect(path):
    raw=path.read_bytes()
    magic, _, count = struct.unpack_from('<8sII',raw)
    if magic != b'MMFRAME2' or not 0<count<5000:
        raise ValueError(path)
    meshes=Counter()
    dogs, shadows=[], []
    for i in range(count):
        pos=16+i*216
        texture,indices=struct.unpack_from('<I16xI',raw,pos+112)
        if texture>>31:
            meshes[texture,indices]+=1
            xyz=struct.unpack_from('<f12xf12xf',raw,pos+76)
            if texture==0x8056d221:
                dogs.append(xyz)
            elif texture==0x80e4b36f:
                shadows.append(xyz)
    distance=min((math.dist(a,b) for a in dogs for b in shadows),default=None)
    return meshes,len(dogs),len(shadows),round(distance,2) if distance is not None else '-'

if __name__=='__main__':
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('capture',type=Path)
    directory=parser.parse_args().capture
    before,after=(counts(Path(__file__).resolve().parents[1]/'tatl'/f'deku-{s}.log')
                  for s in ('before','after'))
    current=counts(directory/'live.log')
    last=None
    print('frame before after current dog shadows nearest_shadow')
    for n in sorted(int(p.stem.split('-')[1]) for p in directory.glob('frame-*.bin')):
        if not any(lo<=n<=hi for lo,hi in [(982,986),(999,1004),(1266,1269),(1289,1293)]):
            continue
        meshes,*info=inspect(directory/f'frame-{n}.bin')
        print(n,before[n],after[n],current[n],*info)
        if last==n-1:
            for sign,delta in [('+',meshes-old),('-',old-meshes)]:
                for (t,c),k in delta.items():
                    print(' ',sign+str(k),hex(t),c)
        last,old=n,meshes
