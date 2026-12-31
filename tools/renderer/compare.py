# SPDX-License-Identifier: GPL-2.0-or-later
"""Compare decomposed private renderer data against an existing private build."""
import argparse,sys,re,subprocess,hashlib,struct,tempfile
from pathlib import Path
import local_cache as c
p=argparse.ArgumentParser()
p.add_argument('title',choices=['mm','oot'])
p.add_argument('data',type=Path)
p.add_argument('tables',type=Path)
p.add_argument('generated',type=Path)
p.add_argument('--groups',type=Path)
p.add_argument('--library',type=Path)
p.add_argument('--tables-only',action='store_true')
args=p.parse_args()
root=Path(__file__).resolve().parents[2]
moon=args.title=='mm'
base=root/('Termina134' if moon else 'sariaui-android')/'static-recomp'
sys.path[:0]=[str(base/'port'),str(base/'offline'),str(base)]
src=(base/'port/render/ui.frag').read_text()
filt=(root/'Windows/src/filter.glsl').read_text() if args.groups else None
srcdir=args.groups or args.generated
blob=(srcdir/'shaders.bin').read_bytes()
index={n:blob[4*int(start):4*int(start)+int(count)] for n,start,count in
       re.findall(r'"([^"]+)",\s*(\d+),\s*(\d+)',(srcdir/'shaders.inc').read_text())}
with tempfile.TemporaryDirectory() as tmp:
    folder=Path(tmp)
    shaders=c.generate(folder,args.data,moon,bool(args.groups),src,filt)
    for name in c.TABLES:
        path=name+'.inc'
        ref=(args.groups if name=='scene_groups' and args.groups else args.tables)/path
        if ref.exists() or (folder/path).exists():
            if (folder/path).read_text()!=ref.read_text():raise ValueError(name+' mismatch')
    print(args.title,'table bytes matched',sum(len(b) for _,b in c.packed(folder)),flush=True)
    if args.tables_only:sys.exit()
    def host(path,opt):
        spv=folder/'test.spv'
        options=['--target-env','vulkan1.1','-Os'] if opt else []
        subprocess.run(['glslangValidator','-V',*options,path,'-o',spv],check=True,stdout=subprocess.PIPE)
        return spv.read_bytes()
    digest=hashlib.sha256(c.MAGIC)
    mismatches=[]
    def write(name,content):
        digest.update(struct.pack('<64sI',name.encode(),len(content)))
        digest.update(content)
        if name in shaders and index[name]!=content:
            mismatches.append((name,len(index[name]),len(content)))
    c.emit(folder,shaders,moon,c.Compiler(args.library) if args.library else host,write)
    print(len(shaders),'specialized modules tested. Mismatches',len(mismatches),mismatches[:3])
    if mismatches:sys.exit(1)
    print('Local cache digest',digest.hexdigest())
