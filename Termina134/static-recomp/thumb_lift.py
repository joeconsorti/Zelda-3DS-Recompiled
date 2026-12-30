from capstone import Cs,CS_ARCH_ARM,CS_MODE_THUMB
from pathlib import Path
from struct import unpack_from,pack_into
import os,subprocess,tempfile,re
def translate(text,out):
    base=0x100000
    word=lambda addr:unpack_from('<I',text,addr-base)[0]
    thumb=Cs(CS_ARCH_ARM,CS_MODE_THUMB);thumb.detail=True
    roots={pc:0x102db4 for pc in range(base,base+len(text),4) if word(pc)==(0xfa000000|(((0x102db4-pc-8)//4)&0xffffff))}
    roots[0x103ee4]=0x100048
    # Recognize direct calls by decoded BLX destination (including H).
    # Keep the original game image intact. These are compiler edges only.
    # The two-byte-aligned array copy helper is distinct from the
    # constructor at 1007b0. All three callers need its real callback.
    # Include the bounded narrow and UTF-16 helpers and formatter too.
    helpers = {0x1000c8, 0x10016a, 0x10017c, 0x100240, 0x10030c, 0x100358,
               0x100380, 0x10039c, 0x10048a, 0x100510, 0x1005ac, 0x100620,
               0x10065e, 0x100784, 0x1007d2, 0x100800, 0x10099c, 0x1009b8,
               0x3028d8}
    import struct
    for pc,(op,) in zip(range(base,base+len(text),4),struct.iter_unpack('<I',text)):
        if op>>25!=125:continue
        off=op&0xffffff
        if off&0x800000:off-=1<<24
        dest=pc+8+off*4+((op>>23)&2)
        if dest in helpers:roots[pc]=dest
    todo=list(roots.values())+[0x1024f0,0x103700,0x30278c,0x1032bc,0x102c6e,0x102876,0x10287a,0x103a0c,0x103304,0x1026e0,0x100540,0x2ff220,0x300130]
    # 100810 builds the bounded formatter output callback in r3.
    # It is reached indirectly through BLX r2 at 2ff4de.
    todo.append(0x100a3c)
    # ARM veneers preserve LR and switch to a Thumb body at PC+8.
    # Redirect the BX itself, keeping the original IP visible to the body.
    pattern=bytes.fromhex('01c08fe21cff2fe1')
    veneers=[base+m.start()+8 for m in re.finditer(pattern,text)
             if m.start()%4==0 and base+m.start()+8!=0x1007b0]
    todo.extend(veneers)
    # The SDK formatter also uses A32 tail veneers of the form
    # LDR pc,[pc,#-4] / .word thumb_target|1. These are indirect calls,
    # so the BLX scan cannot find their bodies. Preserve the caller's LR.
    literal_veneers={}
    for match in re.finditer(bytes.fromhex('04f01fe5'),text):
        off=match.start()
        if off%4 or off+8>len(text):continue
        target=word(base+off+4)
        if target&1 and base<target<base+len(text):
            literal_veneers[base+off]=target-1
    todo.extend(literal_veneers.values())
    code={}
    while todo:
        pc=todo.pop()
        if pc in code:continue
        assert base<=pc<base+len(text)-1
        ins=next(thumb.disasm(text[pc-base:pc-base+4],pc,1))
        m,a=ins.mnemonic,ins.op_str
        stop=m in ('b','bx') or (m=='pop' and 'pc' in a)
        if m.startswith('b') and a.startswith('#'):
            dest=int(a[1:],0)
            if m=='blx':
                assert dest%4==0
                m,a='.word',hex(0xf0000000+dest)
            else:
                todo.append(dest)
                a=f'L{dest:x}'
        elif m=='ldr' and '[pc' in a:
            src=((pc+4)&~3)+ins.operands[1].mem.disp
            a=a.split(',')[0]+', ='+hex(word(src))
        elif m=='adr':
            m,a='ldr',a.split(',')[0]+', ='+hex(((pc+4)&~3)+int(a.split('#')[1],0))
        elif m=="add" and a.endswith(", pc"):
            reg=a.split(",")[0];m="ldr";a=f"ip, ={pc+4}\nadd {reg}, {reg}, ip"
        elif 'pc' in a and m!='pop':raise ValueError((hex(pc),m,a))
        if not stop:todo.append(pc+ins.size)
        code[pc]=(m+' '+a,pc+ins.size,stop)
    lines=['.syntax unified','.arm']
    prev=None
    for n,(pc,(op,end,stop)) in enumerate(sorted(code.items())):
        if prev is not None:assert prev==pc
        if n and n%200==0:lines+=['b 1f','.ltorg','1:']
        lines.append(f'L{pc:x}: {op}')
        prev=None if stop else end
    lines+=['.ltorg']+[f'.word L{p:x} - .text' for p in code]
    tools=Path(os.environ['ANDROID_NDK_HOME'])/'toolchains/llvm/prebuilt/linux-x86_64/bin'
    with tempfile.TemporaryDirectory(dir='/dev/shm') as d:
        subprocess.run([tools/'clang','-target','armv6k-none-eabi','-x','assembler','-c','-','-o','a.o'],input='\n'.join(lines)+'\n',text=True,cwd=d,check=True)
        subprocess.run([tools/"ld.lld","-Ttext=0","--entry=0","a.o","-o","a.elf"],cwd=d,check=True)
        subprocess.run([tools/'llvm-objcopy','-O','binary','-j','.text','a.elf','a.bin'],cwd=d,check=True)
        blob=Path(d,'a.bin').read_bytes()
    start=base+len(out)
    def branch(pc,target):
        return 0xeb000000|(((target-pc-8)//4)&0xffffff)
    table={p:start+unpack_from('<I',blob,4*(n-len(code)))[0] for n,p in enumerate(code)}
    for dest in veneers:
        pack_into('<I',out,dest-base-4,branch(dest-4,table[dest])-0x1000000)
    for pc,target in roots.items():
        assert word(pc)==(branch(pc,target)&0xffffff)|0xfa000000|((target&2)<<23)
        pack_into('<I',out,pc-base,branch(pc,table[target]))
    for i in range(0,len(blob)-4*len(code),4):
        op=unpack_from('<I',blob,i)[0]
        if 0xf0100000<=op<0xf0620000:op=branch(start+i,op&0xffffff)
        out.extend(op.to_bytes(4,'little'))
    translate.table=table
    print('Thumb instructions',len(code))
