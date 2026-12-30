# SPDX-License-Identifier: GPL-2.0-or-later
"""Bake Saria's fixed scene-effect shaders, including the two depth-mask variants."""
import argparse
from pathlib import Path
import re
import tempfile
from emit_spirv_header import emit_header

parser = argparse.ArgumentParser(description=__doc__)
parser.add_argument("validator")
parser.add_argument("renderer", type=Path)
parser.add_argument("host_shaders", type=Path)
parser.add_argument("output", type=Path)
args = parser.parse_args()
validator = str(Path(args.validator).resolve()) if Path(args.validator).is_file() else args.validator
literals = dict(re.findall(r'constexpr auto (\w+)_source = R"\((.*?)\)";',
                           args.renderer.read_text(), re.S))
files = {"prefilter": "vulkan_bloom_prefilter.frag",
         "blur": "vulkan_bloom.frag", "fxaa": "vulkan_fxaa.frag"}
shaders = [(name, (args.host_shaders / filename).resolve()) for name, filename in files.items()]
with tempfile.TemporaryDirectory() as tmp:
    # The shared desktop/Vulkan vertex shader leaves its version to the caller.
    fullscreen = Path(tmp) / "fullscreen.vert"
    fullscreen.write_text("#version 450\n" + (args.host_shaders / "full_screen_triangle.vert").read_text())
    shaders.append(("fullscreen", fullscreen))
    for name, source, define in (
        ("composite", "composite", None), ("combined", "combined", None),
        ("occlusion", "occlusion", None), ("model_occlusion", "occlusion", "LINK_MODEL_SHADOW"),
        ("depth_composite", "depth_composite", None),
        ("depth_composite_split", "depth_composite", "SPLIT_AMBIENT"),
    ):
        glsl = literals[source]
        if define:
            version, rest = glsl.split("\n", 1)
            if not version.startswith("#version "):
                raise ValueError(f"Expected GLSL version before inserting {define}")
            glsl = f"{version}\n#define {define}\n{rest}"
        path = Path(tmp) / f"{name}.frag"
        path.write_text(glsl)
        shaders.append((name, path))
    emit_header(validator, tmp, "SariaSceneSpv", shaders, args.output)
