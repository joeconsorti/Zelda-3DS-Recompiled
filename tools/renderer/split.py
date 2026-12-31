# SPDX-License-Identifier: GPL-2.0-or-later
"""Separate the shared stages from private renderer inputs in a staging directory.

The linker takes only the common subset. The optional comparison fixture
contains private material and shader records and belongs outside the checkout.
"""
import argparse
import hashlib
from pathlib import Path
import re
import struct

from local_cache import MAGIC, packed

SPECIALIZED = re.compile(r'^(?:port/(?:material-\d+|simple|ui-materials)|pc/\d+)\.frag$')
COMMON = {
    'custom/'+s for s in ('bloom.frag','glow.frag','lighting.frag','resolve.frag',
                          'fog_trace.frag','ui.frag','ui.vert')
} | {'port/'+s for s in ('caster.vert','meadow.frag','meadow.vert')} | {
    'scene/'+s for s in ('blur','combined','composite','depth_composite',
                         'depth_composite_split','fullscreen','fxaa',
                         'model_occlusion','occlusion','prefilter')
}


def sections(folder):
    blob=(folder/'shaders.bin').read_bytes()
    previous=0
    used=set()
    for line in (folder/'shaders.inc').read_text().splitlines():
        m=re.fullmatch(r'\{"([a-z0-9_./-]+)",\s*(\d+),\s*(\d+)\},',line)
        if not m:raise ValueError('Malformed shader index')
        name,at,n=m[1],4*int(m[2]),int(m[3])
        if not n or n%4 or at!=previous or at+n>len(blob) or name in used:
            raise ValueError('Shader directory is inconsistent')
        if blob[at:at+4]!=b'\x03\x02\x23\x07':raise ValueError('Unknown shader format')
        if name not in COMMON and not SPECIALIZED.fullmatch(name):
            raise ValueError('Stage needs review before export: '+name)
        used.add(name)
        previous=at+n
        yield name,blob[at:at+n]
    if not previous or previous!=len(blob):raise ValueError('Trailing shader data')


def separate(tables,modules,output,private=None,*,meadow=None):
    local=dict(packed(tables))
    if (modules/'scene_groups.inc').is_file():
        local.update(packed(modules))
    common={}
    split={}
    for name,blob in sections(modules):
        (common if name in COMMON else split)[name]=blob
    if not {'material_index','ui_materials','material_keys','material_shaders',
            'material_states','simple_materials'}<=local.keys() or not split:
        raise ValueError('Missing local renderer inputs')
    if ('mm_curves' in local)!=('material_routes' in local):
        raise ValueError('Missing paired lighting or routing table')
    if any(k.startswith('pc/') for k in split)!=('scene_groups' in local):
        raise ValueError('Missing desktop routes')
    local.update(sorted(split.items()))
    cache=bytearray(MAGIC)
    for name,value in local.items():
        cache.extend(struct.pack('<64sI',name.encode('ascii'),len(value)))
        cache.extend(value)
    signature=hashlib.sha256(cache)
    if private:
        if private.resolve().is_relative_to(output.resolve()):raise ValueError('Separate private and shared output paths')
        with private.open('xb') as stream:stream.write(cache)
    if meadow is not None:
        for stage in ('port/meadow.vert','port/meadow.frag'):
            if stage not in common:raise ValueError('Missing meadow shader')
            common[stage]=meadow[stage]
    # Export only a directory of authored stages and a cache identity.
    output.mkdir(parents=True,exist_ok=False)
    with (output/'shaders.bin').open('xb') as raw, (output/'shaders.inc').open('x') as index:
        for name,blob in common.items():
            print('{"%s", %d, %d},'%(name,raw.tell()//4,len(blob)),file=index)
            raw.write(blob)
    (output/'cache.sha256').write_text(signature.hexdigest()+'\n')
    if dict(sections(output))!=common:raise ValueError('Unexpected retained stage')
    raw=(output/'shaders.bin').read_bytes()
    for name,value in local.items():
        if len(value)>=128 and value in raw:raise ValueError('Private bytes retained: '+name)
    return signature.hexdigest(),len(common),len(split),sum(map(len,local.values()))


if __name__=='__main__':
    parser=argparse.ArgumentParser(description=__doc__)
    for name in ('tables','modules','output'):parser.add_argument(name,type=Path)
    parser.add_argument('--private-test-fixture',type=Path,help='Private cache for the native loader test only')
    p=parser.parse_args()
    digest,shared,private,n=separate(p.tables,p.modules,p.output,p.private_test_fixture)
    print(shared,'shared stages,',private,'local stages,',n,'private payload bytes')
    print('Local cache digest',digest)
