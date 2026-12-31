#!/usr/bin/env bash
set -eu
here=$(cd "$(dirname "$0")"/.. && pwd)
out=$1
mkdir -p "$out"
python3 -B "$here/tools/cursor.py" "$out/pointer.cur"
python3 -B "$here/tools/settings.py" "$out" "${O:-$here/../sariaui-android/static-recomp}" "${M:-$here/../Termina134/static-recomp}"
python3 -B "$here/tools/grove.py" "$out" "${O:-$here/../sariaui-android/static-recomp}" "${M:-$here/../Termina134/static-recomp}"
printf '101 CURSOR "%s/pointer.cur"\n' "$out" > "$out/pointer.rc"

for game in OOT3D MM3D; do
  flags=()
  cp "$out/pointer.rc" "$out/game.rc"
  # Reuse the two application marks at native Windows shell and title-bar sizes.
  mark="${O:-$here/../sariaui-android/static-recomp}/port/android/res/drawable-nodpi/saria_lost_woods_art.webp"
  if [[ $game == MM3D ]]; then
    mark="${M:-$here/../Termina134/static-recomp}/port/android/res/drawable-nodpi/moon_mask.png"
  fi
  layers=("$mark")
  if [[ $game == MM3D ]]; then
    # Flatten the same three-stop radial backdrop as Android's grove.xml.
    inkscape "$here/src/grove_icon.svg" --export-type=png -o "$out/field.png"
    layers=("$out/field.png" "$mark" -compose over -composite)
  fi
  convert "${layers[@]}" -alpha on -type TrueColorAlpha -depth 8 \
    -define icon:auto-resize=256,128,96,64,48,40,32,28,24,20,16 "$out/$game.ico"
  printf '1 ICON "%s/%s.ico"\n' "$out" "$game" >> "$out/game.rc"
  printf '203 RCDATA "%s/fonts/NotoSerif-Regular.ttf"\n204 RCDATA "%s/fonts/Roboto-Medium.ttf"\n205 RCDATA "%s/vendor/dekui/externals/rocknroll-one/latin.ttf"\n' "$here" "$here" "${M:-$here/../Termina134/static-recomp}" >> "$out/game.rc"
  cp "${M:-$here/../Termina134/static-recomp}/vendor/dekui/externals/mm3d-imgui/imstb_truetype.h" "$out/"
  art="${O:-$here/../sariaui-android/static-recomp}/port/android/hyrule.jpg"
  if [[ $game == MM3D ]];then
    art="${M:-$here/../Termina134/static-recomp}/port/android/map/termina.png"
    cat "$out/map_layers.rc" >> "$out/game.rc"
  fi
  printf '202 RCDATA "%s"\n' "$art" >> "$out/game.rc"
  cat >> "$out/game.rc" <<RC
601 DIALOGEX 0, 0, 263, 111
STYLE 0x80C800C0
CAPTION "Chest randomizer"
FONT 10, "Segoe UI"
BEGIN
    LTEXT "Shuffle optional chest rewards. Each seed has its own save slots. Enter the same seed to resume.", -1, 10, 10, 243, 29
    LTEXT "Seed", -1, 10, 51, 31, 14
    EDITTEXT 602, 43, 48, 112, 17, 0x50012080
    PUSHBUTTON "Roll seed", 603, 163, 47, 88, 19
    PUSHBUTTON "Back", 2, 102, 81, 70, 20
    DEFPUSHBUTTON "Play", 1, 181, 81, 70, 20
END
1 VERSIONINFO
FILEVERSION 0,1,4,0
PRODUCTVERSION 0,1,4,0
FILEFLAGSMASK 0x3fL
FILEFLAGS 0x2L
FILEOS 0x40004L
FILETYPE 0x1L
BEGIN
  BLOCK "StringFileInfo"
  BEGIN
    BLOCK "040904b0"
    BEGIN
      VALUE "FileDescription", "$game Recompiled"
      VALUE "FileVersion", "Alpha 0.1.4"
      VALUE "ProductName", "Zelda 3DS Recompiled"
      VALUE "ProductVersion", "Alpha 0.1.4"
      VALUE "OriginalFilename", "$game.exe"
    END
  END
  BLOCK "VarFileInfo"
  BEGIN
    VALUE "Translation", 0x0409, 1200
  END
END
RC
  x86_64-w64-mingw32-windres --preprocessor="cpp" "$out/game.rc" -O coff -o "$out/pointer.o"
  if [[ $game == MM3D ]]; then flags+=(-DTERMINA_BOOT); fi
  mkdir -p "$out/$game"
  "${CXX:-x86_64-w64-mingw32-g++-posix}" -I"$out" -std=c++20 -O2 -municode -mwindows -Wl,--stack,16777216 -s -static "${flags[@]}" "$here/src/windows.cpp" "$out/pointer.o" -lgdiplus -lgdi32 -lole32 -lxinput9_1_0 -lshell32 -luuid -lcomdlg32 -o "$out/$game/$game.exe"
done
