# SPDX-License-Identifier: GPL-2.0-or-later
"""Compare paired private MMFRAME2 runs. The trial must use identical controls."""
import argparse
from collections import Counter
import gzip
import math
from pathlib import Path
import re
import struct


def load(path):
    if path.is_file():
        return path.read_bytes()
    with gzip.open(str(path)+'.gz') as f:
        return f.read()


def events(reference, trial, end, strict):
    def take(folder):
        events, voices, uniforms = [], Counter(), []
        for line in (folder/'runner.log').read_text().splitlines():
            if line.startswith('Submission '):
                n = int(line.split()[1])
                if n != len(uniforms)+1:
                    raise ValueError(f'non-consecutive submission {n}')
                uniforms.append(int(re.search(r'uniforms=(\d+)',line)[1]))
                events.append(line.split(' digest=')[0] if strict else n)
                if n == end:
                    return events,voices,uniforms
            # controls() emits changes at the start of a route segment.
            # When comparing a prefix, the longer recording may already
            # have queued the next segment at the shared endpoint.
            if line.startswith((f'Button {end} ',f'Touch {end} ')):
                continue
            if line.startswith(('Button ', 'Touch ', 'Archive cue ', 'Music start ',
                                'Music stop ', 'Read scenes/')):
                events.append(line)
            if line.startswith('Mixer start '):
                voices[int(line.split()[2])] += 1
                if strict:
                    events.append(line)
        raise ValueError(f'missing submission {end}')
    a,x,u = take(reference)
    b,y,v = take(trial)
    if a != b:
        i = next((i for i,(m,n) in enumerate(zip(a,b)) if m!=n),min(len(a),len(b)))
        raise ValueError(f'event {i} differs {a[i:i+1]} vs {b[i:i+1]}')
    print('Matched through',end,dict(Counter(line.split()[0] for line in a if isinstance(line,str))))
    print('Submissions with different uniform counts',sum(i!=j for i,j in zip(u,v)))
    print('Mixer starts',sum(x.values()),sum(y.values()),'additional',dict(y-x),'fewer',dict(x-y))

def draws(frame):
    if frame[:8] != b'MMFRAME2':
        raise ValueError('expected MMFRAME2')
    n = struct.unpack_from('<I',frame,12)[0]
    if 16+216*n > len(frame):
        raise ValueError('truncated draw list')
    return [frame[i:i+216] for i in range(16,16+216*n,216)]


def lenses(frame):
    # The presentation lens must leave the simulation and draw list intact.
    # Compare perspective projections independently of draw order and
    # report the number of draws at each angle, including secondary views.
    result = Counter()
    for d in draws(frame):
        if struct.unpack_from('<I',d,136)[0] or struct.unpack_from('<f',d,56)[0]!=-1:
            continue
        scale = abs(struct.unpack_from('<f',d,4)[0])
        if not math.isfinite(scale) or scale==0:
            raise ValueError('invalid perspective scale')
        result[round(math.degrees(2*math.atan2(1,scale)),3)] += 1
    return result


def eye(frame):
    """Dominant upper screen inverse-view translation, in world units."""
    records = draws(frame)
    words = 16+216*len(records)
    count = struct.unpack_from('<I',frame,words)[0]
    centers = Counter()
    for d in records:
        flags = struct.unpack_from('<I',d,124)[0]
        if flags&0x10000001 != 0x10000001 or struct.unpack_from('<I',d,136)[0]:
            continue
        # port/frame.hpp stores 144 material words followed by optional
        # lighting (44 words). The scene palette address is one-based.
        material = ((flags>>2)&0x3ffffff)-145-44*(flags>>31)
        if material < 0 or material+144>count:
            raise ValueError('material outside the capture')
        view = struct.unpack_from('<12f',frame,words+4+4*(material+12))
        if not all(map(math.isfinite,view)):
            raise ValueError('non-finite view matrix')
        if any(view):
            centers[tuple(round(v,3) for v in view[3::4])] += 1
    return centers.most_common(1)[0][0] if centers else None


def report_camera(reference,trial,frames):
    print('frame,reference_x,reference_y,reference_z,trial_x,trial_y,trial_z,distance')
    for n in frames:
        file = f'frame-{n}.bin'
        a,b = [eye(load(path/file)) for path in (reference,trial)]
        if a and b:
            print(n,*a,*b,round(math.dist(a,b),3),sep=',')


def check_field(folder, frames, degrees, tolerance=.1):
    for n in frames:
        data = load(folder/f'frame-{n}.bin')
        counts = lenses(data)
        if not counts or abs(counts.most_common(1)[0][0]-degrees)>tolerance:
            raise ValueError(f'jump lens at {n} deviated from {degrees} degrees {counts}')
        print(n, 'field lens', dict(counts))


