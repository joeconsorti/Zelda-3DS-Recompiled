# Building Alpha 0.1.1

The code targets Android arm64 and Windows x64. The build host is Linux x86-64. These instructions describe the developer toolchain. The release packages have their own offline importers.

Use compatible US Rev 1 cartridge images for the private reference builds. Keep cartridge images, prepared data, screen captures, credentials and compiler output **outside this checkout**. Never check the work directory into Git. A fresh workspace needs multiple gigabytes of scratch space.

## Toolchain

- Python 3.11 or later, Pillow, NumPy and Capstone for host-side tools. The Android runtime prefix is CPython 3.14 built for aarch64-linux-android. Set PY to that prefix with its include, lib and lib-dynload directories.
- C++20, GCC, CMake, Ninja, curl, OpenSSL development headers, Make, glslangValidator, SPIR-V tools, Vulkan development headers, Java 21 and Android SDK 35. Set ANDROID_JAR, ANDROID_BUILD_TOOLS and ANDROID_NDK_HOME. The NDK needs the LLVM aarch64 Android API 28 tools.
- For Windows use the POSIX-threaded x86_64-w64-mingw32 toolchain, Inkscape, ImageMagick with the convert utility and the official CPython 3.14.0 amd64 embeddable ZIP. The staging script checks the runtime checksum. Set PYTHON_WINDOWS to the ZIP path.

Start in the repository root. Set W to an absolute, private scratch directory, OOT_CART and MM_CART to the matching inputs, and KEYSTORE and KEY_ALIAS to your own Android signing key and alias. Set the Android and Windows tool variables described above. Signing credentials are read through standard input.

```bash
export SRC="$PWD/sariaui-android" D="$PWD/Windows"
export O="$SRC/static-recomp" M="$PWD/Termina134/static-recomp"
export R="$W/android" H="$W/mm/data" I="$W/mm" TMPDIR="$W"
export MM_NATIVE="$R/native65" OOT_NATIVE="$R/oot168"
export OOT_MATERIAL_DATA="$W/oot" VKROOT=/usr/include
export CXX=x86_64-w64-mingw32-g++-posix JAVAC=javac
export RENDERER_COMPILERS="$W/compilers"
mkdir -p "$W"
bash tools/renderer/compile.sh "$RENDERER_COMPILERS"
python3 -B tools/prepare.py oot "$OOT_CART" "$W"
python3 -B tools/prepare.py mm "$MM_CART" "$W"
```

The host uses a separate process for each game. MM3D checks that the importer's local Thumb translation reproduces the reference compiler output. The shipping installer needs only address metadata and compiler code to perform this step on the player's own input.

The [local renderer](tools/renderer/README.md) uses pinned source archives for the compiler. Start with a fresh compiler directory or regenerate it when changing versions. Only the target compiler libraries are packaged. The host reference builds establish dimensions and digests for the native loaders. Keep the reference tables and specialized modules private.

## Android

```bash
python3 -B "$O/port/local_release.py" "$R/renderer" "$PY" "$OOT_NATIVE" \
  "$R/Ocarina-of-Time-3D-Recompiled-168.apk" "$KEYSTORE" "$KEY_ALIAS"
bash "$M/verification/build_import.sh"
bash "$M/verification/mist_shaders.sh" "$H"
bash "$M/verification/link_session.sh" "$H" "$H" "$SRC" "$H" "$MM_NATIVE"
bash "$M/verification/test_apk.sh" "$MM_NATIVE" "$I/android" "$SRC" \
  "$KEYSTORE" "$KEY_ALIAS" "$R/Majoras-Mask-3D-Recompiled-65.apk" 65
```

Use the existing package names during local development. A package signed with a different key cannot upgrade an official install. Back up saves before changing installs.

## Windows and packaging

Windows/tools/play.sh reads a private shell environment file at W/wenv. It can be empty if the paths and variables above are exported and the tools are on PATH. Use a clean build directory. Set the SIGNER constant in Windows/tools/channel.py to the SHA-256 certificate fingerprint of your **own** development key for local signing. Keep that check enabled.

```bash
touch "$W/wenv"
python3 -B Windows/tests/settings_parity.py
python3 -B Windows/tools/paired.py "$R" "$PYTHON_WINDOWS" "$W/packages" --scratch "$W"
```

The Windows build regenerates native code and settings bindings, builds the launchers, and stages the import runtime from the verified Android packages. It also checks the compiler, loader digest, importer, notices, maps and absence of private renderer records in all four packages. The output location must be new. The release uses friendly APK filenames after verifying and signing.

## Release checks

Check the build inventory recursively, including the embedded Python archives, native modules and artwork. Compare with private reference inputs, review matching strings and byte sequences, verify licensing, check repository history and verify signatures and SHA-256 sums. Test first import, reloading prepared data and saves in disposable profiles. Compilation and packaging scripts alone do not perform this entire review.

For changes to illustrated maps, run the [map and preview checks](tools/maps/README.md) before packaging.
