#!/usr/bin/env bash
set -eu
here=$(cd "$(dirname "$0")"/.. && pwd)
out=$1
mkdir -p "$out"/{OOT3D,MM3D}
oot="${O:-$here/../sariaui-android/static-recomp}"
mm="${M:-$here/../Termina134/static-recomp}"
flags=(-std=c++20 -O2 -ffp-contract=off -static -shared -s -Wl,--export-all-symbols)
compiler=${CXX:-x86_64-w64-mingw32-g++-posix}
"$compiler" "${flags[@]}" -DTERMINA_BOOT -DTERMINA_DIRECT -DTERMINA_OBSERVE "$mm"/{phone/compiler.cpp,port/local/mm_compile.cpp,port/host/geometry.cpp,mm_pixels.cpp} -o "$out/MM3D/converter.dll"
"$compiler" "${flags[@]}" -DSARIA_GAME_RECOMP -DSARIA_PORT -DSARIA_LOCAL_IMPORT -DSARIA_ENTRY_COUNT=992874 -DSARIA_INITIAL_BYTES=4567040 -I"$oot" -I"$oot/../src" "$here/src/oot_convert.cpp" "$oot"/{phone/compiler.cpp,port/host/textures.cpp,port/host/geometry.cpp} -o "$out/OOT3D/converter.dll"
