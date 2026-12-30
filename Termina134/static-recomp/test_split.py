# SPDX-License-Identifier: GPL-2.0-or-later
"""Check static linkage across many original functions and several translation units."""
from pathlib import Path
import os
import struct
import subprocess
import tempfile
from compile import translate

root = Path(__file__).resolve().parent
count = 512
# Generate a root with 512 direct calls. Each child adds its own byte to r0.
words = [0xe92d4010]
for i in range(count):
    child = 2+count+2*i
    words.append(0xeb000000 | (child-len(words)-2))
words.append(0xe8bd8010)
for i in range(count):
    words.extend([0xe2800000 | (i&255), 0xe12fff1e])
image = struct.pack(f'<{len(words)}I', *words)
sources = []
translate(image,0x1000,0x1000,chunks=sources.append,chunk_size=128)
assert len(sources)==9
assert sum(s.count('extern "C" Status saria_run') for s in sources)==1
assert all('namespace generated' in s for s in sources)
with tempfile.TemporaryDirectory() as tmp:
    path = Path(tmp)
    (path/'calls.bin').write_bytes(image)
    subprocess.run(['python3',root/'compile.py',path/'calls.bin',path/'units','--base','0x1000',
                    '--entry','0x1000','--split','128'], check=True)
    parts=sorted((path/'units').glob('*.cpp'))
    assert [p.read_text() for p in parts]==sources
    (path/'main.cpp').write_text("""
#include "runtime.hpp"
#include <cassert>
int main() {
    saria::Context c{};
    unsigned char stack[64]{};
    c.ram=stack;
    c.base=0x8000;
    c.size=sizeof(stack);
    c.r[13]=0x8040;
    c.r[14]=0xf000;
    c.remaining=1538;
    assert(saria::saria_run(&c)==saria::ok);
    assert(c.r[0]==65280 && c.remaining==0 && c.r[13]==0x8040);
}
""")
    subprocess.run([os.environ.get('CXX','g++'),'-std=c++20','-O2','-Wall','-Wextra','-Werror',
                    '-I',root,*parts,path/'main.cpp','-o',path/'verify'],check=True)
    subprocess.run([path/'verify'],check=True)
    print('513 functions across nine units linked and executed')
    if 'ANDROID_NDK_HOME' in os.environ:
        subprocess.run(['bash',root/'android.sh',path/'calls.bin',path/'libcalls.so',
                        '--base','0x1000','--entry','0x1000'],
                       env={**os.environ,'SARIA_WORDS_PER_UNIT':'128'},check=True)
