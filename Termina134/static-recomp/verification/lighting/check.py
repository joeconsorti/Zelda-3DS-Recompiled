"""Check the South Clock Town readbacks and optionally both renderer sources."""
from pathlib import Path
import sys

import numpy as np
from PIL import Image

here = Path(__file__).resolve().parent

def luminance(name):
    with Image.open(here / (name+'.png')) as image:
        assert image.size == (800, 480)
        return np.asarray(image, dtype=float)[:, :, :3].mean(axis=2)

def profile(name):
    # Fully shaded paving, excluding silhouettes. Normalize out paving texture.
    rows = np.s_[260:272, 8:50]
    reference = luminance('unlit')[rows]
    assert reference.min() > 0
    return 100*(1-luminance(name)[rows]/reference).mean(axis=1)

def step(name):
    values = profile(name)
    return abs(np.diff(values)).max()

def samples(name):
    # Isolated AO shader output at 3x gain, wall above the ground.
    a = luminance(name)[241:254, 224:334]
    return a.mean(), np.abs(np.diff(a,axis=1)).mean()

def kernel(path):
    source = path.read_text()
    functions = source[source.index('vec3 derivativeOfSurface'):source.index('float shadowTile')]
    normals = source[source.index('    if(!grass){'):source.index('        if(ao)occlusion=')]
    assert 'n=cross(contactTangent(' in normals
    return functions, normals

if __name__ == '__main__':
    assert step('shadow-before') > 15
    assert step('ao-only') < .1
    assert step('combined-before') > 15
    assert step('combined-after') < .5
    assert abs(profile('oot-reference')-profile('combined-after')).max() < .5
    before, old_noise = samples('ao-before')
    after, new_noise = samples('ao-after')
    assert .8 < after/before < 1.4 and new_noise < .25*old_noise
    print('Shadow step (percentage points)',step('combined-before'),step('combined-after'))
    print('AO mean and horizontal variation',before,old_noise,'->',after,new_noise)
    mm = kernel(here.parents[1]/'port/render/lighting.frag')
    if len(sys.argv)>1:
        assert mm == kernel(Path(sys.argv[1])/'port/render/lighting.frag')
        print('Matching receiver and AO functions')
