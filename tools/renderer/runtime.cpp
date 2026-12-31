// SPDX-License-Identifier: GPL-2.0-or-later
#include "renderer_runtime.hpp"
#include <algorithm>
#include <mutex>

namespace zelda::renderer {
template<class Hash> static bool install(Bytes input,Hash hash) {
    static std::mutex lock;
    std::lock_guard<std::mutex> guard(lock);
    Digest pin;
    static_assert(sizeof(profile::pin)==sizeof(pin));
    std::copy_n(profile::pin,pin.size(),pin.begin());
    // The process can recreate the activity. Keep pointers stable while
    // already-created Vulkan devices refer to their original programs.
    if(!programs.empty()){
        Digest got{};
        return hash(input,got) && got==pin;
    }
    Cache c;
    if(!c.load(input,pin,hash) || c.modules.size()!=profile::modules ||
       c.index.size()!=entries.size() || c.keys.size()!=keys.size() ||
       c.states.size()!=states.size() || c.ui.size()!=interfaces.size() ||
       c.shaders.size()!=stages.size() || c.simple.size()!=simple.size() ||
       c.routes.size()!=routes.size() || c.lighting.size()!=lighting.size() ||
       c.groups.size()!=groups.size())return false;
    decltype(stages) names{};
    decltype(desktop) grouped{};
    for(size_t i=0;i<names.size();++i){
        auto* p=c.find("port/material-"+std::to_string(c.shaders[i])+".frag");
        if(!p)return false;
        names[i]=p->name.c_str();
    }
    for(size_t i=0;i<grouped.size();++i){
        auto* p=c.find("pc/"+std::to_string(i)+".frag");
        if(!p)return false;
        grouped[i]=p->name.c_str();
    }
    auto fill=[](auto& dst,const auto& src){std::copy(src.begin(),src.end(),dst.begin());};
    fill(entries,c.index);fill(keys,c.keys);fill(states,c.states);
    fill(interfaces,c.ui);fill(simple,c.simple);fill(routes,c.routes);
    fill(lighting,c.lighting);fill(groups,c.groups);
    programs.swap(c.modules);
    stages=names;desktop=grouped;
    return true;
}
}
#if defined(__ANDROID__)
#include <jni.h>
#ifdef TERMINA_BOOT
#define BIND_GRAPHICS Java_org_saria_termina_GameActivity_bindRenderer
#else
#define BIND_GRAPHICS Java_org_saria_port_GameInstall_bindRenderer
#endif
// Java computes SHA-256 on the same private byte array on the installer
// worker. Compare against the immutable native release pin before decoding.
extern "C" JNIEXPORT jboolean JNICALL BIND_GRAPHICS(JNIEnv* env,jclass,jbyteArray data,jbyteArray digest) try {
    if(!data || !digest || env->GetArrayLength(digest)!=32)return false;
    auto n=env->GetArrayLength(data);
    if(n<8 || n>32*1024*1024)return false;
    std::vector<std::uint8_t> bytes(n);
    env->GetByteArrayRegion(data,0,n,reinterpret_cast<jbyte*>(bytes.data()));
    if(env->ExceptionCheck())return false;
    return zelda::renderer::install(bytes,[&](auto,auto& result){
        env->GetByteArrayRegion(digest,0,32,reinterpret_cast<jbyte*>(result.data()));
        return !env->ExceptionCheck();
    });
}catch(...){return false;}
#else
#include <openssl/sha.h>
#ifdef _WIN32
#define EXPORT_RENDERER __declspec(dllexport)
#else
#define EXPORT_RENDERER
#endif
extern "C" EXPORT_RENDERER int installRenderer(const std::uint8_t* data,size_t size) try {
    return data && zelda::renderer::install({data,size},[](auto input,auto& result){
        return !!SHA256(input.data(),input.size(),result.data());
    });
}catch(...){return 0;}
#endif
