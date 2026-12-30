from pathlib import Path
import sys,struct,os
b=(Path(os.environ['D'])/os.environ.get('TRACE_FILE','initial.bin')).read_bytes()
base=0x100000
def word(i):return struct.unpack_from('<I',b,i-base)[0]
targets=set(int(q,16) for q in sys.argv[1:])
refs={a:[] for a in targets}
for i in range(base,min(0x61cfb4,len(b)+base),4):
    w=word(i)
    if w&0xf7f0000==0x51f0000:
        j=i+8+(w&4095)*(1 if w&0x800000 else -1)
        if j>=base and j+4<=len(b)+base and word(j) in targets:refs[word(j)].append(i)
for q,ls in refs.items():print(hex(q),len(ls),' '.join('%x'%i for i in ls[:55]))
