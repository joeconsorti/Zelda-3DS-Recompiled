# SPDX-License-Identifier: GPL-2.0-or-later
"""Compare the prepared mesh draw lists in an MM_FLIGHT_WINDOW trace."""
import argparse
from collections import Counter, defaultdict
from pathlib import Path
import struct
import mmap

def names(pack, scene):
    total, end, models, shapes, count, size = struct.unpack_from('<6I', scene, 8)
    start = end + (models+shapes)*16
    if scene[:8] != b'MM10GPU1' or total != len(scene) or size != len(pack) or start+12*count != total:
        raise ValueError("Mismatched prepared scene")
    result = defaultdict(set)
    for at in range(start,total,12):
        header,offset,words = struct.unpack_from('<III',scene,at)
        label = pack[header+20:header+36].split(b'\0')[0].decode('ascii','replace')
        result[(1<<31)|(offset//4)].add(label)
    return result

def report(log, labels):
    draws = defaultdict(Counter)
    for row in log.read_text().splitlines():
        if row.startswith('Mesh '):
            a = row.split()
            frame, texture, count, flags = map(int,a[1:5])
            if texture >> 31:
                draws[frame][texture,count,flags] += 1
    if len(draws)<2:
        raise ValueError("Missing mesh samples")
    for n in sorted(draws):
        if n-1 not in draws:
            continue
        old, new = draws[n-1],draws[n]
        for sign, change in [('+',new-old),('-',old-new)]:
            for (texture,count,flags),amount in change.items():
                print(n,sign+str(amount),hex(texture),count,flags,','.join(sorted(labels[texture]))[:120])

if __name__ == '__main__':
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument('prepared', type=Path)
    p.add_argument('log', type=Path)
    a = p.parse_args()
    with (a.prepared/'pack').open('rb') as f, (a.prepared/'scene.bin').open('rb') as g, \
            mmap.mmap(f.fileno(),0,access=mmap.ACCESS_READ) as pack, \
            mmap.mmap(g.fileno(),0,access=mmap.ACCESS_READ) as scene:
        report(a.log,names(pack,scene))
