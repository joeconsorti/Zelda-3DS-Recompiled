# SPDX-License-Identifier: GPL-2.0-or-later
"""Rebuild the title-specific portion of the Vulkan renderer from a private import.

The only inputs required at player import time are the verified program image,
pack, this project's Python generators, GLSL source and a local compiler.
The bundled shader directory supplies only the shared handwritten stages.
"""
from pathlib import Path
import ctypes
import hashlib
import os
import re
import struct
import tempfile
from collections import Counter

TABLES = ('material_index','material_keys','material_states','material_shaders',
          'simple_materials','ui_materials','material_routes','mm_curves','scene_groups')
MAGIC = b'Z3DR\x01\0\0\0'
FORMATS = ('<IHBxH2x','<QIHBxH6x','<8B','<H','<B','<QIB3x','<II','<I','<I')


def generate(folder, data, moon, pc, template, filt=None):
    import materials as m
    # Never copy the archive. Only stage the small executable image and
    # the authored shader template under the importer's private temp path.
    (folder/'initial.bin').write_bytes((data/'initial.bin').read_bytes())
    (folder/'render').mkdir()
    (folder/'render/ui.frag').write_text(template,encoding='utf8')
    shaders={}
    saved=m.PORT
    m.PORT=folder
    try:
        if moon:
            import mm_materials as mm
            def models(pack, curves):
                yield from mm.entries(pack, curves)
                with (folder/'mm_curves.inc').open('w') as out:
                    for keys,scale in curves:
                        values=list(mm.samples(keys,scale))
                        out.write(''.join(f'{a+(b<<16)}u,' for a,b in zip(values[::2],values[1::2]))+'\n')
            stats=m.generate(folder,shaders,data/'pack',models=models,interfaces=mm.interfaces,cmb10=True)
        else:
            counts=Counter()
            original=m.scene_formula
            def record(stages):
                code=original(stages)
                counts[code]+=1
                return code
            if pc:m.scene_formula=record
            try:
                stats=m.generate(folder,shaders,data/'assets.pack')
            finally:
                m.scene_formula=original
            if pc:
                cluster(folder,template,filt,stats,counts,shaders)
        return shaders
    finally:
        m.PORT=saved


def cluster(folder,template,filt,stats,counts,shaders):
    # Preserve the Windows scene grouping order, including stable ties.
    base=template.replace('#version 450','#version 450\n#define SARIA_SCENE_ONLY 1')
    before,after=base.split('// Compiled distribution curves')
    full=(folder/'material-0.frag').read_text()
    if not full.startswith(before):raise ValueError('unexpected scene template')
    base=full[:full.index(after[:32],len(before))]+after
    base=base[:base.index('vec4 sampleMip(')]+filt+base[base.index('#ifdef MM3D_RENDERER',base.index('vec4 filtered(')):]
    a=base.index('#ifndef SARIA_SIMPLE',base.index('vec4 sampleLayer('))
    base=base[:a]+base[base.index('#endif',a)+6:]
    groups=[0]*(stats['functions']+1)
    programs={code:i+1 for i,code in enumerate(counts)}
    codes=sorted(counts,key=lambda code:-counts[code])
    names=[]
    for i in range(0,len(codes),12):
        cases=[]
        for code in codes[i:i+12]:
            key=programs[code]
            groups[key]=len(names)+2
            cases.append(f'case {key}u:\n{code}\nreturn prev;')
        name='pc/%d.frag'%len(names)
        path=folder/('pc-%d.frag'%len(names))
        names.append(name)
        path.write_text(base.replace('// Compiled material functions','\n'.join(cases)))
        shaders[name]=path
    (folder/'scene_groups.inc').write_text('static constexpr U pcGroup[]={'+','.join(map(str,groups))+'};\n'+
        'static constexpr const char* pcShader[]={'+','.join('"'+n+'"' for n in names)+'};\n')


def packed(folder):
    for name,fmt in zip(TABLES,FORMATS):
        path=folder/(name+'.inc')
        if not path.exists():continue
        text=path.read_text()
        if name=='scene_groups':text=text.splitlines()[0]
        nums=[int(n) for n in re.findall(r'\d+',text)]
        record=struct.Struct(fmt)
        width=len(record.unpack(bytes(record.size)))
        if not nums or len(nums)%width:raise ValueError('invalid renderer table '+name)
        yield name,b''.join(record.pack(*nums[i:i+width]) for i in range(0,len(nums),width))


class Compiler:
    def __init__(self,path):
        self.call=ctypes.CDLL(str(path)).compile_fragment
        self.call.argtypes=[ctypes.c_char_p,ctypes.c_int,ctypes.c_void_p,ctypes.c_int,ctypes.c_void_p,ctypes.c_int]
        self.call.restype=ctypes.c_int
        self.out=ctypes.create_string_buffer(2<<20)
        self.log=ctypes.create_string_buffer(8192)
    def __call__(self,path,optimize):
        self.log.value=b''
        n=self.call(path.read_bytes(),optimize,self.out,len(self.out),self.log,len(self.log))
        if n<=0:raise ValueError(f'Fragment compiler error {n} in {path.name}: {self.log.value!r}')
        return self.out[:n]


def emit(folder,shaders,moon,compiler,write):
    for name,content in packed(folder):write(name,content)
    for name,path in sorted(shaders.items()):
        blob=compiler(path,not moon)
        if len(blob)<20 or len(blob)%4 or blob[:4]!=b'\x03\x02\x23\x07':
            raise ValueError('invalid fragment module '+name)
        write(name,blob)


def cache(data,moon,pc,template,filt,library,expected):
    data=Path(data)
    with tempfile.TemporaryDirectory(dir=data) as tmp:
        folder=Path(tmp)
        shaders=generate(folder,data,moon,pc,template,filt)
        target=folder/'renderer.bin'
        digest=hashlib.sha256()
        with target.open('wb') as out:
            def append(raw):
                out.write(raw)
                digest.update(raw)
            def write(name,content):
                key=name.encode('ascii')
                if len(key)>63:raise ValueError('renderer key too long')
                append(struct.pack('<64sI',key,len(content)))
                append(content)
            append(MAGIC)
            emit(folder,shaders,moon,Compiler(library),write)
            out.flush()
            os.fsync(out.fileno())
        if digest.hexdigest()!=expected:raise ValueError('Local renderer did not reproduce the verified release')
        os.replace(target,data/'renderer.bin')


# Digests of the complete local records, including order and padding. These
# identify the supported renderer ABI. Never derive a pin from writable data.
EXPECTED = {
    'mm': 'f82f64eb293507505d9412e32cb16f27b23cc52026e25547206beee096dbabe3',
    'oot': '950b2c543531d31eef675dda53e78d77aa657544fe82580dea92e3da0189f9cb',
    'oot-win': 'b55e9dd6ac3d5de7d472fa3abb2d202d68dddf225c91e41bbed36295bcd4e706',
}


def ensure(directory, libs, game):
    """Run on the import worker after the app validates the title and data."""
    import renderer_sources as src
    root=Path(directory).resolve()
    moon=game=='mm'
    pc=game=='oot-win'
    if src.GAME!=game:raise ValueError('Wrong renderer package')
    target=root/'renderer.bin'
    expected=EXPECTED[game]
    if target.is_file() and 8<target.stat().st_size<=32*1024*1024:
        if hashlib.sha256(target.read_bytes()).hexdigest()==expected:
            return
    library=Path(libs)/('localglsl.dll' if os.name=='nt' else 'liblocalglsl.so')
    cache(root,moon,pc,src.UI,src.FILTER,library,expected)
