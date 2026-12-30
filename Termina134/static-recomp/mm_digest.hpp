// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include <string>
#include <span>
#include <cstdint>
#ifdef __ANDROID__
#include <jni.h>
inline thread_local JavaVM* dekVm{};
#else
#include <openssl/sha.h>
#endif

// This runs only on a new candidate sheet. The SHA-256 allow list lives
// upstream. Neither a matching size nor a matching game address is enough.
inline std::string dekDigest(std::span<const std::uint8_t> bytes){
    unsigned char result[32]{};
#ifdef __ANDROID__
    if(!dekVm)return {};
    JNIEnv* e=nullptr;
    const auto status=dekVm->GetEnv(reinterpret_cast<void**>(&e),JNI_VERSION_1_6);
    if(status==JNI_EDETACHED){
        if(dekVm->AttachCurrentThread(&e,nullptr)!=JNI_OK)return {};
    }else if(status!=JNI_OK)return {};
    bool ok=false;
    if(e->PushLocalFrame(10)==0){
        do{
            auto cls=e->FindClass("java/security/MessageDigest");
            if(!cls)break;
            auto get=e->GetStaticMethodID(cls,"getInstance","(Ljava/lang/String;)Ljava/security/MessageDigest;");
            if(!get)break;
            auto digest=e->GetMethodID(cls,"digest","([B)[B");
            if(!digest)break;
            auto alg=e->NewStringUTF("SHA-256");
            if(!alg)break;
            auto instance=e->CallStaticObjectMethod(cls,get,alg);
            if(e->ExceptionCheck()||!instance)break;
            auto input=e->NewByteArray(bytes.size());
            if(!input)break;
            e->SetByteArrayRegion(input,0,bytes.size(),reinterpret_cast<const jbyte*>(bytes.data()));
            if(e->ExceptionCheck())break;
            auto hash=static_cast<jbyteArray>(e->CallObjectMethod(instance,digest,input));
            if(e->ExceptionCheck()||!hash||e->GetArrayLength(hash)!=32)break;
            e->GetByteArrayRegion(hash,0,32,reinterpret_cast<jbyte*>(result));
            ok=!e->ExceptionCheck();
        }while(false);
        e->PopLocalFrame(nullptr);
    }
    if(e->ExceptionCheck())e->ExceptionClear();
    if(status==JNI_EDETACHED)dekVm->DetachCurrentThread();
    if(!ok)return {};
#else
    if(!SHA256(bytes.data(),bytes.size(),result))return {};
#endif
    std::string hex;
    for(auto byte:result){
        static constexpr char digits[]="0123456789abcdef";
        hex+=digits[byte>>4];hex+=digits[byte&15];
    }
    return hex;
}
