from pathlib import Path
import sys,struct,os
from capstone import *
b=(Path(os.environ['D'])/os.environ.get('TRACE_FILE','initial.bin')).read_bytes()
def word(p):return struct.unpack_from('<I',b,p-0x100000)[0]
for q in sys.argv[1:]:
    op,_,count=q.partition(':')
    if op.startswith('x'):
        a=int(op[1:],16)
        print('callers',hex(a),[hex(i) for i in range(0x100000,0x61cfb4,4) if word(i)&0xfffffff==0xb000000|(((a-i-8)//4)&0xffffff)][:30])
        continue
    thumb=op.startswith('t')
    p=int(op.lstrip('t'),16)
    for i in Cs(CS_ARCH_ARM,CS_MODE_THUMB if thumb else CS_MODE_ARM).disasm(b[p-0x100000:p-0x100000+4*int(count or 14)],p):
        extra=''
        if i.mnemonic=='ldr' and '[pc, #' in i.op_str:
            a=(i.address+(4 if thumb else 8))&~3
            extra=hex(word(a+int(i.op_str.split('#')[1][:-1],0)))
        print(f'{i.address:x} {i.mnemonic} {i.op_str} {extra}')
