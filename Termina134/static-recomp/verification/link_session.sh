#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-2.0-or-later
# Build one private JNI module for testing. Parameters are generated tables,
# Vulkan modules, Saria source root, trusted compiler output, private build dir.
set -euo pipefail
data=$(realpath -s "${1:?prepared tables}")
modules=$(realpath -s "${2:?SPIR-V directory}")
src=$(realpath -s "${3:?source root}")/src
trusted=$(realpath -s "${4:?trusted compiler output}")
out=$(realpath -s "${5:?build output}")
cd "$(dirname "$0")/.."
mkdir -p "$out"
tools="${ANDROID_NDK_HOME:?}/toolchains/llvm/prebuilt/linux-x86_64/bin"
python3 -B verification/display_program.py "$trusted"
python3 -B verification/session_pins.py "$trusted" "$out/mm_pins.inc"
python3 -B verification/session_shaders.py "$modules" "$out" "$data"
# The session module, unlike asset preparation, builds in a clean directory.
# Generate the lookup beside the pins using the same pinned scene as the app.
python3 -B - "$trusted/pack" "$data/scene.bin" "$out" <<'PYMEADOW'
from pathlib import Path
from sys import argv
import mm_meadow
pack,scene,out=map(Path,argv[1:])
ground = mm_meadow.generate(pack,out,scene)
total = len((out/'mm_meadow.inc').read_text().splitlines())
if ground != len(mm_meadow.GROUND) or total-ground != len(mm_meadow.FOREGROUND):
    raise ValueError('incomplete MM3D grass or fairy bindings')
PYMEADOW
python3 -B verification/dek_font.py "$out"
renderer="$(realpath ../../tools/renderer)"
python3 -B "$renderer/profile_build.py" mm "$data" "$out" "$out/common"
opts=(-DZELDA_LOCAL_RENDERER -I"$out/common" -I"$renderer" -std=c++20 -O2 -ffp-contract=off -fPIC -fvisibility=hidden -fvisibility-inlines-hidden
      -Wframe-larger-than=196608 -Werror=frame-larger-than
      -I"$out" -I"$data" -I. -Ivendor/dekui/externals/mm3d-imgui -Ivendor/dekui -I"$src" -DANDROID -DTERMINA_SESSION -DTERMINA_BOOT
      -DTERMINA_DIRECT -DTERMINA_NATIVE_SCENE -DSARIA_GAME_RECOMP -DSARIA_ENTRY_COUNT=1349233)
target="$out/libsaria_port.so"
"$tools/aarch64-linux-android28-clang++" "${opts[@]}" -shared -static-libstdc++ mm_digits.cpp "$out/dek_font.cpp" \
    -ffunction-sections -fdata-sections -Wl,--gc-sections,-z,defs,-z,now,-z,relro,-z,noexecstack,-z,max-page-size=16384 \
    -Wl,-soname,libsaria_port.so fresh.cpp phone/bridge.S phone/helpers.cpp offline/assets.cpp \
    port/{files,saves,audio,sources}.cpp port/android/session.cpp port/render/{device,effects}.cpp \
    "$renderer/runtime.cpp" offline/shaders.{cpp,S} -lvulkan -laaudio -landroid -llog -o "$target"
"$tools/llvm-readelf" -W -l -d -h "$target" > "$out/session.elf"
"$tools/llvm-nm" -D --defined-only "$target" > "$out/session.exports"
python3 -B - "$out" <<'PY'
from pathlib import Path
import re,sys
out=Path(sys.argv[1])
elf=(out/'session.elf').read_text()
exports=(out/'session.exports').read_text()
if 'AArch64' not in elf or 'TEXTREL' in elf or 'DYN' not in elf:
    raise ValueError('unexpected ELF target')
loads=[row.split() for row in elf.splitlines() if row.strip().startswith('LOAD ')]
if not loads or any(r[-1]!='0x4000' or 'W' in ''.join(r[6:]) and 'E' in ''.join(r[6:]) for r in loads):
    raise ValueError('bad load segment')
methods=set(re.findall(r'\bnative \w+(?:\[\])? (\w+)\(',Path('port/android/GameActivity.java').read_text()))
actual=set(re.findall(r'\bJava_org_saria_termina_GameActivity_(\w+)',exports))
if not methods or methods!=actual:
    raise ValueError((methods-actual,actual-methods))
for lib in ('libvulkan.so','libaaudio.so','libandroid.so'):
    if '['+lib+']' not in elf:raise ValueError(lib)
print('Unified Android arm64 module,',len(methods),'JNI methods,',len(loads),'16 KiB aligned segments, Vulkan and AAudio linked')
PY
