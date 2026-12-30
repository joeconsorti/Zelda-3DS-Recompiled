// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include "port/events.hpp"
#include "port/ranges.hpp"
#include "port/bindings.hpp"
#include <process.h>
#include "port/heaps.hpp"
#include "port/pool.hpp"
#ifdef TERMINA_BOOT
#include "fresh_bindings.hpp"
#endif
namespace saria::win64 {
// Reuse the game's arena allocator and event tokens, including its 32-bit
// address space. Never put Windows HANDLE values in game memory.
struct Startup {
    port::Memory ram;
    port::Events events;
    port::Reservations reservations;
    const std::chrono::steady_clock::time_point epoch=std::chrono::steady_clock::now();
    Wide ticks() const {
        const Wide ns=std::chrono::duration_cast<std::chrono::nanoseconds>(std::chrono::steady_clock::now()-epoch).count();
        return ns/1000000000*268111856+ns%1000000000*268111856/1000000000;
    }
    U count{},duplicates{},first{},firstPC{};
#ifdef TERMINA_BOOT
    U ctors{},presents{};
#else
    #include "oot_arenas.hpp"
#endif
    Context initialize(const char* image,size_t bytes) {
        Context c{};
        if(!ram.attach(c) || c.size<bytes)throw std::runtime_error("Could not allocate game memory");
        std::memcpy(c.ram,image,bytes);
        c.opaque=this;
        c.native_call=dispatch;
        c.scheduled=true;
        c.remaining=10000000;
        return c;
    }
    static Status dispatch(Context& c,U request,U pc) {
        using namespace port;
        auto& self=*static_cast<Startup*>(c.opaque);
        auto& ram=self.ram;
        auto* r=c.r;
        if(!self.first){self.first=request;self.firstPC=pc;}
        switch(request) {
        // A deliberate boundary for the headless startup test. This cannot
        // silently succeed on an unrelated missing or failed platform service.
        case AppStart:return timeslice;
        case ClockTicks:{
            auto t=self.ticks(); r[0]=U(t);r[1]=U(t>>32);++self.count;return ok;
        }
#ifdef TERMINA_BOOT
        case constructors:return timeslice;
        case arenaTrace:{
            auto msg=ram.at(r[0],41);
            if(!msg || std::memcmp(msg,"create: from %p to %p, size of header %d\n",41))return invalid_input;
            break;
        }
        case InitEvents:
            if(!ram.put(0x6b08a4,Events::arbiter))return bad_memory;
            break;
#else
        case StartArenas:
            if(!self.program || !self.startArenas(c))return host_failure;
            ++self.count;
            return ok;
        case OpenPool:
            if(!self.openPool(c))return host_failure;
            break;
        case StartRegions:
            if(!self.reservations.open(ram,0x5b6348,0x10000000,0x4000000) ||
               !self.reservations.open(ram,0x5bdb08,Memory::stackTop-0x2000000,0x2000000))
                return host_failure;
            [[fallthrough]];
        case InitEvents:
            if(!ram.put(0x54ab54,Events::arbiter))return bad_memory;
            break;
#endif
        case CreateEvent:case ThreadIdentity:case ProcessIdentity: {
            if(!ram.at(r[0],4))return bad_memory;
            U id{},result{};
            if(request==CreateEvent)result=self.events.create(r[1],id);
            if(request==ThreadIdentity) {
                result=self.events.duplicateThread(r[1],id);
                if(!result)++self.duplicates;
            }
            if(request==ProcessIdentity) {
                if(r[1]!=0xffff8001u)result=Events::invalid;
                else id=U(_getpid());
            }
            if(!result)ram.put(r[0],id);
            r[0]=result;
            ++self.count;
            return ok;
        }
        default:return host_failure;
        }
        ++self.count;
        r[0]=0;
        return ok;
    }
};
}
