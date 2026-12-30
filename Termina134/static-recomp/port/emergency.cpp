// SPDX-License-Identifier: GPL-2.0-or-later
#include "emergency.hpp"
#include "emergency_leaf.hpp"
#include "../phone/native.hpp"
#include <array>
#include <cstddef>
#include <sys/mman.h>
#include <unistd.h>
#ifdef __ANDROID__
#include <android/log.h>
#endif

namespace saria::port {
#ifdef SARIA_LOCAL_IMPORT
extern "C" const U *saria_entries, *saria_code;
extern "C" const unsigned char *saria_initial_data;
#else
extern "C" const U saria_entries[];
extern "C" const unsigned char saria_initial_data[];
#endif
static_assert(SARIA_ENTRY_COUNT<=SARIA_INITIAL_BYTES/4);
U Emergency::resume(Context& c,Status reason,Wide elapsed,Wide budget){
    if(c.size<SARIA_INITIAL_BYTES)return 0;
    auto count=recoverLeaf(*this,c,reason,elapsed,budget,phone::base,{saria_entries,SARIA_ENTRY_COUNT},
        [](U off,U& word){std::memcpy(&word,saria_initial_data+off,4);return true;});
    if(!count)return 0;
#ifdef __ANDROID__
    auto next=c.fault_pc,pc=next-4*count;
    __android_log_print(ANDROID_LOG_WARN,"Saria","Emergency JIT %08x (%u slots), resuming AOT at %08x",pc,count,next);
#endif
    return count;
}
}
