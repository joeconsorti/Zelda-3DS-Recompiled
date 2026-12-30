#!/bin/bash
set -eu
cd "$(dirname "$0")/.."
tools=$ANDROID_NDK_HOME/toolchains/llvm/prebuilt/linux-x86_64/bin
out=$I/android
python3 -B port/local/build_import.py "$PY" "$H" "$out"
cxx=("$tools/aarch64-linux-android28-clang++" -std=c++20 -O2 -ffp-contract=off -shared -static-libstdc++ -fPIC -Wl,-z,defs,-z,max-page-size=16384)
"${cxx[@]}" -DTERMINA_BOOT -DTERMINA_DIRECT -DTERMINA_OBSERVE phone/compiler.cpp port/local/mm_compile.cpp port/host/geometry.cpp mm_pixels.cpp -o "$out/libconvert.so"
"${cxx[@]}" -I"$PY/include/python3.14" -L"$PY/lib" port/local/android.cpp -lpython3.14 -llog -o "$out/libmmimport.so"
cp "$PY/lib/libpython3.14.so" "$out/"
python3 -B - "$out" <<'PY'
import os,shutil,sys
from pathlib import Path
from port.local.bootstrap import Extensions
finder=Extensions('')
for lib in (Path(os.environ['PY'])/'lib/python3.14/lib-dynload').glob('*.so'):
    spec=finder.find_spec(lib.name.split('.')[0],None)
    if spec:shutil.copyfile(lib,sys.argv[1]+spec.origin)
PY
"$tools/llvm-nm" -D "$out/libmmimport.so" | grep Java_org_saria_termina_GameInstall_convert
python3 -B verification/display_program.py stamp "$out"
