// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include "../runtime.hpp"
namespace saria {
extern "C" {
__attribute__((visibility("default"))) U saria_initial_size();
__attribute__((visibility("default"))) bool saria_initialize(unsigned char* ram,U size);
// Returned words are in the ELF read-only segment for the library's lifetime.
__attribute__((visibility("default"))) U saria_shader_count();
__attribute__((visibility("default"))) const char* saria_shader_name(U index);
__attribute__((visibility("default"))) const U* saria_shader(const char* name,U* byte_size);
}
}
