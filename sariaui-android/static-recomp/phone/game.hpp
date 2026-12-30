// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include "runner.hpp"
#include <algorithm>
#include <limits>

namespace saria::phone {
static_assert(kernel_call==8 && timeslice==9 && bad_target==6 && branch_request==7);

// A service or scheduler event always returns to the platform with the whole
// register file committed. Never treat an LR from a suspended task as an exit.
template<class State, class Bus>
Status run_game(const Executable& code, State& state, Bus& bus, U tls,
                unsigned char* const* pages, U budget, U& elapsed, U& request, U& target, Wide* dispatched=nullptr) {
    if(dispatched)*dispatched=0;
    if(!pages || !budget)return invalid_input;
    Context c{};
    c.scheduled=true;
    c.opaque=&bus;
    c.read_pages=pages;
    if constexpr (requires { bus.DirectPermissions(); }) c.permissions=bus.DirectPermissions();
    c.access=[](void* ctx,U addr,U& value,U size,bool read) {
        return static_cast<Bus*>(ctx)->Access(addr,value,size,read);
    };
    c.reservation=[](void* ctx,U addr,U size,U& value,U source,bool read) {
        return static_cast<Bus*>(ctx)->Reservation(addr,size,value,source,read);
    };
    std::copy_n(state.cpu_registers.begin(),15,c.r);
    std::copy_n(state.fpu_registers.begin(),32,c.fp);
    c.flags=state.cpsr&0xf0000000;
    c.extra_flags=state.cpsr&0x080f0000;
    c.fp_flags=state.fpscr&0xf0000000;
    c.fp_mode=state.fpscr&0x03c00000;
    c.tls=tls;
    c.remaining=budget-1;
    const auto status=code.run(&c,state.cpu_registers[15]);
    if(dispatched)*dispatched=c.dispatched;
    elapsed=U(Wide(budget-1)-c.remaining);
    request=c.svc;
    target=c.missing_target;
    std::copy_n(c.r,15,state.cpu_registers.begin());
    std::copy_n(c.fp,32,state.fpu_registers.begin());
    state.cpsr=(state.cpsr&~0xf80f0000u)|c.flags|c.extra_flags;
    state.fpscr=(state.fpscr&~0xf3c00000u)|c.fp_mode|c.fp_flags;
    state.cpu_registers[15]=c.fault_pc+(status==kernel_call?4:0);
    return status;
}
}
