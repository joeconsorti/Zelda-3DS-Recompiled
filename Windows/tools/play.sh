#!/bin/bash
set -eu
export D=$(cd "$(dirname "$0")"/..; pwd)
stage=$W/play
mkdir -p "$stage"
cd "$stage"
# Preserve the native directories verified by the paired builder.
mm_input=${MM_NATIVE:-}
oot_input=${OOT_NATIVE:-}
source "$W/wenv"
if [[ -n $mm_input ]]; then export MM_NATIVE="$mm_input"; fi
if [[ -n $oot_input ]]; then export OOT_NATIVE="$oot_input"; fi
python3 -B "$D/tools/settings.py" "$stage" "$O" "$M"
export TMPDIR="$stage"
export VKROOT=${VKROOT:-/usr/include}
if [ ! -d vulkan ];then ln -s "$VKROOT/vulkan" vulkan; ln -s "$VKROOT/vk_video" vk_video;fi
for g in oot mm; do
 mkdir -p "$g"
 (
 cd "$g"
 src=$O
 test -e src || ln -s "$O/../src" src
 if [[ $g = mm ]];then src=$M;fi
 python3 -B "$D/tools/refresh.py" "$src"
 flags="-I. -I$stage -I$D/src -I$D/src/wincompat -Itree -Itree/phone -DANDROID -DSARIA_GAME_RECOMP -DVK_USE_PLATFORM_WIN32_KHR -DSARIA_TEST_HEADLESS"
 files="compiler.cpp tree/phone/helpers.cpp $D/src/backend.cpp tree/port/render/device.cpp tree/port/render/effects.cpp tree/port/files.cpp tree/port/audio.cpp tree/port/sources.cpp tree/port/saves.cpp tree/offline/assets.cpp tree/offline/shaders.cpp $D/src/desktop.cpp"
 if [[ $g = mm ]]; then
  gen=${MM_NATIVE:-$W/android/native56}
  # Resolve both "vendor/dekui/mm3d/..." and "mm3d/..." to the same staged
  # headers. The deeper external dependencies remain in the source tree.
  flags="$flags -I$gen -I$W/mm/data -Itree/vendor/dekui -I$M/vendor/dekui -I$M/vendor/dekui/externals/mm3d-imgui -DTERMINA_BOOT -DTERMINA_OBSERVE -DTERMINA_SESSION -DTERMINA_DIRECT -DTERMINA_NATIVE_SCENE -DSARIA_ENTRY_COUNT=1349233"
  files="tree/fresh.cpp $D/src/sensors.cpp $files tree/mm_digits.cpp $gen/dek_font.cpp"
 else
  gen=${OOT_NATIVE:-$W/android/oot159}
  if [[ "$D/src/filter.glsl" -nt groups/scene_groups.inc || ! -f groups/scene_groups.inc || "$D/tools/scene_shaders.py" -nt groups/scene_groups.inc || "$gen/shaders.bin" -nt groups/scene_groups.inc || "$O/port/render/ui.frag" -nt groups/scene_groups.inc ]]; then
    python3 -B "$D/tools/scene_shaders.py" "$O" "$gen" "${OOT_MATERIAL_DATA:-$PWD/install/data}" "$PWD/groups" >&2
  fi
  flags="$flags -I$gen -DSARIA_PORT -DSARIA_LOCAL_IMPORT -DSARIA_ENTRY_COUNT=992874 -DSARIA_INITIAL_BYTES=4567040"
  files="tree/port/platform.cpp $files tree/port/frame.cpp tree/port/plus_assets.cpp $O/../src/oot3d/hd_rupee_font.cpp $O/../src/oot3d/hd_font_artwork.cpp $O/../src/oot3d/hd_system_font.cpp"
 fi
 renderer="$D/../tools/renderer"
 if [[ $g = oot ]];then
   python3 -B "$renderer/profile_build.py" oot-win "$gen" "$PWD/groups" "$PWD/common" >&2
 else
   python3 -B "$renderer/profile_build.py" mm "$W/mm/data" "$gen" "$PWD/common" >&2
 fi
 flags="-DZELDA_LOCAL_RENDERER -I$PWD/common -I$renderer $flags"
 files="$files $renderer/runtime.cpp"
 blob=$PWD/common/shaders.bin
 echo ".section .rdata; .balign 16; .globl saria_shader_words; saria_shader_words:; .incbin \"$blob\"" > shaders.S
 test spv.o -nt "$blob" && test spv.o -nt shaders.S || "$CXX" -c shaders.S -o spv.o
 flags="$flags -I$O/../src"
 if [[ ! -f flags || $(cat flags) != "$flags" ]];then echo "$flags" >flags;fi
 echo "$files" >files
 for f in $files;do
  o=$(basename "$f" .cpp)
  if [[ ! -f $o.d || flags -nt $o.o ]] ||
      ! make -rs -q -f "$o.d" --eval="$o.o: ; @:" "$o.o" 2>/dev/null; then
    echo "$PWD $f $o";continue
  fi
  if [[ $o = device || $o = effects || $o = desktop ]];then
    if [[ $D/src/scene_batch.hpp -nt $o.o || tree/port/render/device.hpp -nt $o.o || tree/port/render/pipeline_store.hpp -nt $o.o || ( $g = oot && groups/scene_groups.inc -nt $o.o ) || ( $o = desktop && ( "$stage/$g-tuning.inc" -nt $o.o || "$stage/rows.inc" -nt $o.o || $D/src/tuning.hpp -nt $o.o || $D/src/status.inc.hpp -nt $o.o || $D/src/heartbeat.hpp -nt $o.o || $D/src/display.hpp -nt $o.o || $D/src/sensors.hpp -nt $o.o || $D/src/sound.hpp -nt $o.o || $D/src/preferences.hpp -nt $o.o || $D/src/slot_data.hpp -nt $o.o || $D/src/equipment.inc.hpp -nt $o.o || $D/src/menu_input.inc.hpp -nt $o.o || $D/src/digitizer.hpp -nt $o.o || $D/src/layout.hpp -nt $o.o || "$stage/touch.inc" -nt $o.o ) ) ]];then
      echo "$PWD $f $o";continue
    fi
  fi
  if [[ ( $o = fresh && tree/port/device_request.hpp -nt $o.o ) || ( $o = shaders && $blob -nt $o.o ) ]];then echo "$PWD $f $o";continue;fi
  if [ "$D/src/mouse.h" -nt "$o.o" ] && [[ "$o" = platform || "$o" = fresh || "$o" = desktop ]] || [ ! -e "$o.o" ] || [ "$f" -nt "$o.o" ] || [ "$D/src/wincompat/host.h" -nt "$o.o" ];then
    echo "$PWD $f $o" 
  fi
 done
 ) 
done >queue
xargs -r -P4 -n3 bash -c 'cd "$0"; "$CXX" -w -fmax-errors=14 -std=c++20 -O2 -ffp-contract=off -ffunction-sections -fdata-sections -include "$D/src/wincompat/host.h" $(cat flags) -MMD -MF "$2.d" -MT "$2.o" -c "$1" -o "$2.o" >"$2.log" 2>&1 || { echo "$0 $2 failed"; head -12 "$2.log"; exit 1; }' <queue
for g in oot mm;do
 cd "$stage/$g"
 if test -f desktop.o;then
  { echo 'LIBRARY vulkan-1.dll';echo EXPORTS;x86_64-w64-mingw32-nm -u *.o |awk '/ U vk[A-Z]/{print $NF}'|sort -u; } >vk.def
  x86_64-w64-mingw32-dlltool -d vk.def -l vk.a
  "$CXX" -shared -static -s -Wl,--gc-sections -o play.dll *.o vk.a -lole32 -lbcrypt -lwinmm -lgdi32 -lxinput9_1_0 >link.log 2>&1 || { head -14 link.log; exit 1; }
 fi
done
