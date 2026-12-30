# SPDX-License-Identifier: GPL-2.0-or-later
"""Bake fixed Vulkan programs for both device capabilities and optimizer modes."""
import re
import sys
import tempfile
from pathlib import Path

from emit_spirv_header import emit_header

sources = (
    "vulkan_cursor.vert", "vulkan_cursor.frag", "vulkan_present.vert",
    "vulkan_present.frag", "vulkan_present_anaglyph.frag", "vulkan_present_interlaced.frag",
    "full_screen_triangle.vert", "format_reinterpreter/vulkan_d24s8_to_rgba8.comp",
    "vulkan_depth_to_buffer.comp", "vulkan_blit_depth_stencil.frag",
    "texture_filtering/bicubic.frag", "texture_filtering/mmpx.frag",
    "texture_filtering/refine.frag", "texture_filtering/scale_force.frag",
    "texture_filtering/xbrz_freescale.frag",
)


def prepare(directory, root):
    names = (root.parent / "renderer_vulkan/vk_remote_names.cpp").read_text()
    for stage, suffix in (("vertex", "vert"), ("fragment", "frag")):
        match = re.search(r'constexpr auto ' + stage + r'_source=R"\((.*?)\)";', names, re.S)
        if not match:
            raise ValueError(f"Missing remote name {stage} shader")
        path = directory / f"names.{suffix}"
        path.write_text(match.group(1))
        yield "NAMES_" + suffix.upper(), path
    for filename in sources:
        src = root / filename
        glsl = src.read_text()
        version = re.search(r"^#version[^\n]*\n", glsl, re.MULTILINE)
        if not version:
            glsl = "#version 450 core\n" + glsl
        path = directory / src.name
        path.write_text(glsl)
        name = path.name.upper().replace(".", "_")
        yield name, path
        if "ARRAY_DYNAMIC_INDEX" in glsl:
            split = version.end() if version else glsl.index("\n") + 1
            variant = directory / ("dynamic_" + src.name)
            variant.write_text(glsl[:split] + "#define ARRAY_DYNAMIC_INDEX\n" + glsl[split:])
            yield name + "_DYNAMIC", variant


if __name__ == "__main__":
    validator, source, output = sys.argv[1:]
    with tempfile.TemporaryDirectory() as tmp:
        emit_header(validator, tmp, "SariaPlatformSpv", prepare(Path(tmp), Path(source)), Path(output))
