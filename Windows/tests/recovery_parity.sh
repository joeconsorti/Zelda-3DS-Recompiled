#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-2.0-or-later
# Compare both production gap handlers with synthetic input only.
set -euo pipefail
win=$(cd "$(dirname "$0")"/.. && pwd)
out=$(mktemp -d)
trap 'rm -rf "$out"' EXIT
read -ra arm_flags <<< "${ARM64_FLAGS:-}"
for title in oot mm; do
  if [[ $title == mm ]]; then
    root=$win/../Termina134/static-recomp
    flags=(-DTERMINA_BOOT -DTERMINA_DIRECT -DTERMINA_OBSERVE)
  else
    root=$win/../sariaui-android/static-recomp
    flags=(-DSARIA_PORT -DSARIA_GAME_RECOMP -DSARIA_LOCAL_IMPORT -DSARIA_ENTRY_COUNT=992874 -DSARIA_INITIAL_BYTES=4567040)
  fi
  common=(-std=c++20 -O2 -ffp-contract=off -static -I"$root" -I"$win/src")
  "${WIN_CXX:-x86_64-w64-mingw32-g++-posix}" "${common[@]}" "${flags[@]}" -I"$root/phone" \
    -I"$root/../src" -I"$win/src/wincompat" "$win/tests/recovery.cpp" "$win/src/backend.cpp" \
    "$root/phone/helpers.cpp" -o "$out/$title-dispatch.exe"
  "${WIN_RUN:-wine}" "$out/$title-dispatch.exe"
  "${WIN_CXX:-x86_64-w64-mingw32-g++-posix}" "${common[@]}" "$win/tests/gap_parity.cpp" -o "$out/$title.exe"
  "${ARM64_CXX:-aarch64-linux-gnu-g++}" "${common[@]}" "${arm_flags[@]}" "$win/tests/gap_parity.cpp" -o "$out/$title"
  "${WIN_RUN:-wine}" "$out/$title.exe" | tr -d '\r' > "$out/$title.win"
  "${ARM64_RUN:-qemu-aarch64}" "$out/$title" > "$out/$title.arm"
  test "$(wc -l < "$out/$title.arm")" -eq 5
  diff -u "$out/$title.arm" "$out/$title.win"
  echo "$title passed 5,120 ARM64 and Windows x64 gap comparisons"
done
