#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-2.0-or-later
# Generate both device variants before link_session.sh.
set -euo pipefail
out="${1:?SPIR-V module directory}/custom"
mkdir -p "$out"
source_file="$(dirname "$0")/../port/render/lighting.frag"
for name in lighting fog_trace; do
    args=()
    if [[ $name == fog_trace ]]; then args+=(-DFOG_TRACE=1); fi
    glslangValidator -V "${args[@]}" "$source_file" -o "$out/$name.frag.spv"
    spirv-val --target-env vulkan1.1 "$out/$name.frag.spv"
done
