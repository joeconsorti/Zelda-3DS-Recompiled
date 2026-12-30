#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-2.0-or-later
# Use only private, trusted compiler output. The smoke test reads the known
# module a second time as a reference. No mobile files are installed.
set -euo pipefail
tables=$(realpath -s "${1:?prepared tables}")
trusted=$(realpath -s "${2:?trusted local compiler output}")
src=$(realpath -s "${3:?Saria source root}")/src
save=$(realpath -s "${4:?completed private save}")
root=$(realpath -s "${5:?new output directory}")
end=${6:-665}
cd "$(dirname "$0")/.."
mkdir "$root"
mkdir "$root/mm3d"
for f in arm64.bin entries.bin thumb.txt initial.bin pack; do
    test -s "$trusted/$f"
    ln -s "$trusted/$f" "$root/mm3d/$f"
done
test -s "$tables/scene.bin"
ln -s "$tables/scene.bin" "$root/mm3d/scene.bin"
if [[ -z "${MM_EMPTY_SLOT:-}" ]];then cp "$save" "$root/save0.bin";fi
python3 -B - "$root" <<'PY'
import sys
from pathlib import Path
from check_saved_route import controls,SWAMP
import os
controls(Path(os.environ['MM_ROUTE']) if 'MM_ROUTE' in os.environ else SWAMP,Path(sys.argv[1]))
PY
if [[ -n "${MM_RESUME_TEST:-}" || -n "${MM_CYCLE_RELOAD:-}" ]]; then
    # Always use copies in a fresh replay directory. Remain on the preview
    # until frame 320, then enter play and check consumption at the end.
    cp "$(dirname "$save")/.cycle0.v1" "$root/.cycle0.v1"
    if [[ -n "${MM_SLOT_UP:-}" ]];then
        printf '\n230 40\n234 0\n' >>"$root/pad"
    fi
fi
flags=(-std=c++20 -ffunction-sections -fdata-sections -DTERMINA_BOOT -DTERMINA_DIRECT
       -DTERMINA_NATIVE_SCENE -DTERMINA_SESSION -DSARIA_GAME_RECOMP -DSARIA_ENTRY_COUNT=1349233
       -I. -I"$tables" -Ivendor/dekui -I"$src" -Os -static -Wl,--gc-sections)
if [[ -n "${MM_PICKUP_REPLAY:-}" ]];then flags+=(-DMM_PICKUP_REPLAY);fi
if [[ -n "${MM_FLYOUT:-}" ]];then flags+=(-DMM_FLYOUT);fi
if [[ -n "${SYSROOT:-}" ]];then flags+=("--sysroot=$SYSROOT");fi
"${CXX:-aarch64-linux-gnu-g++}" "${flags[@]}" fresh.cpp verification/check_live.cpp phone/bridge.S \
    phone/helpers.cpp offline/assets.cpp port/{files,saves,audio,sources}.cpp -o "$root/play"
if [[ -n ${MM_PREPARE_ONLY:-} ]];then exit 0;fi
qemu-aarch64 "$root/play" "$root" "$trusted" "$root" "$end" run > "$root/live.log" 2>&1
grep -E '^(Presented |Stopped rc=)' "$root/live.log"
if [[ "$end" == 665 && -z "${MM_EMPTY_SLOT:-}" ]];then cmp "$save" "$root/save0.bin";fi
