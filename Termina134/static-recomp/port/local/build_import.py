# SPDX-License-Identifier: GPL-2.0-or-later
from pathlib import Path
import struct,sys,zipfile,hashlib
local=Path(__file__).resolve().parent
port=local.parent
root=port.parent
prefix,compiled,out=map(Path,sys.argv[1:])
out.mkdir(exist_ok=True,parents=True)
lib=prefix/'lib/python3.14'
folders={'encodings','collections','concurrent','ctypes','importlib','json','logging','string','pathlib','re','urllib','zipfile','_pyrepl'}
with zipfile.ZipFile(out/'python314.zip','w',zipfile.ZIP_STORED) as archive:
    for path in sorted(lib.rglob('*.py')):
        key=path.relative_to(lib)
        if (len(key.parts)==1 or key.parts[0] in folders) and 'test' not in key.parts:
            archive.write(path,str(key))
    archive.write(lib/'LICENSE.txt','LICENSE.txt')
    for f in [local/'bootstrap.py',local/'import_game.py',root/'offline/assets.py',
              *[root/(n+'.py') for n in ('cartridge','prepare_assets','mm_geometry','mm_materials','mm_meadow')],
              *[port/(n+'.py') for n in ('materials','sound','sequences','joker_groups','joker_streams')]]:
        archive.write(f,f.name)
    sys.path.insert(0,str(root.parents[1]/'tools/renderer'))
    from archive import add
    add(archive,'mm')
    image=(compiled/'initial.bin').read_bytes()
    text=(compiled/'text.bin').read_bytes()
    if hashlib.sha256(image).hexdigest()!='6eec27b1827eab2c87744ac38066d569ffe6fe75790b1eb3300bd91f5099038d' or hashlib.sha256(text).hexdigest()!='dd7371468003becf50d0128c5381452af0ae83550a7875ff794efbb442820103':
        raise ValueError('incorrect compiler reference')
    n=5361588
    # Store only relocation locations. No program instructions or thunks.
    sys.path.insert(0,str(root))
    from thunks import prefix as initial_thunks
    from local_thumb import compile_thumb
    base=initial_thunks(image[:n])[0]
    sites=b''.join(struct.pack('<I',i+0x100000) for i in range(0,n,4) if text[i:i+4]!=base[i:i+4])
    if compile_thumb(image,(compiled/'thumb.txt').read_bytes(),sites)!=text:
        raise ValueError('local Thumb generation differs from the reference compiler')
    archive.writestr('sites.dat',sites)
    archive.write(compiled/'thumb.txt','dispatch.dat')
    archive.write(local/'local_thumb.py','local_thumb.py')
    archive.write(root/'thunks.py','thunks.py')
