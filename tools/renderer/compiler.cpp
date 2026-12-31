// SPDX-License-Identifier: GPL-2.0-or-later
// Compile generated fragment programs only during local import.
#include <glslang/Public/ShaderLang.h>
#include <glslang/Public/ResourceLimits.h>
#include <SPIRV/GlslangToSpv.h>
#include <cstring>
#include <cstdio>
#include <vector>
#ifdef _WIN32
#define API __declspec(dllexport)
#else
#define API __attribute__((visibility("default")))
#endif
extern "C" API int compile_fragment(const char* source, int optimize, void* out, int capacity, char* log, int logSize) {
    static const bool initialized = glslang::InitializeProcess();
    if (!initialized || !source || !out || !log || logSize < 1 || capacity < 1) return -1;
    glslang::TShader shader(EShLangFragment);
    shader.setStrings(&source, 1);
    shader.setEnvInput(glslang::EShSourceGlsl, EShLangFragment, glslang::EShClientVulkan, 100);
    shader.setEnvClient(glslang::EShClientVulkan, optimize ? glslang::EShTargetVulkan_1_1 : glslang::EShTargetVulkan_1_0);
    shader.setEnvTarget(glslang::EShTargetSpv, optimize ? glslang::EShTargetSpv_1_3 : glslang::EShTargetSpv_1_0);
    auto flags = EShMessages(EShMsgSpvRules | EShMsgVulkanRules);
    if (!shader.parse(GetDefaultResources(), 110, false, flags)) {
        snprintf(log,logSize,"%s",shader.getInfoLog());
        return -2;
    }
    glslang::TProgram prog;
    prog.addShader(&shader);
    if (!prog.link(flags)) {
        snprintf(log,logSize,"%s",prog.getInfoLog());
        return -3;
    }
    glslang::SpvOptions opts;
    opts.disableOptimizer=false;
    opts.optimizeSize=optimize != 0;
    std::vector<unsigned> words;
    glslang::GlslangToSpv(*prog.getIntermediate(EShLangFragment), words, &opts);
    if (words.empty() || words.size() > size_t(capacity)/4) return -4;
    memcpy(out,words.data(),words.size()*4);
    return int(words.size()*4);
}
