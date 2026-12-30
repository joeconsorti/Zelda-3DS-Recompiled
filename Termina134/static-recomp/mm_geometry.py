# SPDX-License-Identifier: GPL-2.0-or-later
"""Compile immutable CMB10 geometry and sampled images into a private sidecar."""
import ctypes as ct
import mmap
from pathlib import Path
import struct
from mm_materials import models, word, half, check, m
import mm_meadow


def compile_scene(path, directory, library):
    lib = ct.CDLL(str(Path(library).resolve()))
    ptr, u = ct.c_void_p, ct.c_uint32
    lib.convertIndexed.argtypes = [ptr,u,u,u,u,ptr,ptr,u]
    lib.mmTexture.argtypes = [ptr,u,u,u,u,ptr]
    verts = ct.create_string_buffer(65536*56)
    indices = ct.create_string_buffer(65536*2)
    rgba = ct.create_string_buffer(1024*1024*4)
    entries, geometry, textures, seen = [], [], [], {}
    with path.open('rb') as src, mmap.mmap(src.fileno(),0,access=mmap.ACCESS_COPY) as data, \
            (directory/'scene.tmp').open('wb') as out:
        base = ct.addressof(ct.c_char.from_buffer(data))
        out.write(b'MM10GPU1'+bytes(24))
        for c, size in models(data):
            def read(offset):
                check(c <= offset <= c+size-4, 'CMB offset')
                return word(data,offset)
            def short(offset):
                check(c <= offset <= c+size-2, 'CMB short')
                return half(data,offset)
            # Live headers are immutable even after uploads release their planes.
            entries.append((m.fingerprint(data[c:c+76]), c,size))
            t = c+read(c+48)
            limit = c+read(c+52)
            check(t+12+36*read(t+8) <= limit, 'texture table')
            for info in range(t+12,t+12+36*read(t+8),36):
                sz,levels,dims,fmt,relative = struct.unpack_from('<5I',data,info)
                w,h = dims&65535,dims>>16
                levels &= 65535
                a = c+read(c+68)+relative
                check(c <= a and a+sz <= c+size and 1 <= levels <= 16, 'texture span')
                key = (dims,fmt,levels,data[a:a+sz])
                if key not in seen:
                    start = out.tell()
                    end = a+sz
                    for k in range(levels):
                        wc,hc = w>>k,h>>k
                        if min(wc,hc)<8:
                            break
                        length = lib.mmTexture(base+a,end-a,wc,hc,fmt,rgba)
                        check(length > 0, f'texture {info:x} level {k}')
                        out.write(rgba[:wc*hc*4])
                        a += length
                    seen[key] = (start,(out.tell()-start)//4)
                textures.append((info,*seen[key]))
            shapes = limit+read(limit+12)
            check(data[shapes:shapes+4] == b'shp ', 'shape list')
            for j in range(read(shapes+8)):
                p = shapes+short(shapes+16+2*j)
                check(data[p:p+4]==b'sepd','shape')
                for g in range(short(p+8)):
                    group = p+short(p+292+2*g)
                    check(data[group:group+4]==b'prms','primitive group')
                    for k in range(read(group+8)):
                        pr = group+short(group+20+2*k)
                        check(data[pr:pr+4]==b'prm ','primitive')
                        for q in range(read(pr+8)):
                            b = pr+16+8*q
                            fmt,count,offset = short(b),short(b+4),short(b+6)*2
                            check(fmt in (0x1401,0x1403) and count%3==0, 'indices')
                            n = lib.convertIndexed(base+c,size,p-c,offset,count,verts,indices,1 if fmt==0x1401 else 2)
                            check(0 < n <= count, f'primitive {c:x} shape {p-c:x} group {g} span {offset} count {count}')
                            geometry.append((b,out.tell(),n,count))
                            out.write(verts[:n*56])
                            out.write(indices[:count*2])
                            out.write(bytes((-out.tell())%4))
        out.write(bytes((-out.tell())%8))
        location = out.tell()
        for rows,fmt in ((entries,'<QII'),(geometry,'<4I'),(textures,'<3I')):
            for row in sorted(rows):
                out.write(struct.pack(fmt,*row))
        length = out.tell()
        out.seek(8)
        out.write(struct.pack('<6I',length,location,len(entries),len(geometry),len(textures),len(data)))
    (directory/'scene.tmp').replace(directory/'scene.bin')
    return dict(meadow=mm_meadow.generate(path, directory),
                models=len(entries),primitives=len(geometry),vertices=sum(e[2] for e in geometry),
                indices=sum(e[3] for e in geometry),textures=len(textures),unique=len(seen),bytes=length)
