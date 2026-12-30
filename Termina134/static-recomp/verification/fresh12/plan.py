"""Collect ordered pipeline IDs from a private, already composed replay."""
import struct,sys,re
from pathlib import Path
from collections import Counter

tables=Path(sys.argv[1])
simple=list(map(int,(tables/'simple_materials.inc').read_text().strip().strip(',').split(',')))
routes=[tuple(map(int,re.findall(r'\d+',s))) for s in (tables/'material_routes.inc').read_text().splitlines()]
hits=Counter()
for d in sys.argv[2:]:
 for frame in sorted(Path(d).glob("frame-*.bin"),key=lambda p:int(p.stem.split('-')[1])):
    b=frame.read_bytes()
    count=struct.unpack_from('<I',b,12)[0]
    start=20+216*count
    for i in range(count):
        at=16+i*216
        flags=struct.unpack_from('<I',b,at+124)[0]
        mode,ui,_,s=struct.unpack_from('<4I',b,at+152)
        if not flags&1:
            hits[2*ui+((flags>>1)&1)]+=1
            continue
        if flags&(1<<28):
            mat=start+4*(((flags>>2)&0x3ffffff)-1-(44 if flags>>31 else 0)-144)
            code,alpha,frag=struct.unpack_from('<3I',b,mat)
            if simple[code] and alpha==7 and not frag&1 and (s>>8)&3!=3 and (s>>10)&3!=3 and not any(struct.unpack_from('<I',b,mat+4*k)[0] for k in (41,57)):
                mode+=len(routes)
            else:
                while code>routes[mode-6][0]:mode=6+routes[mode-6][1]
        hits[mode+64]+=1
print(','.join(str(i) for i in hits))
print(len(hits),hits.most_common(8))
