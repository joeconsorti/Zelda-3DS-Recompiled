#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-2.0-or-later
# Cross-link tests only. Neither artifact is a game or a JNI entry point.
set -euo pipefail
data=$(realpath -s "${1:?directory with prepared MM3D tables}")
modules=$(realpath -s "${2:?directory with prepared SPIR-V subdirectories}")
source_root=$(realpath -s "${3:?Saria project with src/oot3d}")
cd "$(dirname "$0")/.."
tools="${ANDROID_NDK_HOME:?}/toolchains/llvm/prebuilt/linux-x86_64/bin"
cxx="$tools/aarch64-linux-android28-clang++"
readelf="$tools/llvm-readelf"
tmp=$(mktemp -d)
trap 'rm -rf -- "$tmp"' EXIT
opts=(-std=c++20 -O1 -ffp-contract=off -fPIC -fvisibility=hidden -I"$data" -I"$source_root/src"
      -Wl,-z,defs,-z,noexecstack,-z,max-page-size=16384 -static-libstdc++)
test -s "$data/material_index.inc"
test -s "$data/material_routes.inc"
"$cxx" "${opts[@]}" -ffunction-sections -fdata-sections -Wl,--gc-sections \
    -DTERMINA_BOOT -DTERMINA_DIRECT -DTERMINA_NATIVE_SCENE -DSARIA_GAME_RECOMP -DSARIA_ENTRY_COUNT=1349233 \
    fresh.cpp phone/bridge.S phone/helpers.cpp offline/assets.cpp port/{files,saves,audio,sources}.cpp \
    -laaudio -llog -landroid -o "$tmp/runner"
python3 -B verification/session_shaders.py "$modules" "$tmp" "$data"
# Keep the entire Vulkan object even without a caller. Dead stripping here
# would hide unresolved symbols in the Android window and presentation code.
"$cxx" "${opts[@]}" -I"$tmp" -shared -Wl,--no-gc-sections \
    port/render/{device,effects}.cpp offline/shaders.{cpp,S} -lvulkan -landroid -llog -o "$tmp/renderer.so"
for f in runner renderer.so; do
    "$readelf" -h "$tmp/$f" | grep -E 'Machine:.*AArch64'
    "$readelf" -lW "$tmp/$f" | awk -v f="$f" '$1=="LOAD" {n++; if($NF!="0x4000")exit 1}
        END {if(!n)exit 1; print f,n,"load segments"}'
done
"$readelf" -d "$tmp/renderer.so" | grep -F 'libvulkan.so'
echo 'Android arm64 link checks passed. JNI session and device execution untested.'
