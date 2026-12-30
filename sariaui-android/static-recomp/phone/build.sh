#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-2.0-or-later
set -euo pipefail
cd "$(dirname "$0")"
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT
tools="$ANDROID_HOME/build-tools/35.0.0"
jar="$ANDROID_HOME/platforms/android-35/android.jar"
ndk="$ANDROID_NDK_HOME/toolchains/llvm/prebuilt/linux-x86_64/bin"
mkdir -p "$tmp/lib/arm64-v8a" "$tmp/classes"
"$ndk/aarch64-linux-android26-clang++" -std=c++20 -O2 -fPIC -shared -static-libstdc++ \
  -Wl,-z,max-page-size=16384 -Wl,--no-undefined -fvisibility=hidden \
  compiler.cpp helpers.cpp bridge.S jni.cpp display.cpp -lEGL -lGLESv3 \
  -o "$tmp/lib/arm64-v8a/libsaria_phone.so"
javac --release 11 -classpath "$jar" -d "$tmp/classes" Cartridge.java Main.java
"$tools/d8" --lib "$jar" --min-api 26 --output "$tmp" "$tmp"/classes/org/saria/recomp/*.class
"$tools/aapt2" link -I "$jar" --manifest AndroidManifest.xml -o "$tmp/app.apk"
(cd "$tmp" && zip -q app.apk classes.dex lib/arm64-v8a/libsaria_phone.so)
"$tools/zipalign" -f -P 16 4 "$tmp/app.apk" "$tmp/aligned.apk"
# This isolated compiler test has its own ephemeral identity, no production keys.
keytool -genkeypair -keystore "$tmp/test.jks" -storepass testonly -keypass testonly \
  -alias startup -dname "CN=Saria startup test" -validity 365 -keyalg RSA -keysize 2048
"$tools/apksigner" sign --ks "$tmp/test.jks" --ks-pass pass:testonly \
  --out Saria-Startup-Test.apk "$tmp/aligned.apk"
"$tools/apksigner" verify --verbose Saria-Startup-Test.apk
