#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-2.0-or-later
# WINE is the path to wine64 or an equivalent Windows binary runner.
set -euo pipefail
output=$(realpath "${1:?Specify the Win64 build directory}")
scratch=$(mktemp -d)
cd "$scratch"
printf 'not a cartridge' > bad.cci
mkdir existing
printf 'untouched' > existing/check
for title in OOT3D MM3D; do
   exe="$output/$title/$title.exe"
   env -u TMPDIR "$WINE" "$exe" --help | grep -F "$title.exe" > /dev/null
   for dest in existing fresh; do
      result=0
      env -u TMPDIR "$WINE" "$exe" bad.cci --output "$dest" > report 2>&1 || result=$?
      [[ $result == 1 ]] && grep -q 'Session failed:' report || { cat report; exit 1; }
   done
   [[ ! -e fresh && $(cat existing/check) == untouched && $(cat bad.cci) == 'not a cartridge' ]]
   echo "$title rejected bad input and left existing data alone"
done
unlink report
unlink existing/check
unlink bad.cci
rmdir existing
cd "$output"
rmdir "$scratch"
