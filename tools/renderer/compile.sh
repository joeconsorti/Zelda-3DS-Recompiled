#!/bin/bash
# SPDX-License-Identifier: GPL-2.0-or-later
set -euo pipefail
dest=$(realpath -m "$1")
src=$(dirname "$(realpath "$0")")
cache=$(realpath -m "${2:-$dest/downloads}")
mkdir -p "$dest" "$cache"
sdk=vulkan-sdk-1.4.309.0
extract() {
    local dir="$1" package="$2" digest="$3"
    local archive="$cache/$package.tar.gz"
    if ! test -f "$archive"; then
        curl -fsSL "https://codeload.github.com/KhronosGroup/$package/tar.gz/refs/tags/$sdk" -o "$archive"
    fi
    echo "$digest  $archive" | sha256sum -c -
    if ! test -d "$dir"; then
        mkdir -p "$dir"
        tar -xzf "$archive" --strip-components=1 -C "$dir"
    fi
}
tree="$dest/source"
extract "$tree" glslang 0637ee88ce58a998e4bd9cb76f73f3a8aeadb56f0826faf0dd369710edc263eb
extract "$tree/External/spirv-tools" SPIRV-Tools 6b8577054c575573ead3ad71cb6a2c0b3397b64c746cc3c99e48cc5e324c1b55
extract "$tree/External/spirv-tools/external/spirv-headers" SPIRV-Headers a96f8b4f2dfb18f7432e5c523e220ab0075372a9509e0c25fbff21c76af0de7c
if ! grep -q 'add_library(localglsl ' "$tree/CMakeLists.txt"; then
    cat >> "$tree/CMakeLists.txt" <<'CMAKE'
add_library(localglsl SHARED local_compiler.cpp)
target_include_directories(localglsl PRIVATE .)
target_link_libraries(localglsl PRIVATE glslang glslang-default-resource-limits)
set_target_properties(localglsl PROPERTIES CXX_STANDARD 17)
if(WIN32)
    set_target_properties(localglsl PROPERTIES PREFIX "")
    target_link_options(localglsl PRIVATE -static -s)
else()
    target_link_options(localglsl PRIVATE -static-libstdc++ -Wl,-z,max-page-size=16384 -s)
endif()
CMAKE
fi
cp "$src/compiler.cpp" "$tree/local_compiler.cpp"
for target in ${TARGETS:-android windows}; do
    flags=()
    if [[ $target == android ]]; then
        tools=$ANDROID_NDK_HOME/toolchains/llvm/prebuilt/linux-x86_64/bin
        flags+=(-DCMAKE_SYSTEM_NAME=Linux -DCMAKE_SYSTEM_PROCESSOR=aarch64
            -DCMAKE_C_COMPILER="$tools/aarch64-linux-android28-clang"
            -DCMAKE_CXX_COMPILER="$tools/aarch64-linux-android28-clang++"
            -DCMAKE_AR="$tools/llvm-ar" -DCMAKE_RANLIB="$tools/llvm-ranlib")
    elif [[ $target == windows ]]; then
        flags+=(-DCMAKE_SYSTEM_NAME=Windows -DCMAKE_SYSTEM_PROCESSOR=x86_64
            -DCMAKE_C_COMPILER=x86_64-w64-mingw32-gcc-posix
            -DCMAKE_CXX_COMPILER=x86_64-w64-mingw32-g++-posix
            -DCMAKE_RC_COMPILER=x86_64-w64-mingw32-windres)
    else exit 1; fi
    cmake -S "$tree" -B "$dest/$target" -G Ninja -DCMAKE_BUILD_TYPE=Release \
        -DCMAKE_CXX_FLAGS_RELEASE="-O1 -DNDEBUG" -DCMAKE_C_FLAGS_RELEASE="-O1 -DNDEBUG" \
        -DCMAKE_POSITION_INDEPENDENT_CODE=ON -DENABLE_GLSLANG_BINARIES=OFF -DENABLE_GLSLANG_JS=OFF \
        -DSPIRV_SKIP_TESTS=ON -DSPIRV_SKIP_EXECUTABLES=ON -DENABLE_HLSL=OFF -DGLSLANG_TESTS=OFF \
        -DENABLE_OPT=ON -DENABLE_SPVREMAPPER=OFF -DBUILD_TESTING=OFF -DGLSLANG_ENABLE_INSTALL=OFF \
        -DCMAKE_COMPILE_WARNING_AS_ERROR=OFF -DSPIRV_WERROR=OFF "${flags[@]}"
    cmake --build "$dest/$target" --target localglsl -j "${JOBS:-4}"
    if [[ $target == android ]]; then
        cp "$dest/android/liblocalglsl.so" "$dest/"
    else
        cp "$dest/windows/localglsl.dll" "$dest/"
    fi
done
