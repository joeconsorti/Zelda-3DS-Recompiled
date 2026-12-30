# SPDX-License-Identifier: GPL-2.0-or-later
"""Synthetic regression tests. No cartridge inputs are used in CI."""
import hashlib
import os
from pathlib import Path
import struct
import subprocess
import tempfile
from cartridge import application,expand
from compile import translate

root=Path(__file__).resolve().parent

def rejects(fn):
    try:
        fn()
    except ValueError:
        return
    raise AssertionError('expected rejection')

assert expand(b'\x00\xf0abc\x10'+struct.pack('<II',0x0800000e,7),21)==b'abc'*7
rejects(lambda: expand(b'\xff'*8,4096))
rejects(lambda: expand(b'\x01\xf0abc\x10'+struct.pack('<II',0x0800000e,7),21))
with tempfile.TemporaryDirectory() as temp:
    work=Path(temp)
    card=bytearray(8192)
    card[256:260]=b'NCSD'
    struct.pack_into('<II',card,288,1,15)
    card[768:772]=b'NCCH'
    card[911]=4
    struct.pack_into('<I',card,896,1024)
    struct.pack_into('<II',card,928,5,9)
    for i,(addr,sz) in enumerate([(4096,1),(8192,0),(8192,0)]):
        struct.pack_into('<III',card,1040+i*16,addr,sz,sz*4096)
    card[864:896]=hashlib.sha256(card[1024:2048]).digest()
    card[3072:3077]=b'.code'
    struct.pack_into('<I',card,3084,4096)
    card[3552:3584]=hashlib.sha256(card[3584:7680]).digest()
    image=work/'synthetic.cci'
    image.write_bytes(card)
    assert application(image)==(0,4096,4096,bytes(4096))
    card[4000]=1
    image.write_bytes(card)
    rejects(lambda: application(image))

    # Save LR, call an explicit function, return. Shared branch tail at 0x1018.
    words=[0xe92d4010,0xe12fff32,0xe8bd8010,0xe2800003,0xea000000,0xe2800005,
           0xe12fff1e,0xe3500002,0xe1a04004,0x379ff100,0xe12fff1e,0x1030,0x1038,
           0xe3a00005,0xe12fff1e,0xe3a00007,0xe12fff1e]
    words.extend([0xee1d0f70,0xe1901f9f,0xe1802f93,0xe1c040d0,0xe1c040f8,0xe12fff1e])
    words.extend([0xeee10a10,0xe6e81012,0xe1600382,0xe10f4000,0xe12fff1e])
    buf=struct.pack('<'+'I'*len(words),*words)
    opts=dict(linked_calls=True,extra_entries=[0x100c,0x1014,0x101c,0x1044,0x105c])
    rejects(lambda:translate(buf,4096,4096,**opts))
    parts=[]
    translate(buf,4096,4096,**opts,shared_tails=True,chunks=parts.append,chunk_size=6)
    sources=[]
    for i,s in enumerate(parts):
        unit=work/f'p{i}.cpp'
        unit.write_text(s)
        sources.append(unit)
    (work/'test.cpp').write_text("""
#include "runtime.hpp"
#include <cassert>
using namespace saria;
int main(){
    unsigned char ram[256]{};
    Context c{};
    c.ram=ram;c.base=4096;c.size=256;c.remaining=500;c.r[13]=4352;
    c.r[2]=0x100c;c.r[14]=0xfffffff0;
    assert(saria_run(&c)==ok && c.r[0]==3);
    c.r[2]=0x1014;
    assert(saria_run(&c)==ok && c.r[0]==8);
    c.r[2]=0x1008;
    assert(saria_run(&c)==bad_target && c.fault_pc==0x1004 && c.missing_target==0x1008);
    U dest=0x1030;
    transfer(c,0x102c,dest,4,false);
    c.r[0]=0;
    assert(saria_start(&c,0x101c)==ok && c.r[0]==5);
    c.tls=0x1080;c.r[3]=123;
    assert(saria_start(&c,0x1044)==ok && c.r[1]==0 && c.r[2]==0 && c.r[4]==123 && ram[136]==123);
    U old=0;
    assert(exclusive(c,c.tls,4,old,0,true));
    transfer(c,c.tls+1,dest,1,false);
    assert(exclusive(c,c.tls,4,old,6,false) && old==1);
    c.r[0]=0x03000000;c.r[2]=400;c.r[3]=3;
    assert(saria_start(&c,0x105c)==ok && c.r[0]==1200 && c.r[1]==255 && (c.r[4]&0x08000000u));
    assert(std::bit_cast<U>(fp_normalize(c,std::bit_cast<float>(1u)))==0u);
    assert(std::bit_cast<U>(fp_normalize(c,std::bit_cast<float>(0x7fc12832u)))==0x7fc00000u);
}
""")
    compiler=os.environ.get('CXX','g++')
    subprocess.run([compiler,'-std=c++20','-O2','-Wall','-Wextra','-Werror','-I',root,
                    *sources,work/'test.cpp','-o',work/'test'],check=True)
    subprocess.run([work/'test'],check=True)
    if 'ANDROID_NDK_HOME' in os.environ:
        ndk=Path(os.environ['ANDROID_NDK_HOME'])
        compiler=ndk/'toolchains/llvm/prebuilt/linux-x86_64/bin/aarch64-linux-android26-clang++'
        subprocess.run([compiler,'-std=c++20','-I',root,*sources,root/'startup_host.cpp',
                        '-static-libstdc++','-o',work/'android-test'],check=True)
    print('Image checks, split indirect calls, thread entries, delayed jump tables, DSP and exclusive memory passed')

with tempfile.TemporaryDirectory() as tmp:
    test=Path(tmp)/'services'
    subprocess.run([os.environ.get('CXX','g++'),'-std=c++20','-pthread',
                    root/'test_services.cpp','-o',test],check=True)
    subprocess.run([test],check=True)
