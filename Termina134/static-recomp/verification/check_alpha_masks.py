# SPDX-License-Identifier: GPL-2.0-or-later
"""Regression checks for the offline CMB combiner. Run with a static-recomp root."""
from pathlib import Path
import sys

root = Path(sys.argv[1]).resolve()
sys.path[:0] = [str(root), str(root/'port'), str(root/'offline')]
import materials as m


def replace(rgb, coverage, operand=0x302):
    return (0x1e01, 0x1e01, 1, 1, 0, 0, rgb, 0, 0, 0x300, 0, 0,
            coverage, 0, 0, operand, 0, 0, 0, 0)


tint, previous = 0x8577, 0x8578
t0, t1, t2 = 0x84c0, 0x84c1, 0x84c2
for i, layer in enumerate((t0, t1, t2)):
    for source in (tint, previous):
        stage = replace(layer, source)
        code = m.scene_formula([stage])
        assert f't{i}.rgb=t{i}.aaa;' in code
        assert code.count('==0x14016757u') == code.count('==0x67616757u') == 1
        assert f'rgba[base+{129+i}u]' in code
        assert '.aaa;' not in m.formula([stage])  # UI descriptor
        for alpha in (0x302, 0x303):
            stages = [stage, replace(previous, layer, alpha)]
            assert m.scene_formula(stages) == m.formula(stages)
    for channel in range(0x8580, 0x8586):
        assert f't{i}.rgb=t{i}.aaa;' in m.scene_formula([replace(tint, layer, channel)])

# Song particles read red from both images. Fire reads only their RGB.
song = (0x2100, 0x6402, 2, 2, 0, 0, t0, t1, 0, 0x300, 0x300, 0,
        t1, t0, tint, 0x8580, 0x8580, 0x302, 0, 0)
fire = (0x6402, 0x1e01, 1, 1, 0, 0, t0, t1, t0, 0x300, 0x300, 0x300,
        tint, 0, 0, 0x302, 0, 0, 0, 0)
for stage in (song, fire):
    code = m.scene_formula([stage])
    assert code.count('.aaa;') == 2
    assert code.endswith(m.formula([stage]))
    mixed = m.scene_formula([stage, replace(previous, t1)])
    assert 't0.rgb=t0.aaa;' in mixed and 't1.rgb=t1.aaa;' not in mixed
print('PASS', root, 'CMB masks, UI separation, mixed slots, song and fire')
