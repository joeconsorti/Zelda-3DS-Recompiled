# SPDX-License-Identifier: GPL-2.0-or-later
"""Bake Vulkan modules for both values of the Android SPIR-V optimizer setting."""
from pathlib import Path
import struct
import subprocess


def emit_header(validator, directory, namespace, shaders, header):
    declarations = []
    binary = Path(directory) / "module.spv"
    for name, source in shaders:
        for suffix, options in (("plain", []), ("optimized", ["-Os"])):
            subprocess.run([validator, "-V", "--target-env", "vulkan1.1", *options,
                            str(source), "-o", str(binary)], cwd=directory, check=True)
            words = [f"0x{word:08x}" for word, in struct.iter_unpack("<I", binary.read_bytes())]
            rows = [", ".join(words[i:i+8]) for i in range(0, len(words), 8)]
            declarations.append(f"inline constexpr std::uint32_t {name}_{suffix}[] = {{\n" +
                                ",\n".join(rows) + "\n};")
        declarations.append(f"inline constexpr Module {name}{{{name}_plain, {name}_optimized}};")

    preamble = """#pragma once
#include <cstdint>
#include <span>
namespace NAMESPACE {
struct Module {
    std::span<const std::uint32_t> plain, optimized;
    constexpr std::span<const std::uint32_t> Code(bool disable_optimizer) const {
        return disable_optimizer ? plain : optimized;
    }
};
"""
    header.parent.mkdir(parents=True, exist_ok=True)
    header.write_text(preamble.replace("NAMESPACE", namespace) + "\n".join(declarations) + "\n}\n")
