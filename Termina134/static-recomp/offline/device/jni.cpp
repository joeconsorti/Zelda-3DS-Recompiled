// SPDX-License-Identifier: GPL-2.0-or-later
#include "../checks.hpp"
#include <jni.h>
#include <mutex>
#include <cstdio>
using namespace saria;
extern "C" JNIEXPORT jstring JNICALL Java_org_saria_offline_check_Main_check(JNIEnv* env,jobject) {
    static std::mutex lock;
    std::lock_guard guard(lock);
    std::string report;
    try {
        Results r;
        check_game(r);
        report="PASS  ARM64 initializers\n"+std::to_string(r.dispatched)+
               " instructions\nStack restored\n\n";
        report+="Embedded SPIR-V modules   "+std::to_string(saria_shader_count())+"\n";
        check_gpu(r,true);
        report+="PASS  Vulkan\n"+r.gpu+"\n"+std::to_string(r.vertices)+
                " vertex programs\n65 vertices each\nTexture conversion verified\nDraw matched 1,024 pixels";
    } catch (const std::exception& e) {
        report+="\nFAIL  ";
        report+=e.what();
    }
    return env->NewStringUTF(report.c_str());
}
