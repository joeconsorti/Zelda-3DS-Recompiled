#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-2.0-or-later
set -euo pipefail
root="$(cd "$(dirname "$0")" && pwd)"
input="$1"
output="$2"
shift 2
bin="${ANDROID_NDK_HOME:?set ANDROID_NDK_HOME}/toolchains/llvm/prebuilt/linux-x86_64/bin"
tmp="$(mktemp -d "$(dirname "$output")/.saria.XXXXXXXX")"
trap 'rm -rf "$tmp"' EXIT
python3 "$root/compile.py" "$input" "$tmp/units" --split "${SARIA_WORDS_PER_UNIT:-2048}" "$@"
export root
export compiler="$bin/aarch64-linux-android26-clang++"
printf '%s\0' "$tmp"/units/*.cpp | xargs -0 -n1 -P "${SARIA_JOBS:-2}" bash -ec '
    "$compiler" -std=c++20 -O3 -fPIC -fvisibility=hidden -fno-exceptions -fno-rtti \
        -I"$root" -c "$1" -o "$1.o"
' compile

"$bin/aarch64-linux-android26-clang++" -std=c++20 -O3 -fPIC -shared -fvisibility=hidden \
    -fno-exceptions -fno-rtti -nostdlib++ -I"$root" -Wl,-z,defs,-z,noexecstack,-z,max-page-size=16384 \
    "$tmp"/units/*.cpp.o -o "$tmp/module.so"
"$bin/llvm-readelf" -h "$tmp/module.so" | grep -E 'Machine:.*AArch64'
"$bin/llvm-nm" -D --defined-only "$tmp/module.so" | grep -E ' T saria_run$'
"$bin/llvm-readelf" -d "$tmp/module.so" > "$tmp/deps"
if grep -Ei 'dynarmic|citra|azahar|TEXTREL' "$tmp/deps"; then exit 1; fi
mv "$tmp/module.so" "$output"
