# SPDX-License-Identifier: GPL-2.0-or-later
"""Check upper HUD behavior and the untouched lower display in paired GPU readbacks."""
from argparse import ArgumentParser
from pathlib import Path
import re

SAMPLES = (665,1297,1353,1797,2466,2911,3320,3578,3633,3770,3858,3878,3940,3975,3986,4091)
PROTECTED = {1353,3633,3770}
SCREEN = 400*240*4


def parse(folder):
    log=(folder/'gpu.log').read_text()
    pairs=re.findall(r'^HUD .*?frame-(\d+)\.bin map=(\d+) status=(\d+) items=(\d+) prompts=(\d+)$',log,re.M)
    counts={int(a):tuple(map(int,rest)) for a,*rest in pairs}
    draws={int(a):int(b) for a,b in re.findall(r'^Render .*?frame-(\d+)\.bin meshes=\d+ draws=(\d+)',log,re.M)}
    if not set(SAMPLES)<=counts.keys() or len(re.findall('^Verified repeat ',log,re.M))!=len(pairs):
        raise ValueError(f'incomplete capture or failed repeat in {folder}')
    return counts,draws


def pixels(folder,n):
    data=(folder/f'frame-{n}.bin.rgba').read_bytes()
    if len(data)!=2*SCREEN:
        raise ValueError(f'bad readback length in {folder} at {n}')
    return data


def main():
    parser=ArgumentParser(description=__doc__)
    parser.add_argument('touch',type=Path)
    parser.add_argument('pad',type=Path)
    parser.add_argument('--before',type=Path,nargs=2,metavar=('TOUCH','PAD'))
    args=parser.parse_args()
    (touch,draws),(pad,other)=map(parse,(args.touch,args.pad))
    if args.before:
        bases=list(map(parse,args.before))
    for n in SAMPLES:
        verb_count=2 if n>=3858 else int(n in (1797,2911))
        scene=(0,0,0) if n in PROTECTED else (2,28,2)
        if touch[n]!=(*scene,verb_count) or pad[n]!=(*scene,0):
            raise ValueError(f'unexpected HUD contents {n} {touch[n]} {pad[n]}')
        a,b=pixels(args.touch,n),pixels(args.pad,n)
        if a[SCREEN:]!=b[SCREEN:] or (a==b)!=(n in PROTECTED):
            raise ValueError(f'display mismatch at {n}')
        print(n,'map/status/items/prompts',touch[n],'draws',draws[n],end='')
        if args.before:
            for i,current in enumerate((a,b)):
                if current!=pixels(args.before[i],n):
                    raise ValueError(f'batching altered image {i} at {n}')
                if n not in PROTECTED and bases[i][1][n]<=(draws,other)[i][n]:
                    raise ValueError(f'no draw reduction at {n}')
            print(' saved',bases[0][1][n]-draws[n],end='')
        print()
    print('Matched lower displays and protected frames. All readbacks repeated.')
    if args.before:
        print('All',2*len(SAMPLES),'two-screen outputs identical before and after batching.')


if __name__=='__main__':
    main()
