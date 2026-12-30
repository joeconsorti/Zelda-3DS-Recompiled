# SPDX-License-Identifier: GPL-2.0-or-later
"""Translate the supported Thumb subset from a verified local image.

The dispatch index contains addresses only. Keep label spacing and literal
pools identical to the offline assembler so existing cache pins still apply.
"""
from struct import pack_into, unpack_from
BASE=0x100000
END=5361588

def signed(n,bits):
    sign=1<<(bits-1)
    return (n^sign)-sign

def imm(n):
    for r in range(0,32,2):
        v=((n<<r)|(n>>(32-r)))&0xffffffff
        if v<256:
            return (r<<7)|v
    return None

def jump(pc,target,code=0xeb000000):
    return code|(((target-pc-8)//4)&0xffffff)

def compile_thumb(image,dispatch,sites):
    import struct
    from thunks import prefix
    source=image[:END]
    result,_=prefix(source)
    labels={int(a)-1:int(b) for a,b in map(bytes.split,dispatch.splitlines())}
    def get(pc):return unpack_from('<H',source,pc-BASE)[0]
    def word(pc):return unpack_from('<I',source,pc-BASE)[0]
    def put(op):result.extend(struct.pack('<I',op))
    for addr in struct.iter_unpack('<I',sites):
        pc=addr[0]
        op=word(pc)
        if op==0xe12fff1c:
            branch=jump(pc,labels[pc+4],0xea000000)
        else:
            dest=pc+8+signed(op&0xffffff,24)*4+((op>>23)&2)
            branch=jump(pc,labels[dest])
        pack_into('<I',result,pc-BASE,branch)
    pool={}
    def constant(reg,value):
        direct,inverted=imm(value),imm(value^0xffffffff)
        if direct is not None:return 0xe3a00000|reg<<12|direct
        if inverted is not None:return 0xe3e00000|reg<<12|inverted
        pool.setdefault(value,[]).append(len(result))
        return 0xe59f0000|reg<<12
    def flush():
        for v,refs in pool.items():
            for offset in refs:
                displacement=len(result)-offset-8
                op=unpack_from('<I',result,offset)[0]
                if displacement<0:op^=0x800000
                pack_into('<I',result,offset,op|abs(displacement))
            put(v)
        pool.clear()
    for index,(pc,at) in enumerate(sorted(labels.items())):
        if index and index%200==0:
            put(jump(BASE+len(result),at,0xea000000))
            flush()
        if at!=BASE+len(result):
            raise ValueError(f'Bad Thumb layout at {pc:x}, expected {at:x}, got {BASE+len(result):x}')
        x=get(pc)
        k=x>>11
        d,r,m=x&7,x>>3&7,x>>6&7
        n,v=x>>8&7,x&255
        if k<3:
            op=0xe1b00000|d<<12|r|k<<5|((x>>6)&31)<<7
        elif k==3:
            op=(0xe0500000 if x&512 else 0xe0900000)|((x&1024)<<15)|r<<16|d<<12|m
        elif k<8:
            op=(0xe3b00000,0xe3500000,0xe2900000,0xe2500000)[k-4]|v
            if k!=4:op|=n<<16
            if k!=5:op|=n<<12
        elif x<0x4400:
            alu=x>>6&15
            if alu in (2,3,4,7):
                op=0xe1b00010|d<<12|r<<8|((alu-2)&3)<<5|d
            elif alu==9:op=0xe2700000|r<<16|d<<12
            elif alu==13:op=0xe0100090|d<<16|d<<8|r
            else:
                op=0xe0100000|alu<<21|r
                if alu!=15:op|=d<<16
                if alu not in (8,10,11):op|=d<<12
        elif k==8:
            d|=(x>>4)&8
            r=(x>>3)&15
            if n==7:op=(0xe12fff30 if v&128 else 0xe12fff10)|r
            elif n==6:op=0xe1a00000|d<<12|r
            elif n==5:op=0xe1500000|d<<16|r
            else:
                if r==15:
                    put(constant(12,pc+4))
                    r=12
                op=0xe0800000|d<<16|d<<12|r
        elif k in (9,20):
            src=((pc+4)&~3)+4*v
            op=constant(n,word(src) if k==9 else src)
        elif k in (10,11):
            op=(0xe7800000,0xe18000b0,0xe7c00000,0xe19000d0,0xe7900000,0xe19000b0,0xe7d00000,0xe19000f0)[x>>9&7]|r<<16|d<<12|m
        elif k<16:
            op=0xe5800000|((k&1)<<20)|((k&2)<<21)|r<<16|d<<12|((x>>6)&31)*(1 if k>=14 else 4)
        elif k<18:
            off=((x>>6)&31)*2
            op=0xe1c000b0|((k&1)<<20)|r<<16|d<<12|((off&0xf0)<<4)|(off&15)
        elif k<20:op=0xe58d0000|((k&1)<<20)|n<<12|v*4
        elif k==21:op=0xe28d0000|n<<12|imm(v*4)
        elif x>>8==0xb0:op=(0xe24dd000 if v&128 else 0xe28dd000)|imm((v&127)*4)
        elif k in (22,23):
            op=(0xe8bd0000 if k==23 else 0xe92d0000)|v|((x&256)<<(7 if k==23 else 6))
            mask=op&65535
            if mask.bit_count()==1:op=(0xe49d0004 if k==23 else 0xe52d0004)|((mask.bit_length()-1)<<12)
        elif k in (24,25):
            op=0xe8800000|int(not (k==25 and (v&(1<<n))))<<21|((k&1)<<20)|n<<16|v
        elif k in (26,27):
            op=jump(at,labels[pc+4+signed(v,8)*2],(x>>8&15)<<28|0x0a000000)
        elif k==28:op=jump(at,labels[pc+4+signed(x&2047,11)*2],0xea000000)
        elif k==30:
            y=get(pc+2)
            dst=pc+4+signed(x&2047,11)*4096+(y&2047)*2
            op=jump(at,labels[dst] if y&4096 else dst&~3)
        else:raise ValueError('Unsupported Thumb instruction')
        put(op)
    flush()
    return result
