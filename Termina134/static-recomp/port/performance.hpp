// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include <atomic>
#include <cstdint>
#include <ctime>

namespace saria::port {
// Single producer per counter. The UI takes one snapshot each second.
// No mutex, formatting or allocation on the render or audio threads.
struct PeakMicros {
    static_assert(std::atomic<uint32_t>::is_always_lock_free);
    std::atomic<uint32_t> peak{};
    void add(uint64_t us){
        const uint32_t value=us>UINT32_MAX?UINT32_MAX:uint32_t(us);
        auto old=peak.load(std::memory_order_relaxed);
        while(old<value && !peak.compare_exchange_weak(old,value,std::memory_order_relaxed)){}
    }
    uint32_t take(){return peak.exchange(0,std::memory_order_relaxed);}
};
inline uint64_t perfMicros(clockid_t clock){
    timespec now{};
    if(clock_gettime(clock,&now))return 0;
    return uint64_t(now.tv_sec)*1000000+now.tv_nsec/1000;
}
struct ThreadBudget {
    PeakMicros cpu,gap;
    uint64_t lastCPU{},lastWall{};
    void sample(){
        const auto now=perfMicros(CLOCK_THREAD_CPUTIME_ID);
        const auto wall=perfMicros(CLOCK_MONOTONIC);
        if(lastCPU && now>=lastCPU)cpu.add(now-lastCPU);
        if(lastWall && wall>=lastWall)gap.add(wall-lastWall);
        lastCPU=now;lastWall=wall;
    }
    void reset(){lastCPU=lastWall=0;}
};
}
