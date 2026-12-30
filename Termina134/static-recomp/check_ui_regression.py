# SPDX-License-Identifier: GPL-2.0-or-later
"""Check two identically configured MMFRAME2 replays before and after the sprite and upload fixes."""
from argparse import ArgumentParser
from pathlib import Path
from struct import unpack_from
import math
import re

from check_presentation import draws, events, load
from check_saved_route import EXIT_LENSES, FIELD_LENSES, ROAD_SAMPLES, SWAMP_CHECKPOINTS


def layout(frame):
    records=draws(frame)
    pixels=20+len(records)*216
    if pixels>len(frame):
        raise ValueError('missing pixel count')
    vertices=pixels+4*unpack_from('<I',frame,pixels-4)[0]+4
    if vertices>len(frame):
        raise ValueError('truncated pixels')
    end=vertices+56*unpack_from('<I',frame,vertices-4)[0]
    if end>len(frame):
        raise ValueError('truncated frame')
    return records,pixels,vertices,end


def check_frame(before,after,uploads):
    records,pixels,vertices,end=layout(before)
    if (len(before)!=len(after) or before[:pixels]!=after[:pixels] or
            before[vertices-4:vertices]!=after[vertices-4:vertices] or before[end:]!=after[end:]):
        raise ValueError('draws, geometry or scene metadata changed')
    fixed=bytearray(after)
    tinted=0
    for d in records:
        flags,first,count=unpack_from('<III',d,124)
        if flags!=2:
            continue
        for i in range(first,first+count):
            offset=vertices+i*56+12
            if offset+16>end:
                raise ValueError('bad sprite index')
            old=before[offset:offset+16]
            if old==after[offset:offset+16]:
                continue
            for x,y in zip(unpack_from('<4f',old),unpack_from('<4f',after,offset)):
                if not (0<=y<=x and math.isclose(y,round(255*y/x)*x/255 if x else 0,abs_tol=1e-6)):
                    raise ValueError('color is not an 8-bit modulation of the input')
            fixed[offset:offset+16]=old
            tinted+=1
    for start,w,h in uploads:
        lo=pixels+4*start
        hi=lo+4*w*h
        if hi>vertices-4:
            raise ValueError('bad upload extent')
        if before[lo:hi]==after[lo:hi]:
            raise ValueError('pending upload did not reach the image')
        fixed[lo:hi]=before[lo:hi]
    if fixed!=before:
        raise ValueError('change outside sprite colors and traced uploads')
    return tinted


def check_meter(frame):
    records,_,vertices,_=layout(frame)
    for d in records:
        width,height,flags,first,count,screen=unpack_from('<6I',d,116)
        if (width,height,flags,count,screen)!=(512,256,2,6,1):
            continue
        x,y,_,r,g,b,a,u,v=unpack_from('<9f',frame,vertices+56*first)
        if (x,y,u,v)!=(80,28,472/512,1):
            continue
        if not (g>.9 and r<.1 and b<.1 and a>.9):
            raise ValueError(f'expected the live green fill, found {r,g,b,a}')
        return tuple(round(255*x) for x in (r,g,b,a))
    raise ValueError('missing magic meter')


def impact(frame):
    records,pixels,vertices,_=layout(frame)
    for d in records:
        image,w,h,flags,_,count,screen,marker=unpack_from('<8I',d,112)
        if (w,h,count,screen,marker)==(256,256,6,0,0x14a9a4fc) and not flags&1:
            if pixels+(image+w*h)*4>vertices-4:
                raise ValueError('impact atlas exceeds pixel storage')
            return frame[pixels+image*4:pixels+(image+w*h)*4]
    raise ValueError('impact draw disappeared')


def main():
    parser=ArgumentParser(description=__doc__)
    parser.add_argument('reference',type=Path)
    parser.add_argument('trial',type=Path)
    parser.add_argument('--end',type=int,default=4091)
    args=parser.parse_args()
    events(args.reference,args.trial,args.end,True)
    log=(args.trial/'runner.log').read_text()
    transfers={}
    for n,offset,w,h,count in re.findall(
            r'^Image changed frame=(\d+) offset=([a-f0-9]+) source=\w+ format=\w+ width=(\d+) height=(\d+) uploads=(\d+)',log,re.M):
        if int(count):
            transfers.setdefault(int(n),[]).append((int(offset,16),int(w),int(h)))
    samples=sorted({*SWAMP_CHECKPOINTS,*ROAD_SAMPLES,*EXIT_LENSES,*FIELD_LENSES,4091})
    for n in samples:
        if n>args.end:
            break
        a,b=[load(d/f'frame-{n}.bin') for d in (args.reference,args.trial)]
        changes=transfers.get(n,[])
        print(n,'tinted vertices',check_frame(a,b,changes),'updated images',len(changes))
        if n in (665,1297,1797,3975):
            print('  magic RGBA',check_meter(b))
        if n==2824:
            previous,first=impact(a),impact(b)
        if n==2825:
            if first==previous or first!=impact(b) or first!=impact(a):
                raise ValueError('first impact atlas does not match the next frame')
            print('  First two impact draws use the same corrected 256 x 256 atlas')


if __name__=='__main__':
    main()
