# SPDX-License-Identifier: GPL-2.0-or-later
"""Pin the trusted compiler output for a private session build. Never derive pins from an incoming installation."""
from hashlib import sha256
from pathlib import Path
import sys

def generate(prepared, output):
    rows=[]
    # Rev 1 direct runner ABI. Keep the generated pins consistent with
    # mm_session.inc and phone/bridge.S when recompiling a different profile.
    sizes={'entries.bin':1349233*4,'arm64.bin':30238780,
           'initial.bin':5967872,'thumb.txt':137056}
    for name,expected in sizes.items():
        source=prepared/name
        if source.stat().st_size!=expected:
            raise ValueError(f'{name} does not match the Rev 1 session ABI')
        data=source.read_bytes()
        if len(data)!=expected:
            raise ValueError(f'{name} changed while reading')
        rows.append('{"%s", %d, "%s"},'%(name,len(data),sha256(data).hexdigest()))
    output.write_text('\n'.join(rows)+'\n')

if __name__=='__main__':
    generate(Path(sys.argv[1]),Path(sys.argv[2]))
