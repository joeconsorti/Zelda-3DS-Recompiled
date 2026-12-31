// SPDX-License-Identifier: GPL-2.0-or-later
#include "emergency.hpp"
#include "emergency_leaf.hpp"
#include "arm_recovery.hpp"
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
    if(!c.scheduled || !budget || c.size<SARIA_INITIAL_BYTES ||
       (reason!=unsupported && reason!=bad_target) ||
       (reason==bad_target && c.missing_target==0xfffffff0u))return 0;
    const U target=reason==bad_target?c.missing_target:c.fault_pc;
    const U site=c.fault_pc,lr=c.r[14];
    auto count=recoverLeaf(*this,c,reason,elapsed,budget,phone::base,{saria_entries,SARIA_ENTRY_COUNT},
        [](U off,U& word){std::memcpy(&word,saria_initial_data+off,4);return true;},true);
    U kind=FallbackLog::Arm;
    if(!count && reason==bad_target && allowCall(elapsed)){
        count=armLeaf(c,{reinterpret_cast<const U*>(saria_initial_data),SARIA_ENTRY_COUNT},
                      {saria_entries,SARIA_ENTRY_COUNT},phone::base,budget);
        if(count){kind=FallbackLog::Interpreter;recordCall(elapsed,count);}
    }
    log.record(kind,target,site,lr,count,count?ok:reason,
        {reinterpret_cast<const U*>(saria_initial_data),SARIA_ENTRY_COUNT},phone::base);
    if(!count)return 0;
#ifdef __ANDROID__
    auto next=c.fault_pc,pc=target;
    __android_log_print(ANDROID_LOG_WARN,"Saria","CPU fallback %08x (%u slots), resuming AOT at %08x",pc,count,next);
#endif
    return count;
}
}
