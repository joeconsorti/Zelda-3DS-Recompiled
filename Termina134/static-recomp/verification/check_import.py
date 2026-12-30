# SPDX-License-Identifier: GPL-2.0-or-later
"""Test the phone zip using the host equivalents of only the selected extensions.
Run with CPython 3.14 -ISB. I contains host libconvert.so and android/ from
build_import.sh. H contains the trusted pack and D the reference scene.
"""
import sys, os
dyn=next(x for x in sys.path if x.endswith("lib-dynload"))
root=os.environ["I"]
android=root+"/android"
folder=root+"/testlibs"
os.makedirs(folder,exist_ok=True)
for name in os.listdir(dyn):
    ext="libpy_"+name.split('.')[0]+".so"
    if name.endswith(".so") and os.path.isfile(android+"/"+ext):
        link=folder+"/"+ext
        if not os.path.exists(link):os.symlink(dyn+"/"+name,link)
sys.path[:]=[os.environ.get("IMPORT_ZIP",android+"/python314.zip")]
import bootstrap
sys.meta_path.append(bootstrap.Extensions(folder))
import import_game as g
Path=g.Path
p=Path(root)
scene=Path(os.environ['D'])/'scene.bin'
archive=Path(os.environ['H'])/'pack'
source=Path(os.environ['CCI'])

class Compare:
    def __init__(self,ref):
        self.ref=ref
        self.f=ref.open('rb')
        self.writes=0
    def __enter__(self):return self
    def __exit__(self,*args):
        self.f.close()
        print('Checked',self.writes,'writes for',self.ref.name)
    def tell(self):return self.f.tell()
    def seek(self,n):self.f.seek(n)
    def write(self,b):
        self.writes+=1
        n=self.tell()
        v=self.f.read(len(b))
        # The placeholder header is backpatched after the table pass.
        if n==0 and self.ref==scene:assert v[:8]==b[:8]
        else:assert v==b,(self.ref.name,n)
    def writelines(self,items):
        for data in items:self.write(data)
    def truncate(self,n):assert self.ref.stat().st_size==n

class Output(type(p)):
    """Intercept writes to the two large archives only. Never mutate the references."""
    def open(self,mode='r',*args,**kwargs):
        if self.name in ('scene.tmp','pack','scene.bin'):
            ref=archive if self.name=='pack' else scene
            if mode=='wb':return Compare(ref)
            if mode!='rb':raise ValueError(mode)
            return ref.open('rb')
        return super().open(mode,*args,**kwargs)
    def stat(self,*a,**kw):
        if self.name=='pack':return archive.stat()
        return super().stat(*a,**kw)
    def replace(self,target):
        if self.name=='scene.tmp':
            assert target.name=='scene.bin'
            return target
        return super().replace(target)
    def __truediv__(self,name):
        if name=='source.cci':return source
        return super().__truediv__(name)

g.Path=Output
g.prepare(root,str(p/'libconvert.so'))
assert not (p/'step.txt').exists()
print('PASS isolated preparation and reference comparison')
