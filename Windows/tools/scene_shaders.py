# SPDX-License-Identifier: GPL-2.0-or-later
"""Bound the scene shader switch size without changing the material equations."""
import sys, re, subprocess, tempfile, shutil
from pathlib import Path
from collections import Counter
root, android, data, output = map(Path,sys.argv[1:])
sys.path[:0]=[str(root/'port'),str(root/'offline'),str(root)]
import materials

def build(tmp):
    shutil.copyfile(data/'initial.bin', tmp/'initial.bin')
    formulas = {}
    counts = Counter()
    original = materials.scene_formula
    def record(stages):
        code = original(stages)
        formulas.setdefault(code,len(formulas)+1)
        counts[code]+=1
        return code
    materials.scene_formula=record
    stats=materials.generate(tmp,{},data/'assets.pack')
    for name in ['material_index','material_keys','material_states','material_shaders','simple_materials','ui_materials']:
        file=name+'.inc'
        if (tmp/file).read_bytes()!=(android/file).read_bytes():
            raise ValueError('Material numbering mismatch in '+file)
    base=(root/'port/render/ui.frag').read_text().replace('#version 450','#version 450\n#define SARIA_SCENE_ONLY 1')
    marker='// Compiled distribution curves'
    before,after=base.split(marker)
    full=(tmp/'material-0.frag').read_text()
    assert full.startswith(before)
    base=full[:full.index(after[:32],len(before))]+after
    # Keep the generated switch and lighting code verbatim. Share the tap
    # logic between all mip levels rather than inlining it seven times.
    filt=(Path(__file__).resolve().parents[1]/'src/filter.glsl').read_text()
    base=base[:base.index('vec4 sampleMip(')]+filt+base[base.index('#ifdef MM3D_RENDERER',base.index('vec4 filtered(')):]
    a=base.index('#ifndef SARIA_SIMPLE',base.index('vec4 sampleLayer('))
    base=base[:a]+base[base.index('#endif',a)+6:]
    # Cluster frequent formulas so the first scene needs few distinct pipelines.
    groups=[0]*(stats['functions']+1)
    batch=12
    codes=list(counts)
    codes.sort(key=lambda code:-counts[code])
    modules=[]
    for start in range(0,len(codes),batch):
        cases=[]
        for code in codes[start:start+batch]:
            key=formulas[code]
            groups[key]=len(modules)+2
            cases.append(f'case {key}u:\n{code}\nreturn prev;')
        source=tmp/'scene.frag'
        source.write_text(base.replace('// Compiled material functions','\n'.join(cases)))
        spv=tmp/'scene.spv'
        subprocess.run(['glslangValidator','-V','--target-env','vulkan1.1','-Os',source,'-o',spv],check=True,stdout=subprocess.PIPE)
        subprocess.run(['spirv-val','--target-env','vulkan1.1',spv],check=True)
        modules.append(spv.read_bytes())
    shader=(android/'shaders.bin').read_bytes()
    idx=(android/'shaders.inc').read_text()
    with (tmp/'shaders.bin').open('wb') as out:
        out.write(shader)
        for i,module in enumerate(modules):
            idx+='{"pc/%d.frag",%d,%d},\n'%(i,out.tell()//4,len(module))
            out.write(module)
    (tmp/'shaders.inc').write_text(idx)
    (tmp/'scene_groups.inc').write_text('static constexpr U pcGroup[]={'+','.join(map(str,groups))+'};\n'+
        'static constexpr const char* pcShader[]={'+','.join('"pc/%d.frag"'%i for i in range(len(modules)))+'};\n')
    output.mkdir(exist_ok=True)
    for file in ['shaders.bin','shaders.inc','scene_groups.inc']:
        (tmp/file).replace(output/file)
    print(len(codes),'scene equations in',len(modules),'modules, max bytes',max(map(len,modules)))
with tempfile.TemporaryDirectory(dir=output.parent) as folder:
    build(Path(folder))
