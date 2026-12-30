#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-2.0-or-later
# Test the compiled worker on synthetic files. No save directory is an input.
set -euo pipefail
tables=$(realpath "${1:?prepared MM tables}")
trusted=$(realpath "${2:?trusted MM compiler output}")
src=$(realpath "${3:?Saria source root}")/src
cd "$(dirname "$0")/.."
work=$(mktemp -d)
flags=(-std=c++20 -ffunction-sections -fdata-sections -DTERMINA_BOOT -DTERMINA_DIRECT
    -DTERMINA_NATIVE_SCENE -DTERMINA_SESSION -DSARIA_GAME_RECOMP -DSARIA_ENTRY_COUNT=1349233
    -I. -I"$tables" -I"$trusted" -Ivendor/dekui -Ivendor/dekui/externals/mm3d-imgui
    -I"$src" -O1 -static -Wl,--gc-sections)
if [[ -n "${SYSROOT:-}" ]];then flags+=("--sysroot=$SYSROOT");fi
"${CXX:-aarch64-linux-gnu-g++}" "${flags[@]}" verification/check_slot_requests.cpp \
    phone/bridge.S phone/helpers.cpp offline/assets.cpp port/{files,saves,audio,sources}.cpp \
    -o "$work/check"
(cd "$trusted" && qemu-aarch64 "$work/check" "$work/slots")
