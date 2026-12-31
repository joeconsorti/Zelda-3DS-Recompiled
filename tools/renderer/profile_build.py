# SPDX-License-Identifier: GPL-2.0-or-later
"""Create a public shader directory and fixed-size, empty runtime table layout."""
import argparse
import subprocess
import os
from pathlib import Path
from tempfile import TemporaryDirectory
from split import separate
from local_cache import packed, EXPECTED


def grass_stages(game,work):
    # A pre-existing private reference may predate the selected grass style.
    # Always build these two common stages from the current authored source.
    src=Path(__file__).resolve().parents[2]/'sariaui-android/src/oot3d/grass_blade_vk_shader.h'
    header=src.read_text()
    result={}
    for name,stage in [('Vertex','vert'),('Fragment','frag')]:
        code=header.split('auto '+name+'Shader = R"(')[1].split(')";')[0]
        source=work/('meadow.'+stage)
        dest=source.with_suffix('.spv')
        defines='#define SARIA_PORT'
        if game=='mm' and stage=='frag':
            defines+='\n#define MM3D_RENDERER'
        source.write_text(code.replace('#version 450','#version 450\n'+defines))
        subprocess.run(['glslangValidator','--quiet','-V','--target-env','vulkan1.1','-Os',
                        source,'-o',dest],check=True)
        result['port/'+source.name]=dest.read_bytes()
    return result


def build(game,tables,modules,out):
    out.mkdir(parents=True,exist_ok=True)
    with TemporaryDirectory(dir=out) as tmp:
        dest=Path(tmp)/'common'
        pin,_,count,_=separate(tables,modules,dest,meadow=grass_stages(game,Path(tmp)))
        if pin!=EXPECTED[game]:
            raise ValueError('Renderer reference changed. Check the local generator before updating its pin.')
        data=dict(packed(tables))
        if game=='oot-win':data.update(packed(modules))
        widths=dict(material_index=12,material_keys=24,material_states=8,material_shaders=2,
                    simple_materials=1,ui_materials=16,material_routes=8,mm_curves=4,scene_groups=4)
        sizes={key:len(data.get(key,b''))//width for key,width in widths.items()}
        states=data['material_states']
        rows=[states[i:i+8] for i in range(0,len(states),8)]
        sizes['base']=next((i for i,row in enumerate(rows) if row in rows[:i]),len(rows))
        sizes['modules']=count
        sizes['desktop']=max((int.from_bytes(data['scene_groups'][i:i+4],'little') for i in
                              range(0,len(data.get('scene_groups',b'')),4)),default=1)-1
        lines=['#pragma once','namespace zelda::renderer::profile {']
        lines.extend(f'inline constexpr unsigned {key}={value};' for key,value in sizes.items())
        lines+=['inline constexpr unsigned char pin[]={'+','.join(map(str,bytes.fromhex(pin)))+'};','}']
        (dest/'local_profile.hpp').write_text('\n'.join(lines)+'\n')
        for name in ('shaders.bin','shaders.inc','local_profile.hpp','cache.sha256'):
            src=dest/name
            target=out/name
            if not target.exists() or target.read_bytes()!=src.read_bytes():
                os.replace(src,target)
        print('Verified local renderer',game,pin)


if __name__=='__main__':
    p=argparse.ArgumentParser()
    p.add_argument('game',choices=sorted(EXPECTED))
    for name in ('tables','modules','out'):p.add_argument(name,type=Path)
    build(**vars(p.parse_args()))
