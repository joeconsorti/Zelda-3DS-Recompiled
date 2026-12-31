#!/bin/sh
# SPDX-License-Identifier: GPL-2.0-or-later
# Cross-test the production ARM64 entry and emergency path without title data.
set -eu
cd "$(dirname "$0")"/..
src=$PWD
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT
${HOST_CXX:-c++} -O2 -std=c++20 ../offline/emit.cpp ../phone/compiler.cpp -o "$tmp/emit"
cd "$tmp"
python3 - <<'PY'
import struct,subprocess,pathlib
words=[
 0xe3a0700c,0xe754f110,0xe755f130,0xe2877001,0xe12fff1e,
 0xe6802411,0xe6803451,0xe2900001,0x13a06001,0xe12fff1e,
 0xe6808051,0xe12fff1e,0xe754f110,0xffffffff,0xe12fff1e,
 *([0xe754f110]*5),0xe12fff1e,
 0xe12fff33,0xe2800001,0xe12fff14,0xe3a00008,0xe2800003,0xe12fff1e,0xe754f110]
for name in ('text','initial'):
 pathlib.Path(name+'.bin').write_bytes(struct.pack('<28I',*words))
subprocess.run(['./emit','112'],check=True)
p=pathlib.Path('entries.bin')
entries=list(struct.unpack('<28I',p.read_bytes()))
assert entries[1]==entries[2]==0xffffffff
for i in (5,6,7,8,10,24,25,26):
 assert entries[i]!=0xffffffff
 entries[i]=0xffffffff
p.write_bytes(struct.pack('<28I',*entries))
PY
${ARM64_CXX:-aarch64-linux-gnu-g++} ${ARM64_FLAGS:-} -std=c++20 -O2 -static -DSARIA_GAME_RECOMP \
    -DSARIA_ENTRY_COUNT=28 -DSARIA_INITIAL_BYTES=112 "$src/tests/emergency.cpp" "$src/emergency.cpp" \
    "$src/../offline/entry.cpp" "$src/../offline/image.S" "$src/../phone/helpers.cpp" "$src/../phone/bridge.S" -o test
${ARM64_RUN:-qemu-aarch64} ./test
