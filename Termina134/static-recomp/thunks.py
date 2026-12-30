from struct import pack,unpack_from,pack_into
def prefix(text):
    # Build a separate compiler input. Game memory retains the original bytes.
    out=bytearray(text)
    def emit(*words):
        p=0x100000+len(out)
        out.extend(pack('<%dI'%len(words),*words))
        return p
    def bl(src,dst):
        assert not ((src|dst)&3) and abs(dst-src)<0x1fffff0
        return 0xeb000000|(((dst-src-8)//4)&0xffffff)
    # Thumb array constructor, preserving r4-r7 and invoking each A32 callback.
    ctor=emit(0xe92d40ff,0xe24dd004,0xe1a04003,0xe1a07002,0xe1a06001,
              0xe1a05000,0xe3560000,0x0a000005,0xe2544001,0x3a000003,
              0xe1a00005,0xe12fff36,0xe0855007,0xeafffff9,0xe59d0004,0xe28dd014,0xe8bd80f0)
    pack_into("<I",out,0x7a8,bl(0x1007a8,ctor)-0x1000000)
    for off in range(0,len(text),4):
        w=unpack_from('<I',text,off)[0]
        if w>>24!=0xfa:continue
        pc=off+0x100000
        if (pc+8+w*4)&0x3ffffff==0x1007b0:pack_into('<I',out,off,bl(pc,ctor))
    # Initializer 0x103271 allocates two null pointers. Its destructor
    # registration routine at 0x303498 is just BX LR in this revision.
    p=emit(0xe92d4010,0xe3a00008)
    q=0x100000+len(out)
    emit(bl(q,0x2ff594),0xe59f4018,0xe5840000,0xe3a01002,0xe5841004,
         0xe3a01000,0xe5801000,0xe5801004,0xe8bd8010,unpack_from('<I',text,0x32a0)[0])
    guard=emit(0xe5901000,0xe3510000,0x13a00000,0x112fff1e,0xe3a01001,0xe5801000,0xe1a00001,0xe12fff1e)
    for off in range(0,len(text),4):
        pc=0x100000+off
        if unpack_from("<I",text,off)[0]==((bl(pc,0x303484)&0xffffff)|0xfa000000):pack_into("<I",out,off,bl(pc,guard))
    return out,p

def lift(text):
    out,p=prefix(text)
    from thumb_lift import translate
    translate(text,out)
    return out,p
