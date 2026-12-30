// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include "startup_threads.hpp"
#include "fresh_bindings.hpp"

namespace saria::win64 {
inline Status mmStartup(Startup& boot,Context& c,const Program& game,U bytes) {
    auto& ram=boot.ram;
    if(!ram.put(0x1ff80040,port::Memory::heapLimit))return bad_memory;
    auto& events=boot.events;
    StartupThreads tasks;
    bool active=false,resource=false,powerOpen=false,connected=false,registered=false;
    U savedLR{},notification{},normal{},linear{},used=bytes,pc=phone::base;
    constexpr U powerHandle=0x03000003;

    for(unsigned n=0;n<1000;++n) {
        auto status=game.run(c,pc);
        #include "mm_constructors.inc"
        if(status!=kernel_call)return status;
        pc=c.fault_pc+4;
        auto& r=c.r;
        switch(c.svc) {
        case 8:if(tasks.launch(c,pc,ram,events))continue;break;
        case 0x24:if(tasks.wait(c,pc,events))continue;break;
        case 0x28:{
            Wide ticks=boot.ticks();
            r[0]=U(ticks);r[1]=U(ticks>>32);continue;
        }
        #include "mm_services.inc"
        }
        return status;
    }
    return limit;
}
}
