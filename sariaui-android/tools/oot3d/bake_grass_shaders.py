# SPDX-License-Identifier: GPL-2.0-or-later
"""Bake the three grass shader modules used by the Android Vulkan renderer."""
import argparse
from pathlib import Path
import re
import tempfile
from emit_spirv_header import emit_header

parser = argparse.ArgumentParser(description=__doc__)
parser.add_argument("validator", type=Path)
parser.add_argument("input", type=Path)
parser.add_argument("output", type=Path)
args = parser.parse_args()
validator = str(args.validator.resolve()) if args.validator.is_file() else str(args.validator)
sources = dict(re.findall(r'(VertexShader|FragmentShader) = R"\((.*?)\)";',
                          args.input.read_text(), re.S))
vertex = sources["VertexShader"]
fragment = sources["FragmentShader"]
version, rest = fragment.split("\n", 1)
if not version.startswith("#version "):
    raise ValueError("Expected a GLSL version before defining GRASS_SHADOW")
shadow = f"{version}\n#define GRASS_SHADOW\n{rest}"
with tempfile.TemporaryDirectory() as temporary:
    shaders = []
    for name, filename, code in (("vertex", "grass.vert", vertex),
                                 ("fragment", "grass.frag", fragment),
                                 ("shadow", "shadow.frag", shadow)):
        path = Path(temporary) / filename
        path.write_text(code)
        shaders.append((name, path))
    emit_header(validator, temporary, "SariaGrassSpv", shaders, args.output)
