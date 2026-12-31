#!/bin/bash
# SPDX-License-Identifier: GPL-2.0-or-later
# Capture the real map compositor on a host Vulkan device without a save.
set -euo pipefail
here=$(cd "$(dirname "$0")";pwd)
O="$here/../../sariaui-android/static-recomp"
renderer="$here/../renderer"
native=$(realpath "${OOT_NATIVE:?Supply the private OOT3D reference build}")
out=$(realpath -m "$1")
T=$(mktemp -d)
trap 'python3 -c "import shutil,sys;shutil.rmtree(sys.argv[1])" "$T"' EXIT
mkdir -p "$out"
cd "$T"
export MESA_SHADER_CACHE_DIR="$T/cache"
export LP_NUM_THREADS=${LP_NUM_THREADS:-2}
game=oot
modules=$native
if [[ -n ${OOT_GROUPS:-} ]]; then
    game=oot-win
    modules=$OOT_GROUPS
fi
python3 -B "$renderer/profile_build.py" "$game" "$native" "$modules" common
python3 -B "$renderer/split.py" "$native" "$modules" ref --private-test-fixture "$T/fixture"
art="$O/port/android/hyrule.jpg"
identify -quiet -format '%wx%h' "$art" | grep -qx 1920x1080
convert "$art" -depth 8 rgba:art.rgba
g++ -std=c++20 -Icommon -I"$renderer" -I"$O" -I"$O/../src" -I"${VKROOT:-/usr/include}" -I"$native" \
    -DZELDA_LOCAL_RENDERER "$O"/port/render/{device,effects}.cpp "$O"/offline/{assets.cpp,shaders.cpp,shaders.S} \
    "$renderer/runtime.cpp" "$here/hyrule_capture.cpp" -l:libvulkan.so.1 -lcrypto -o capture
./capture fixture art.rgba shots
for image in shots/*.rgba; do
    name=$(basename "$image" .rgba)
    size=1280x720
    if [[ $name == width-* ]];then size=${name#width-}x720;fi
    convert -size "$size" -depth 8 "rgba:$image" -alpha off -sampling-factor 4:4:4 -quality 95 -strip "$out/$name.jpg"
done
montage "$out"/area-{0..11}.jpg -tile 4x3 -crop 312x258+954+100 -background '#102b24' -geometry '+4+4' \
    -sampling-factor 4:4:4 -quality 96 -strip "$out/locations.jpg"
sha256sum "$art" | cut -d' ' -f1 >"$out/map.sha256"
