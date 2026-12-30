// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include <cstdint>
namespace saria::port {
// Consumer thread only. Count submitted source frames, including superseded
// ones, never display pulses. Use a recovery margin to avoid rapid toggling.
struct GameBudget {
    int64_t start{},last{},slow{},healthy{};
    uint64_t base{};
    bool limited{};
    bool allow(int64_t now,uint64_t submitted){
        constexpr int64_t second=1000000000;
        if(!last || now<last || now-last>second || submitted<base){
            *this={now,now,0,0,submitted,false};
            return true;
        }
        last=now;
        auto elapsed=now-start;
        if(elapsed>=second){
            double rate=double(submitted-base)*second/elapsed;
            slow=rate<25 ? slow+elapsed : 0;
            healthy=rate>=27 ? healthy+elapsed : 0;
            if(slow>=7*second)limited=true;
            if(healthy>=3*second)limited=false;
            start=now;base=submitted;
        }
        return !limited;
    }
};
}
