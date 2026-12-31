# SPDX-License-Identifier: GPL-2.0-or-later
"""Compare one complete package with its matching private renderer inputs."""
import argparse
from io import BytesIO
import struct
from pathlib import Path
import sys
import tempfile
from zipfile import ZipFile

from archive import HERE,ROOT,compiler
from check_distribution import check,walk
from hashlib import sha256
from profile_build import build
sys.path.insert(0,str(HERE.parent))
from check_notices import validate
from maps.artwork import check_artwork,HYRULE


def contains_pin(binary,pin,mobile):
    # Optimizers often materialize the pin in four immediate loads. Check
    # every word, allowing the NDK to interleave independent instructions.
    def present(word):
        if word in binary:return True
        if not mobile:return False
        parts=struct.unpack('<4H',word)
        for reg in range(31):
            instructions=[struct.pack('<I',opcode | (part<<5) | reg)
                          for opcode,part in zip((0xd2800000,0xf2a00000,0xf2c00000,0xf2e00000),parts)]
            pos=binary.find(instructions[0])
            while pos>=0:
                end=pos+64
                for inst in instructions[1:]:
                    pos=binary.find(inst,pos+4,end)
                    if pos<0:break
                if pos>=0:return True
                pos=binary.find(instructions[0],end-60)
        return False
    return len(pin)==32 and all(present(pin[i:i+8]) for i in range(0,32,8))


def verify(package,tables,modules,game):
    validate(package)
    moon=game=='mm'
    title='MM3D' if moon else 'OOT3D'
    base=ROOT/('Termina134' if moon else 'sariaui-android')/'static-recomp'
    mobile=package.suffix.lower()=='.apk'
    if not moon and mobile!=(game=='oot'):raise ValueError('Wrong platform reference')
    def require(flag,message):
        if not flag:raise ValueError(f'{package.name}: {message}')
    with tempfile.TemporaryDirectory() as tmp, ZipFile(package) as z:
        out=Path(tmp)
        build(game,tables,modules,out)
        prefix='' if mobile else title+'/'
        binary=z.read('lib/arm64-v8a/libsaria_port.so' if mobile else prefix+'play.dll')
        manifest=z.read('assets/python314.zip' if mobile else prefix+'runtime/port.zip')
        lib=z.read('lib/arm64-v8a/liblocalglsl.so' if mobile else prefix+'localglsl.dll')
        require(lib==compiler(not mobile).read_bytes(),'compiler mismatch')
        require(contains_pin(binary,bytes.fromhex((out/'cache.sha256').read_text()),mobile),'missing renderer pin')
        require((out/'shaders.bin').read_bytes() in binary,'shared stages changed')
        with ZipFile(BytesIO(manifest)) as archive:
            require(archive.read('local_cache.py')==(HERE/'local_cache.py').read_bytes(),'stale generator')
            require(archive.read('materials.py')==(base/'port/materials.py').read_bytes(),'stale materials')
            ui=(base/'port/render/ui.frag').read_text()
            filt=(ROOT/'Windows/src/filter.glsl').read_text() if game=='oot-win' else None
            expected=f'GAME={game!r}\nUI={ui!r}\nFILTER={filt!r}\n'
            require(archive.read('renderer_sources.py')==expected.encode(),'stale shader template')
            if mobile:
                require(archive.read('bootstrap.py')==(base/'port/local/bootstrap.py').read_bytes(),'stale bootstrap')
                require('lib/arm64-v8a/libpy_mmap.so' in z.namelist(),'mmap unavailable')
            if moon:
                require(archive.read('mm_materials.py')==(base/'mm_materials.py').read_bytes(),'stale MM material compiler')
                sites=archive.read('sites.dat')
                dispatch=archive.read('dispatch.dat')
                require(len(sites)==216*4 and len(dispatch)==8566*16,'unexpected relocation metadata')
        if not mobile:
            require(z.read(prefix+'runtime/prepare.py')==(ROOT/'Windows/src/prepare.py').read_bytes(),'stale installer')
        artwork={'hyrule.jpg':HYRULE}
        if moon:
            artwork={}
            for line in (base/'verification/atlas.sha256').read_text().splitlines():
                digest,path=line.split()
                if path.endswith('.png'):artwork['map/'+Path(path).name]=digest
            require(len(artwork)==6,'missing Termina layers')
        for art,digest in artwork.items():
            image=(base/'port/android'/art).read_bytes()
            require(sha256(image).hexdigest()==digest,'unreviewed map '+art)
            if mobile:require(z.read("assets/"+art)==image,"wrong Android asset "+art)
            check_artwork(walk(package),image,'assets/'+art if mobile else prefix+title+'.exe')
    require(not check(package,tables,modules),'private renderer or game data found')


if __name__=='__main__':
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument('game',choices=('mm','oot','oot-win'))
    for name in ('tables','modules','package'):p.add_argument(name,type=Path)
    verify(**vars(p.parse_args()))
