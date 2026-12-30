// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include <atomic>
#include <cmath>
#include <bit>
#include <cstdint>

namespace saria::port {
// Only advance the live typewriter's budget. Choices, script pauses, sounds,
// control codes and page acknowledgement remain in the native state machine.
struct RevealClock {
    static inline std::atomic<int> mode{0};
    unsigned owner{},page{};
    uint64_t tick{};
    float last{};
    template<class M> void update(M& m,unsigned ptr,unsigned id,uint64_t frame,float unit){
        const int policy=mode.load(std::memory_order_relaxed);
        if(!policy || !ptr){*this={};return;}
        if(owner==ptr && frame==tick)return;
        const float value=std::bit_cast<float>(m.Read(ptr).value_or(~0u));
        if(!std::isfinite(value)||value<0 || value>unit*4096){*this={};return;}
        float result=value;
        if(policy==2)result=unit*4096;
        else if(owner==ptr && page==id && frame>tick && frame-tick<=4){
            const float step=value-last;
            if(step>0 && step<=unit*8)result+=step;
        }
        if(result!=value)m.Write(ptr,std::bit_cast<unsigned>(result));
        owner=ptr;page=id;last=result;tick=frame;
    }
};
}
