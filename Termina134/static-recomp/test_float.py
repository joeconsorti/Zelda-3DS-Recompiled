# SPDX-License-Identifier: GPL-2.0-or-later
from pathlib import Path
import os
import struct
import subprocess
import tempfile
from compile import translate

root=Path(__file__).resolve().parent
# VMOV into s0/s1, add into s2, compare s2 to zero and copy NZCV.
image=struct.pack('<7I',0xee000a10,0xee001a90,0xee301a20,0xeeb51a40,
                  0xeef1fa10,0xee112a10,0xe12fff1e)
with tempfile.TemporaryDirectory() as tmp:
    d=Path(tmp)
    (d/'fp.cpp').write_text(translate(image,0x1000,0x1000))
    (d/'fp.bin').write_bytes(image)
    (d/'test.cpp').write_text("""
#include "runtime.hpp"
#include <cassert>
#include <bit>
using namespace saria;
int main() {
    for (auto i=-128;i<=128;++i) {
        Context c{};
        c.remaining=7;
        c.r[0]=std::bit_cast<U>(float(i));
        c.r[1]=std::bit_cast<U>(0.0f);
        assert(saria_run(&c)==ok);
        assert(c.r[2]==c.r[0]);
        assert(c.flags==(i<0?0x80000000u:i==0?0x60000000u:0x20000000u));
    }
    Context nan{};
    nan.remaining=7;
    nan.r[0]=0x7fc00000;
    assert(saria_run(&nan)==ok && nan.flags==0x30000000);
    assert(fp_truncate<true>(1e30)==0x7fffffff);
    assert(fp_truncate<true>(-1e30)==0x80000000);
    assert(fp_truncate<false>(-10)==0);
    assert(fp_truncate<false>(1e30)==0xffffffffu);
}
""")
    subprocess.run([os.environ.get('CXX','g++'),'-std=c++20','-O2','-Wall','-Wextra','-Werror',
                    '-I',root,d/'test.cpp',d/'fp.cpp','-o',d/'test'],check=True)
    subprocess.run([d/'test'],check=True)
    if 'ANDROID_NDK_HOME' in os.environ:
        subprocess.run(['bash',root/'android.sh',d/'fp.bin',d/'libfp.so','--base','0x1000',
                        '--entry','0x1000'],check=True)
    print('Floating-point comparisons, NaN and saturating conversions passed')
