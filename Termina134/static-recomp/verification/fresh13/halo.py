# SPDX-License-Identifier: GPL-2.0-or-later
# Run from the project root with PYTHONPATH=., H set to the approved native
# data, D set to the prepared renderer tables and PREVIOUS to the old tables.
import mmap,os,struct
fp=open(os.environ["H"]+"/pack","rb")
p=mmap.mmap(fp.fileno(),0,access=mmap.ACCESS_READ)
assets={}
for k in range(struct.unpack_from('<I',p,8)[0]):
 a,b,c,d=struct.unpack_from('<IIQQ',p,16+24*k);assets[p[a:a+b].decode()]=(c,d)
def get(k):
 a,b=assets[k];return p[a:a+b]

import mm_materials as mm
from pathlib import Path
a=1098735624
assert p[a+16:a+26]==b'strayfairy'
tex=a+mm.word(p,a+48)+12
dim,fmt=struct.unpack_from('<II',p,tex+8)
assert fmt==0x14016757
w,h=dim&65535,dim>>16
f=open(os.environ['D']+'/scene.bin','rb')
n,e,m,g,t,b=struct.unpack_from('<6I',f.read(32),8);f.seek(e+16*(m+g))
loc=next(y for x,y,_ in struct.iter_unpack('<III',f.read(12*t)) if x==tex)
f.seek(loc);pixels=f.read(w*h*4);alpha=pixels[3::4]
print(w,h,'RGB range',min(pixels[::4]),max(pixels[::4]),'alpha range',min(alpha),max(alpha),'distinct',len(set(alpha)),'transparent',alpha.count(0))
assert min(pixels[::4])==255 and min(alpha)==0 and max(alpha)>0
mat=a+mm.word(p,a+44);table=mat+12+364*mm.word(p,mat+8)
for i in range(2):
 at=mat+12+364*i
 stages=[mm.STAGE.unpack_from(p,table+40*mm.half(p,at+0x124+2*j)) for j in range(mm.word(p,at+0x120))]
 assert ('t0.rgb=t0.aaa' in mm.scene_formula(stages))==(i==0)
folder=Path(os.environ['D'])
changes=[s for s in folder.rglob('*.spv') if s.read_bytes()!=(Path(os.environ['PREVIOUS'])/s.relative_to(folder)).read_bytes()]
print(len(changes),'changed modules')
from zipfile import ZipFile
with ZipFile('../MM3D-Recompiled-Fresh-13-arm64.apk') as apk:
 lib=apk.read('lib/arm64-v8a/libsaria_port.so')
 assert changes and all(s.read_bytes() in lib for s in changes)
