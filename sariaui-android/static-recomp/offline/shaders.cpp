// SPDX-License-Identifier: GPL-2.0-or-later
#include "api.hpp"
#ifdef ZELDA_LOCAL_RENDERER
#include "renderer_runtime.hpp"
#endif
namespace saria {
extern "C" const U saria_shader_words[];
namespace {
struct Shader { const char* name; U offset, bytes; };
constexpr Shader shaders[] = {
#include "shaders.inc"
};
}
constexpr U commonCount=sizeof(shaders)/sizeof(Shader);
extern "C" U saria_shader_count() {
#ifdef ZELDA_LOCAL_RENDERER
    return commonCount+U(zelda::renderer::programs.size());
#else
    return commonCount;
#endif
}
extern "C" const char* saria_shader_name(U index) {
    if(index<commonCount)return shaders[index].name;
#ifdef ZELDA_LOCAL_RENDERER
    if(index<saria_shader_count())return zelda::renderer::programs[index-commonCount].name.c_str();
#endif
    return nullptr;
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
#ifdef ZELDA_LOCAL_RENDERER
    if(name)if(auto* module=zelda::renderer::lookup(name)){
        *byte_size=U(module->words.size()*4);
        return module->words.data();
    }
#endif
    return nullptr;
}
}
