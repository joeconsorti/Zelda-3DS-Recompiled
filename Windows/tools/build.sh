#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-2.0-or-later
set -euo pipefail
here=$(cd "$(dirname "$0")"/.. && pwd)
output=${1:?Specify a new output directory}
python_zip=${2:?Specify the official CPython 3.14.0 Windows amd64 embeddable ZIP}
android=${3:-"$here/../Android-56-159"}
if [[ -e $output ]]; then echo 'Choose a new output directory.' >&2; exit 1; fi
mkdir -p "$output"
python3 -B "$here/tools/stage.py" "$output" "$python_zip" "$android"
for stage in converters launchers cpu; do
  bash "$here/tools/$stage.sh" "$output"
done

export D="$here" O="${O:-$here/../sariaui-android/static-recomp}" M="${M:-$here/../Termina134/static-recomp}"
: "${W:?Set W to the private release staging directory}"
bash "$here/tools/play.sh"
bash "$here/tools/plates.sh"
cp "$W/play/mm/play.dll" "$output/MM3D/"
cp "$W/play/oot/play.dll" "$output/OOT3D/"
cp "$W/plates.zip" "$output/MM3D/runtime/"
