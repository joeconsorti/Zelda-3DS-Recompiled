#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-2.0-or-later
# Portable checks with no graphics device or game files. An optional argument
# adds the instruction guard checks on a privately prepared US 1.1 image.
set -euo pipefail
cd "$(dirname "$0")/.."
out=$(mktemp -d "${TMPDIR:-/tmp}/dek-check.XXXXXXXX")
trap 'rm -rf -- "$out"' EXIT
python3 -B verification/dek_profile.py --check
echo 'Generated C++ and Java settings match DekUI'
"${HOST_CXX:-g++}" -std=c++20 -DTERMINA_SESSION -I"${SARIA_SOURCE:-../../sariaui-android/src}" verification/single_screen.cpp -o "$out/single_screen"
"$out/single_screen"
mkdir "$out/saves"
"${HOST_CXX:-g++}" -std=c++20 -Ivendor/dekui verification/dek_saves.cpp port/saves.cpp -o "$out/dek_saves"
"$out/dek_saves" "$out/saves"
for check in atlas dek_controls dek_prices dek_light dek_behavior dek_reminder dek_dialogue check_presentation dek_sites;do
    if [[ $check == dek_sites && $# == 0 ]];then continue;fi
    "${HOST_CXX:-g++}" -std=c++20 -Ivendor/dekui -I"${SARIA_SOURCE:-../../sariaui-android/src}" "verification/$check.cpp" -o "$out/$check"
    "$out/$check" "$@"
done
"${JAVAC:-javac}" -d "$out" port/android/{DekLayout,TouchMap,ScreenMap,PreparedGame,PlaybackState,TerminaMap}.java \
    port/tests/{ScreenMap,TouchMap,PreparedGame,TerminaMap}Test.java
for check in ScreenMap TouchMap PreparedGame TerminaMap;do
    "${JAVA:-java}" -Djava.io.tmpdir="$out" -ea -cp "$out" "org.saria.termina.${check}Test"
done
