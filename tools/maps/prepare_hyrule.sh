#!/bin/bash
# SPDX-License-Identifier: GPL-2.0-or-later
# Convert the approved artwork once. Both targets use this exact JPEG.
set -euo pipefail
input=$(realpath "$1")
out=$2
if [[ $(identify -quiet -format '%wx%h %[opaque]' "$input") != '3664x2062 True' ]]; then
    echo 'Check composition, aspect and alpha before using a different master.' >&2
    exit 1
fi
convert "$input" -alpha off -filter Lanczos -resize '1920x1080^' -gravity center \
    -extent 1920x1080 -colorspace sRGB -sampling-factor 4:4:4 -quality 96 -strip -interlace None "$out"
sha256sum "$input" "$out"
