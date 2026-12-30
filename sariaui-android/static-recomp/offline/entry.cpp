// SPDX-License-Identifier: GPL-2.0-or-later
#include "api.hpp"
#include "../phone/native.hpp"
namespace saria {
#ifdef SARIA_LOCAL_IMPORT
extern "C" const U *saria_entries, *saria_code;
extern "C" const unsigned char *saria_initial_data;
#else
extern "C" const U saria_entries[], saria_code[];
extern "C" const unsigned char saria_initial_data[];
#endif

extern "C" __attribute__((visibility("default"))) U saria_initial_size() {
    return SARIA_INITIAL_BYTES;
}
extern "C" __attribute__((visibility("default"))) bool saria_initialize(unsigned char* ram,U size) {
#ifdef SARIA_LOCAL_IMPORT
    if (!saria_initial_data) return false;
#endif
    if (!ram || size<SARIA_INITIAL_BYTES) return false;
    std::memcpy(ram,saria_initial_data,SARIA_INITIAL_BYTES);
    return true;
}

extern "C" Status saria_start(Context* c,U pc) {
#ifdef SARIA_LOCAL_IMPORT
    if (!saria_code || !saria_entries) return invalid_input;
#endif
    if (!c || !c->ram || c->base!=phone::base || c->size<SARIA_INITIAL_BYTES ||
        Wide(c->base)+c->size>(Wide{1}<<32) || c->access || c->reservation ||
        c->read_pages || c->permissions || !c->remaining || c->remaining>0x7fffffff) return invalid_input;
    // Unbound services return a request to the caller. A native host may
    // alternatively bind a synchronous implementation before entering.
    c->scheduled=!c->service;
    c->svc=c->fault_pc=c->missing_target=0;
    c->dispatched=0;
    const Wide budget=c->remaining--;
    auto status=phone::phone_enter(c,saria_entries,saria_code,SARIA_ENTRY_COUNT,pc);
    // Every offline slot decrements x25 once, even for skipped predicates.
    // Unsigned subtraction includes any overshoot at the next poll.
    c->dispatched=budget-1-c->remaining;
    c->remaining=c->dispatched>=budget?0:budget-c->dispatched;
    return status;
}
extern "C" Status saria_run(Context* c) { return saria_start(c,phone::base); }
}
