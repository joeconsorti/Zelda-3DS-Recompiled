// SPDX-License-Identifier: GPL-2.0-or-later
#include <jni.h>
#include "runner.hpp"
#define SARIA_EMBED_HOST
#define SARIA_DRAW
#include "../startup_host.cpp"
#include <memory>
using namespace saria::phone;
static const Executable* current{};
static std::mutex session;
namespace saria {
extern "C" Status saria_start(Context* c,U pc){return current->run(c,pc);}
}
static constexpr U text_bytes=3971496, image_bytes=4567040;
static void error(JNIEnv* env,const char* msg) {
    if(!env->ExceptionCheck())env->ThrowNew(env->FindClass("java/lang/IllegalStateException"),msg);
}
extern "C" JNIEXPORT jbyteArray JNICALL Java_org_saria_recomp_Main_compile
(JNIEnv* e,jclass,jbyteArray image) {
    try {
        if(e->GetArrayLength(image)!=image_bytes)throw std::runtime_error("Invalid input");
        std::vector<U> text(text_bytes/4);
        e->GetByteArrayRegion(image,0,text_bytes,reinterpret_cast<jbyte*>(text.data()));
        if(e->ExceptionCheck())return nullptr;
        auto module=compile(text,profile(text));
        auto out=e->NewByteArray(text_bytes+module.words.size()*4);
        if(!out)return nullptr;
        e->SetByteArrayRegion(out,0,text_bytes,reinterpret_cast<jbyte*>(module.offsets.data()));
        e->SetByteArrayRegion(out,text_bytes,module.words.size()*4,reinterpret_cast<jbyte*>(module.words.data()));
        return out;
    }catch(const std::exception& ex){error(e,ex.what());return nullptr;}
}
extern "C" JNIEXPORT jstring JNICALL Java_org_saria_recomp_Main_execute
(JNIEnv* e,jclass,jbyteArray image,jbyteArray verified,jstring path,jlong start,jlong length,jintArray screen) {
    std::lock_guard guard(session);
    try {
        if(e->GetArrayLength(screen)!=96000||e->GetArrayLength(image)!=image_bytes||e->GetArrayLength(verified)!=text_bytes+6241504)
            throw std::runtime_error("Invalid module");
        std::vector<U> buf(e->GetArrayLength(verified)/4);
        e->GetByteArrayRegion(verified,0,buf.size()*4,reinterpret_cast<jbyte*>(buf.data()));
        if(e->ExceptionCheck())return nullptr;
        std::span<const U> all(buf);
        Executable code(all.first(text_bytes/4),all.subspan(text_bytes/4));
        Host host;
        e->GetByteArrayRegion(image,0,image_bytes,reinterpret_cast<jbyte*>(host.ram.data()));
        if(e->ExceptionCheck())return nullptr;
        auto name=e->GetStringUTFChars(path,nullptr);
        if(!name)return nullptr;
        std::unique_ptr<FILE,int (*)(FILE*)> rom(std::fopen(name,"rb"),std::fclose);
        e->ReleaseStringUTFChars(path,name);
        if(!rom||start<0||length<=0||std::fseek(rom.get(),0,SEEK_END)||start>std::ftell(rom.get())-length)
            throw std::runtime_error("Game data unavailable");
        host.rom=rom.get();host.rom_start=start;host.rom_length=length;
        host.store(0x1ff80040,0x4000000);
        Host::Task task(&host,0);
        task.c.r[13]=Host::stack;
        current=&code;
        auto status=code.run(&task.c,Host::base);
        host.stop();current=nullptr;
        if(host.screen.size()==96000) {
            e->SetIntArrayRegion(screen,0,96000,reinterpret_cast<const jint*>(host.screen.data()));
            if(e->ExceptionCheck())return nullptr;
        }
        const bool worker=host.failed;
        char msg[640];
        std::snprintf(msg,sizeof(msg),
            "Startup test 3  •  %s%s\nStatus %u\nPC %08x   target %08x\nSVC %02x   IPC %08x\n"
            "%llu main-thread instructions\n%u filesystem reads, %llu bytes\n"
            "%zu PICA writes, texture transfers %u\n%u draws, %u covered samples\n"
            "%u screen transfers, LCD %s\nPICA register %03x  •  %u vertices\n%s",
            worker?"Worker  •  ":"",worker?host.workerReason:
                (status==limit?"Reached startup test instruction limit":task.reason(status)),
            U(worker?host.workerStatus:status),worker?host.workerPc:task.c.fault_pc,
            worker?host.workerTarget:task.c.missing_target,worker?host.workerSvc:task.last,worker?host.workerIpc:task.ipc,
            static_cast<unsigned long long>(5000000-task.c.remaining),host.reads,
            static_cast<unsigned long long>(host.bytes_read),host.pica.writes.size(),host.transfers,
            host.renderer.draws,host.renderer.samples,host.screenTransfers,host.lcdBlack?"blanked":"on",
            host.pica.blocked,host.pica.vertices,host.request);
        return e->NewStringUTF(msg);
    }catch(const std::exception& ex){error(e,ex.what());return nullptr;}
}
