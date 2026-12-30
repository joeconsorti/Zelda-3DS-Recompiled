#!/bin/bash
set -eu
art=$M/port/android
cat "$(dirname "$0")"/Sheets.java >"$W/Sheets.java"
sed -n '/^final class InventoryArt/,$p' "$art/InventoryArt.java" |sed 's/class InventoryArt {/class InventoryArt extends ScreenMap {/' >>"$W/Sheets.java"
echo 'class ScreenMap {' >>"$W/Sheets.java"
grep -E '^    static (final int (GEAR=|GEAR_SHIFT=|TAB_WIDTH=)|boolean book\()' "$art/ScreenMap.java" >>"$W/Sheets.java"
echo '}' >>"$W/Sheets.java"
java -Djava.awt.headless=true -Djava.io.tmpdir="$W" "$W/Sheets.java" "$M/vendor/dekui/externals/rocknroll-one/latin.ttf" "$W/plates.zip"
