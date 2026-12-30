# SPDX-License-Identifier: GPL-2.0-or-later
"""Build and run the US Rev 1 startup diagnostic locally. No JIT or network."""
import argparse
from concurrent.futures import ThreadPoolExecutor
import hashlib
import os
from pathlib import Path
import subprocess
import tempfile
from cartridge import application,check,romfs_extent
from initializers import ROOT,TEXT_SHA,edges_for
from compile import translate

# Verified callback and worker entry addresses. Other indirect transfers can only
# reach compiled symbols. The ABI reports the missing PC instead of interpreting.
ROOTS=(0x43508c,0x4350a8,0x43509c,0x422ce0,0x4350d4,0x43512c,0x447f48,0x41bb70,0x4220c8,0x4220d8,0x4220e4,0x41be2c,0x3ffe10,0x3ffec0,0x40cd9c,0x3ffd8c,0x3ffdd0,0x3fff90,0x41e61c,0x3fd474,0x3fd27c,0x3fd704,0x3fd6e4,0x2a8bdc,0x381434,0x44d958,0x470670,0x401c00,0x415ae4,0x415bb0,0x454064,0x483898,0x4855f8,0x47da78,0x3ffb80,0x3ffadc,0x40cd80,0x3ffab0,0x3ffb7c,0x40987c,0x409840,0x3fc134,0x3fc218,0x3fc0e8,0x409854,0x408728,0x41056c,0x40d4c8,0x416e18,0x41a6bc,0x3f96bc,0x3f9680,0x3fbba8,0x3fe374,0x415b24,0x3fd444,0x418b10,0x415b68,0x3fd420,0x3ffd60,0x4000a0,0x3fffb8,0x434f24,0x44e05c,0x435140,0x4351b8,0x4352f0,0x449238,0x4482f8,0x448308,0x40bd40,0x41089c,0x44841c)
SERVICES=(1,3,8,9,10,20,23,24,25,31,32,33,34,35,37,39,40,45,50,53,56,58,60)


def build(image,work,jobs,ndk):
    title,base,length,data=application(image)
    text=data[:length]
    check(title==0x0004000000033500 and base==0x100000 and
          hashlib.sha256(text).hexdigest()==TEXT_SHA,'unrecognized executable layout')
    parts=[]
    def emit(source):
        dest=work/f'unit{len(parts)}.cpp'
        dest.write_text(source)
        parts.append(dest)
    translate(text,base,base,SERVICES,edges_for(text,base),chunks=emit,
              shared_tails=True,linked_calls=True,extra_entries=ROOTS)
    print(f'{length} verified text bytes, {len(parts)} native compilation units',flush=True)
    compiler=os.environ.get('CXX','g++')
    if ndk:
        compiler=ndk/'toolchains/llvm/prebuilt/linux-x86_64/bin/aarch64-linux-android26-clang++'
    def compile_one(src):
        obj=src.with_suffix('.o')
        subprocess.run([compiler,'-I',ROOT,'-std=c++20','-O0','-pthread','-c',src,'-o',obj],check=True)
        return obj
    with ThreadPoolExecutor(max_workers=jobs) as pool:
        objects=list(pool.map(compile_one,parts))
    exe=work/'startup'
    subprocess.run([compiler,'-std=c++20','-pthread',*objects,ROOT/'startup_host.cpp',
                    *(['-static-libstdc++'] if ndk else []),'-o',exe],check=True)
    if ndk:
        print('Android ARM64 diagnostic linked. Device execution was not tested.')
        return
    # A stopped host call remains a nonzero exit; never count it as a game boot.
    result=subprocess.run([exe,image,*map(str,romfs_extent(image))],input=data,timeout=30)
    raise SystemExit(result.returncode)


if __name__=='__main__':
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('image',type=Path)
    parser.add_argument('--jobs',type=int,default=2)
    parser.add_argument('--ndk',type=Path,help='Cross-link check only, using a Linux Android NDK')
    args=parser.parse_args()
    with tempfile.TemporaryDirectory() as scratch:
        build(args.image,Path(scratch),args.jobs,args.ndk)
