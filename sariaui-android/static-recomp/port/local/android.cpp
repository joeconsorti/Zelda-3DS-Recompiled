// SPDX-License-Identifier: GPL-2.0-or-later
#include <Python.h>
#include <jni.h>
#include <android/log.h>
#include <sys/mman.h>
#include "../../offline/module.hpp"

namespace saria {
extern "C" {
const U *saria_entries{}, *saria_code{};
const unsigned char *saria_initial_data{};
}
namespace {
struct Utf {
    JNIEnv* env;
    jstring input;
    const char* value;
    Utf(JNIEnv* e,jstring s):env(e),input(s),value(e->GetStringUTFChars(s,nullptr)){}
    ~Utf(){if(value)env->ReleaseStringUTFChars(input,value);}
};
void error(const char* reason){
    __android_log_print(ANDROID_LOG_ERROR,"OotImport","%s",reason);
}
}
#define METHOD(name) extern "C" JNIEXPORT jboolean JNICALL Java_org_saria_port_GameInstall_##name
// All conversion requests run on the same single worker. The Python runtime
// sees only the application-owned stdlib and importer, never the selected URI.
METHOD(convert)(JNIEnv* env,jclass,jstring path,jstring modules,jstring library,jboolean graphics){
    Utf root(env,path),zip(env,modules),lib(env,library);
    if(!root.value || !zip.value || !lib.value)return false;
    static PyThreadState* idle{};
    if(idle)PyEval_RestoreThread(idle);
    else{
        PyConfig cfg;
        PyConfig_InitIsolatedConfig(&cfg);
        cfg.site_import=cfg.write_bytecode=cfg.install_signal_handlers=0;
        cfg.module_search_paths_set=1;
        auto* filename=Py_DecodeLocale(zip.value,nullptr);
        if(!filename){PyConfig_Clear(&cfg);return false;}
        auto status=PyWideStringList_Append(&cfg.module_search_paths,filename);
        PyMem_RawFree(filename);
        if(!PyStatus_Exception(status))status=PyConfig_SetBytesString(&cfg,&cfg.home,root.value);
        if(!PyStatus_Exception(status))status=Py_InitializeFromConfig(&cfg);
        PyConfig_Clear(&cfg);
        if(PyStatus_Exception(status)){error(status.err_msg);return false;}
    }
    PyObject* module=PyImport_ImportModule("bootstrap");
    PyObject* result=module?PyObject_CallMethod(module,graphics?"renderer":"run","ss",root.value,lib.value):nullptr;
    bool ok=result!=nullptr;
    if(!ok){
        PyObject* exc=PyErr_GetRaisedException();
        PyObject* message=exc?PyObject_Str(exc):nullptr;
        if(message)error(PyUnicode_AsUTF8(message));
        Py_XDECREF(message);
        Py_XDECREF(exc);
        PyErr_Clear();
    }
    Py_XDECREF(result);
    Py_XDECREF(module);
    idle=PyEval_SaveThread();
    return ok;
}
METHOD(compile)(JNIEnv* env,jclass,jbyteArray image,jstring path)try{
    if(env->GetArrayLength(image)!=SARIA_INITIAL_BYTES)return false;
    Utf root(env,path);
    if(!root.value)return false;
    std::vector<U> input(SARIA_ENTRY_COUNT);
    env->GetByteArrayRegion(image,0,input.size()*4,reinterpret_cast<jbyte*>(input.data()));
    if(env->ExceptionCheck())return false;
    U literals{},linked{};
    auto code=buildModule(input,literals,linked);
    auto save=[&](const char* file,const std::vector<U>& data){
        std::ofstream out(std::string(root.value)+file,std::ios::binary);
        out.write(reinterpret_cast<const char*>(data.data()),data.size()*sizeof(U));
        out.close();
        return bool(out);
    };
    return save("/arm64.bin",code.words) && save("/entries.bin",code.offsets);
}catch(const std::exception& ex){error(ex.what());return false;}

// The caller verifies the SHA-256 of these exact byte arrays. Never execute
// a file from writable storage. Seal private pages before publishing pointers.
METHOD(bind)(JNIEnv* env,jclass,jbyteArray image,jbyteArray offsets,jbyteArray code){
    if(saria_code)return true;
    if(env->GetArrayLength(image)!=SARIA_INITIAL_BYTES ||
       env->GetArrayLength(offsets)!=4*SARIA_ENTRY_COUNT || env->GetArrayLength(code)!=22098412)return false;
    auto copy=[&](jbyteArray src,bool executable)->void*{
        auto n=env->GetArrayLength(src);
        auto dst=static_cast<jbyte*>(mmap(nullptr,n,PROT_READ|PROT_WRITE,MAP_PRIVATE|MAP_ANONYMOUS,-1,0));
        if(dst==MAP_FAILED)return nullptr;
        env->GetByteArrayRegion(src,0,n,dst);
        if(executable)__builtin___clear_cache((char*)dst,(char*)dst+n);
        if(env->ExceptionCheck() || mprotect(dst,n,PROT_READ|(executable?PROT_EXEC:0))){
            munmap(dst,n);
            return nullptr;
        }
        return dst;
    };
    auto data=copy(image,false);
    if(!data)return false;
    auto table=copy(offsets,false);
    auto text=table?copy(code,true):nullptr;
    if(!text){
        munmap(data,SARIA_INITIAL_BYTES);
        if(table)munmap(table,4*SARIA_ENTRY_COUNT);
        return false;
    }
    saria_initial_data=static_cast<const unsigned char*>(data);
    saria_entries=static_cast<const U*>(table);
    saria_code=static_cast<const U*>(text);
    return true;
}
}
