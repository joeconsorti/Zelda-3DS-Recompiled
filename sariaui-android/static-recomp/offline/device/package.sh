#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-2.0-or-later
# Private, disposable diagnostic. Never add the generated APK or its input to Git.
set -euo pipefail
dir=$(realpath "$(dirname "$0")")
cd "${1:?pass the private output directory containing libsaria_image.so}"
test -s libsaria_image.so
test ! -e Saria-native-check.apk
tools="${ANDROID_BUILD_TOOLS:-$ANDROID_HOME/build-tools/35.0.0}"
jar="${ANDROID_JAR:-$ANDROID_HOME/platforms/android-35/android.jar}"
ndk="$ANDROID_NDK_HOME/toolchains/llvm/prebuilt/linux-x86_64/bin"
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT
lib="$tmp/lib/arm64-v8a"
mkdir -p "$lib" "$tmp/classes"
cp libsaria_image.so "$lib"
"$ndk/aarch64-linux-android28-clang++" -O2 -std=c++20 -shared -fPIC -static-libstdc++ \
  -Wl,-z,defs,-z,relro,-z,now,-z,noexecstack,-z,max-page-size=16384 -fvisibility=hidden \
  "$dir/jni.cpp" "$dir/../check_game.cpp" "$dir/../test_gpu.cpp" \
  -L"$lib" -lsaria_image -lvulkan -o "$lib/libsaria_checks.so"
java -m jdk.compiler/com.sun.tools.javac.Main -source 11 -target 11 -Xlint:-options \
  -classpath "$jar" -d "$tmp/classes" "$dir/Main.java"
"$tools/d8" --lib "$jar" --min-api 28 --output "$tmp" "$tmp"/classes/org/saria/offline/check/*.class
"$tools/aapt2" link -I "$jar" --manifest "$dir/AndroidManifest.xml" -o "$tmp/app.apk"
(cd "$tmp" && zip -q app.apk classes.dex lib/arm64-v8a/*.so)
"$tools/zipalign" -f -P 16 4 "$tmp/app.apk" "$tmp/aligned.apk"
keytool -genkeypair -keystore "$tmp/test.jks" -storepass testonly -keypass testonly \
  -alias check -dname "CN=Saria private offline check" -validity 365 -keyalg RSA -keysize 2048
"$tools/apksigner" sign --ks "$tmp/test.jks" --ks-pass pass:testonly \
  --out "$tmp/check.apk" "$tmp/aligned.apk"
"$tools/apksigner" verify --verbose "$tmp/check.apk"
cp "$tmp/check.apk" Saria-native-check.apk
