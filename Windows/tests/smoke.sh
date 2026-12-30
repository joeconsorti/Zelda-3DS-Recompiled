#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-2.0-or-later
# Usage: smoke.sh <distribution root> <title> <Windows input path> <new Windows test folder>
set -euo pipefail
game=$2
case $game in MM3D|OOT3D) ;; *) exit 2;; esac
exe="$1/$game/$game.exe"
env -u TMPDIR "$WINE" "$exe" "$3" --output "$4"
env -u TMPDIR "$WINE" "$exe" --verify --output "$4"