def hud_vertices(a,b):
    """Only XY in the upper UI vertex stream may move with the two sliders."""
    records = draws(a)
    start = 16+216*len(records)
    start += 4+4*struct.unpack_from('<I',a,start)[0]
    count = struct.unpack_from('<I',a,start)[0]
    start += 4
    stop = start+56*count
    if a[:start] != b[:start] or a[stop:] != b[stop:] or len(a)!=len(b):
        raise ValueError('HUD scaling changed non-vertex data')
    allowed = set()
    for rec in records:
        flags,first,n,screen = struct.unpack_from('<4I',rec,124)
        if not screen and not flags&1 and first+n<=count:
            allowed.update(range(first,first+n))
    moved=0
    for i in range(count):
        j=start+56*i
        if a[j:j+56]==b[j:j+56]:
            continue
        if i not in allowed or a[j+8:j+56]!=b[j+8:j+56]:
            raise ValueError(f'unexpected vertex change at {i}')
        moved+=1
    return moved


def check_projection(a,b,allow_hud=False):
    """Only the focal lengths and optional upper HUD XY can change."""
    before,after=draws(a),draws(b)
    if len(before)!=len(after):
        raise ValueError('camera changed draw count')
    restored=bytearray(b)
    changed=0
    for i,(left,right) in enumerate(zip(before,after)):
        if left==right:
            continue
        if struct.unpack_from('<I',left,136)[0] or struct.unpack_from('<f',left,56)[0]!=-1:
            raise ValueError(f'changed non-gameplay draw {i}')
        y,x=struct.unpack_from('<f8xf',right,4)
        old=struct.unpack_from('<f',left,4)[0]
        if not (0<y<old and math.isclose(x,-.6*y,rel_tol=.0006)):
            raise ValueError(f'invalid projection at {i}')
        for j in (4,16):
            start=16+216*i+j
            restored[start:start+4]=a[start:start+4]
        changed+=1
    if allow_hud:
        moved=hud_vertices(a,restored)
    elif a!=restored:
        raise ValueError('camera changed non-projection data')
    else:
        moved=0
    return changed,moved


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('reference',type=Path)
    parser.add_argument('trial',type=Path)
    parser.add_argument('--end',type=int,required=True)
    parser.add_argument('--camera-csv',action='store_true',
                        help='report camera positions only, even for a failed route')
    parser.add_argument('--fov',type=int,choices=range(46,71),default=65,metavar='46..70',
                        help='expected widened gameplay angle')
    parser.add_argument('--mode',choices=['lens','hud','goron','warp','native','combined'],default='lens')
    args = parser.parse_args()
    # The full camera/HUD replay also records intermediate poses. Compare
    # every reference sample even if the trial omitted a capture.
    source = args.reference if args.mode=='combined' else args.trial
    frames = sorted({int(p.name.split('.')[0][6:]) for p in source.glob('frame-*.bin*')
                     if p.name.endswith(('.bin','.bin.gz'))})
    frames=[n for n in frames if n<=args.end]
    if not frames:
        raise ValueError('no captures')
    if args.camera_csv:
        report_camera(args.reference,args.trial,frames)
        return
    events(args.reference,args.trial,args.end,True)
    protected = {'combined':{320,742,1353,1437},'lens':{320,742,1353,1437},'goron':{775,815,847,905,931},
                 'warp':{838,949,1006,1030,1070,*range(1090,1241,10),
                         1330,1370,1400,1420,1440,*range(1445,1460)},'hud':{320},
                 'native':set(frames)}[args.mode]
    if not protected.issubset(frames):
        raise ValueError(f'missing control frames {protected.difference(frames)}')
    changed = 0
    for n in frames:
        filename = f'frame-{n}.bin'
        a,b = load(args.reference/filename),load(args.trial/filename)
        if a == b:
            print(n,'identical')
            continue
        if args.mode=='native' or n==320:
            raise ValueError(f'protected frame {n} changed')
        if args.mode=='hud':
            count = hud_vertices(a,b)
            print(n,'upper UI vertices moved',count)
            changed += bool(count)
        else:
            check_projection(a,b,allow_hud=args.mode=='combined')
            before,after=lenses(a),lenses(b)
            if n in protected and before!=after:
                raise ValueError(f'protected lens {n} changed {before} to {after}')
            if n==665 and not (before and after and abs(after.most_common(1)[0][0]-args.fov)<.3):
                raise ValueError(f'expected the {args.fov}-degree gameplay lens')
            print(n,'lenses',dict(before),'to',dict(after))
            changed += before!=after
    if not changed and args.mode != 'native':
        raise ValueError('no changed draw records')
    print(len(frames),'captures,',changed,'with changed lens or HUD')


if __name__=='__main__':
    main()
