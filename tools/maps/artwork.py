# SPDX-License-Identifier: GPL-2.0-or-later
"""Identify stale map copies in package members, including launcher resources."""
from hashlib import sha256

# File size and digest are sufficient. No copy of the old illustration is needed.
RETIRED = (
    (b'\x89PNG\r\n\x1a\n',12207846,'21654fcde1e98888a0889405d6facb3307066e266f72812c9eaecf9b1c8c54b5'),
    (b'\xff\xd8\xff',850625,'21b92b3cf3abeeeaa2933ea220ca016222344d99939ef0e5f0d40fa16d5417ea'),
)
HYRULE='2642e9c28c038c921a3bfc5c1eaffd8a102a6eefa57ad58bb01fafd6aef41692'


def check_artwork(members,expected,path):
    count=0
    for name,blob in members:
        for prefix,size,digest in RETIRED:
            # Search at image boundaries, including embedded PE resources.
            if len(blob)<size:continue
            pos=blob.find(prefix)
            while pos>=0 and pos+size<=len(blob):
                if sha256(memoryview(blob)[pos:pos+size]).hexdigest()==digest:
                    raise ValueError(f'Retired map in {name}')
                pos=blob.find(prefix,pos+len(prefix))
        if len(blob)>=len(expected):
            copies=blob.count(expected)
            if copies and name!=path:raise ValueError(f'Unexpected map in {name}')
            count+=copies
    if count!=1:raise ValueError(f'Expected one copy of {path}, got {count}')
