// SPDX-License-Identifier: GPL-2.0-or-later
#include "api.hpp"
namespace saria {
extern "C" const U saria_shader_words[];
namespace {
struct Shader { const char* name; U offset, bytes; };
constexpr Shader shaders[] = {
#include "shaders.inc"
};
}
extern "C" U saria_shader_count() { return sizeof(shaders)/sizeof(Shader); }
extern "C" const char* saria_shader_name(U index) {
    return index<saria_shader_count()?shaders[index].name:nullptr;
}
extern "C" const U* saria_shader(const char* name,U* byte_size) {
    if (!byte_size) return nullptr;
    *byte_size=0;
    if (name) for (auto& shader:shaders) {
        if (!std::strcmp(name,shader.name)) {
            *byte_size=shader.bytes;
            return saria_shader_words+shader.offset;
        }
    }
    return nullptr;
}
}
