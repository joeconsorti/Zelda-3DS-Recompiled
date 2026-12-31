#!/bin/bash
# SPDX-License-Identifier: GPL-2.0-or-later
# Run once per profile with the same inputs as profile_build.py.
set -euo pipefail
here=$(cd "$(dirname "$0")";pwd)
work=$(mktemp -d)
trap 'python3 -c "import shutil,sys;shutil.rmtree(sys.argv[1])" "$work"' EXIT
python3 -B "$here/profile_build.py" "$1" "$2" "$3" "$work/profile"
python3 -B "$here/split.py" "$2" "$3" "$work/common" --private-test-fixture "$work/fixture"
cmp "$work/common/cache.sha256" "$work/profile/cache.sha256"
g++ -O2 -std=c++20 "$here/test_cache.cpp" -lcrypto -o "$work/test"
"$work/test" "$work/fixture" "$work/profile/cache.sha256"
g++ -O2 -std=c++20 -I"$work/profile" "$here/runtime.cpp" "$here/test_runtime.cpp" -lcrypto -o "$work/native"
"$work/native" "$work/fixture"
