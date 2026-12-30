#!/usr/bin/env bash
set -eu
here=$(cd "$(dirname "$0")"/.. && pwd)
out=$1
for game in OOT3D MM3D; do
  if [[ $game == MM3D ]]; then
    root=${M:-$here/../Termina134/static-recomp}
    flags=(-DTERMINA_BOOT -DTERMINA_DIRECT -DTERMINA_OBSERVE)
  else
    root=${O:-$here/../sariaui-android/static-recomp}
    flags=(-DSARIA_PORT -DSARIA_GAME_RECOMP -DSARIA_LOCAL_IMPORT -DSARIA_ENTRY_COUNT=992874 -DSARIA_INITIAL_BYTES=4567040)
  fi
  mkdir -p "$out/$game"
  temp=$(mktemp -d)
  python3 "$here/tools/bridge.py" "$root" "$temp/compiler.cpp"
  "${CXX:-x86_64-w64-mingw32-g++-posix}" -std=c++20 -O2 -ffp-contract=off -s -static -shared "${flags[@]}" -I"$temp" -I"$root" -I"$root/phone" -I"$root/../src" -I"$here/src" -I"$here/src/wincompat" "$temp/compiler.cpp" "$root/phone/helpers.cpp" "$here/src/backend.cpp" "$here/tests/cpu_probe.cpp" -o "$out/$game/probe.dll"
  for file in "$temp"/{*.inc,compiler.cpp}; do if [[ -f $file ]]; then unlink "$file"; fi; done
  rmdir "$temp"
done
