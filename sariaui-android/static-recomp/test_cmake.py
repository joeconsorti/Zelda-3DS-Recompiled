# SPDX-License-Identifier: GPL-2.0-or-later
"""Verify that an Android NDK consumer can link and regenerate a static module."""
from pathlib import Path
import os
import struct
import subprocess
import tempfile

root=Path(__file__).resolve().parent
ndk=Path(os.environ['ANDROID_NDK_HOME'])
with tempfile.TemporaryDirectory() as tmp:
    d=Path(tmp)
    text=d/'input.bin'
    def write(value):
        text.write_bytes(struct.pack('<5I',0xe92d4010,0xeb000000,0xe8bd8010,0xe3a00000|value,0xe12fff1e))
    write(23)
    (d/'app.cpp').write_text("""
#include "runtime.hpp"
extern "C" unsigned run_native(saria::Context* c) { return saria::saria_run(c); }
""")
    (d/'CMakeLists.txt').write_text(f"""
cmake_minimum_required(VERSION 3.22)
project(Consumer LANGUAGES CXX)
add_subdirectory("{root}" compiler)
add_library(client SHARED app.cpp)
target_link_libraries(client PRIVATE saria_static)
""")
    build=d/'build'
    subprocess.run(['cmake','-S',d,'-B',build,
                    f'-DCMAKE_TOOLCHAIN_FILE={ndk}/build/cmake/android.toolchain.cmake',
                    '-DANDROID_ABI=arm64-v8a','-DANDROID_PLATFORM=android-26',
                    '-DCMAKE_BUILD_TYPE=Release',f'-DSARIA_TEXT={text}',
                    '-DSARIA_BASE=0x1000','-DSARIA_ENTRY=0x1000','-DSARIA_WORDS_PER_UNIT=2'],check=True)
    def compile_client():
        subprocess.run(['cmake','--build',build,'--parallel','2'],check=True)
        assert (build/'libclient.so').is_file()
        return (build/'compiler/libsaria_static.so').read_bytes()
    original=compile_client()
    write(29)
    assert compile_client()!=original
    text.write_bytes(struct.pack('<I',0xffffffff))
    assert subprocess.run(['cmake','--build',build],capture_output=True).returncode
    print('Android CMake client linked, regenerated changed text and rejected unsupported code')
