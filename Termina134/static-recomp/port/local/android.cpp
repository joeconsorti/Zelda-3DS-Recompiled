// SPDX-License-Identifier: GPL-2.0-or-later
#include <Python.h>
#include <jni.h>
#include <android/log.h>
#include <sys/mman.h>

namespace saria {
namespace {
struct Utf {
    JNIEnv* env;
    jstring input;
    const char* value;
    Utf(JNIEnv* e,jstring s):env(e),input(s),value(e->GetStringUTFChars(s,nullptr)){}
    ~Utf(){if(value)env->ReleaseStringUTFChars(input,value);}
};
void error(const char* reason){
    __android_log_print(ANDROID_LOG_ERROR,"MMImport","%s",reason);
}
}
#define METHOD(name) extern "C" JNIEXPORT jboolean JNICALL Java_org_saria_termina_GameInstall_##name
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
}
