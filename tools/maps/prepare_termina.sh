#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-2.0-or-later
# Inputs are the artist's original PNGs. Keep the masters outside the checkout.
set -euo pipefail
[[ $# == 3 ]] || { echo "Usage: $0 cursed.png restored.png output_directory" >&2;exit 1; }
printf '%s  %s\n' e1bb39d6999f08c355bdf55ac00d7a58ffdfaf62c015bfb035791dff36174361 "$1" \
    2174c713e987f349b8afa892218e2883a995fa99e006934b2dea434bd6f80b3f "$2" | sha256sum -c -
tmp=$(mktemp -d)
trap 'rm -rf -- "$tmp"' EXIT
export MAGICK_TMPDIR="$tmp"
scale(){ convert "$1" -alpha off -filter Lanczos -resize 3840x2160 -depth 8 -strip -define png:exclude-chunk=date,time PNG24:"$2"; }
scale "$1" "$tmp/termina.png"
scale "$2" "$tmp/reference.png"
# Android owns the packing layout. Generated desktop resources use the same rows.
src="$(dirname "$0")/../../Termina134/static-recomp/port/android/TerminaMap.java"
layers=()
while read -r name x y w h; do
    file="$tmp/$name.png"
    convert "$tmp/reference.png" -crop "${w}x${h}+$x+$y" +repage -strip -define png:exclude-chunk=date,time PNG24:"$file"
    layers+=("$file" -geometry "+$x+$y" -composite)
done < <(sed -nE 's/.*new Patch\([1248],"([a-z_]+)",([0-9]+),([0-9]+),([0-9]+),([0-9]+)\).*/\1 \2 \3 \4 \5/p' "$src")
# A strict pixel match catches even one missed pixel at the edge of a region.
convert "$tmp/termina.png" "${layers[@]}" -depth 8 RGB:- | cmp - <(convert "$tmp/reference.png" -depth 8 RGB:-)
mkdir -p "$3"
cp "$tmp"/termina*.png "$3/"
echo "Verified all 8,294,400 pixels of the restored map"
