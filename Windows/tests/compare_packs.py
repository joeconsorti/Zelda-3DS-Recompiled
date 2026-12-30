# SPDX-License-Identifier: GPL-2.0-or-later
"""Local comparison of trusted SARPCK01 builds, reporting no game content."""
import mmap
import struct
import sys
from collections import Counter

def compare(left,right):
    with open(left,'rb') as a, open(right,'rb') as b, \
            mmap.mmap(a.fileno(),0,access=mmap.ACCESS_READ) as x, \
            mmap.mmap(b.fileno(),0,access=mmap.ACCESS_READ) as y:
        magic,count,start = struct.unpack_from('<8sII',x)
        if magic != b'SARPCK01' or x[:start] != y[:start] or len(x)!=len(y):
            raise ValueError('Different directories or sizes')
        changed = Counter()
        differing = 0
        for i in range(count):
            at,n,off,size = struct.unpack_from('<IIQQ',x,16+24*i)
            if x[off:off+size] != y[off:off+size]:
                name = x[at:at+n].decode()
                changed[name.split('/')[0]]+=1
                delta = sum(m!=n for m,n in zip(x[off:off+size],y[off:off+size]))
                differing+=delta
                if changed.total()<=5:
                    print(name,delta,'of',size)
        print(count, 'records, differing bytes:',differing,'changed records:',changed)
        return differing

if __name__ == '__main__':
    sys.exit(int(bool(compare(*sys.argv[1:]))))
