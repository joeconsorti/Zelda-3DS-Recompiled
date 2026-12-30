# SPDX-License-Identifier: GPL-2.0-or-later
"""Strict local constructor test for the verified US Rev 1 text layout."""
from pathlib import Path
import argparse
import hashlib
import os
import subprocess
import tempfile
import struct
from cartridge import application, check, word
from compile import translate

ROOT=Path(__file__).resolve().parent
TEXT_SHA='22ba4eb51ee4046f140c2af322c6927ce43aa56b409088ac0fbfd3cc9d475f52'


def edges_for(text,base):
    def read(addr):
        check(base<=addr<=base+len(text)-4, 'read outside text')
        return word(text,addr-base)
    init=[(p+read(p)) & 0xffffffff for p in range(0x4c97b8,0x4c99a8,4)]
    check(len(set(init))==124, 'incorrect constructor table')
    # Gather candidates passed as literal arguments to the array constructor.
    # The generated code checks the actual destination on every indirect call.
    callbacks=set()
    for i,(op,) in enumerate(struct.iter_unpack('<I',text)):
        if op & 0xe000000 != 0xa000000 or op >> 28 == 15:
            continue
        pc=base+4*i
        disp=(op & 0xffffff)-((op & 0x800000)<<1)
        if pc+8+4*disp!=0x350820:
            continue
        for p in range(pc-4,max(base-1,pc-92),-4):
            load=read(p)
            if load & 0xfffff000 == 0xe59f1000:
                target=read(p+8+(load&4095))
                if not target%4 and base<=target<base+len(text):
                    callbacks.add(target)
                break
    check(len(callbacks)==60,'unexpected array callback inventory')
    return {0x4c979c:('call',init),0x350848:('call',sorted(callbacks))}


def main():
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('image',type=Path)
    args=parser.parse_args()
    title,base,length,data=application(args.image)
    text=data[:length]
    check(title==0x0004000000033500 and base==0x100000 and
          hashlib.sha256(text).hexdigest()==TEXT_SHA, 'no matching initializer profile')
    edges=edges_for(text,base)
    with tempfile.TemporaryDirectory() as tmp:
        folder=Path(tmp)
        parts=[]
        def save(source):
            part=folder/f'part{len(parts)}.cpp'
            part.write_text(source)
            parts.append(part)
        translate(text,base,0x4c9778,(34,35,39,45,50,53),edges,shared_tails=True,chunks=save)
        print(f'{length} verified text bytes, {len(parts)} generated units',flush=True)
        exe=folder/'check'
        subprocess.run([os.environ.get('CXX','g++'),'-std=c++20','-O1','-I',ROOT,
                        ROOT/'initializer_host.cpp',*parts,'-o',exe],check=True)
        subprocess.run([exe],input=data,timeout=15,check=True)


if __name__=='__main__':
    main()
