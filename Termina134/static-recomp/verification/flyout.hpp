// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#if defined(__ANDROID__) || !defined(MM_FLYOUT)
#error "Offline replay instrumentation only"
#endif
#include "../port/platform.hpp"
#include <ctime>
#include <cstdio>
namespace saria::port::flyout {
inline uint64_t now(){
    timespec t{};
    clock_gettime(CLOCK_THREAD_CPUTIME_ID,&t);
    return uint64_t(t.tv_sec)*1000000 + t.tv_nsec/1000;
}
struct Counters {
    uint64_t request{},sound{},mix{},geometry{};
    unsigned events{},fairy{},cue{};
    void record(unsigned id){
        ++events;
        if(Platform::FairyStarts::index(id)>=0){++fairy;cue=id&0xffffff;}
    }
};
inline Counters work;
struct Timer {
    uint64_t& counter;
    uint64_t start=now();
    ~Timer(){counter+=now()-start;}
};
// Compare CPU time under a single replay toolchain. Host times are not
// predictions for real ARM hardware. Exclude file captures and audit logging.
inline void present(Platform& p,unsigned n){
    static uint64_t from=now();
    static unsigned starts=0,merged=0,suppressed=0;
    const auto elapsed=now()-from;
    unsigned wings=0,lights=0,small=0;
    float x=0,y=0,z=0;
    const auto& f=p.frame;
    for(const auto& d:f.draws){
        if(d.count<=6)++small;
        if(!(d.params.flags & materialFlag))continue;
        if(d.params.texel==(preparedTexture | 58074760u/4) && d.count==24){
            ++wings;x=d.params.model[0][3];y=d.params.model[1][3];z=d.params.model[2][3];
        }
        auto at=materialAt(d.params.flags);
        if(at+materialWords>f.pixels.size())continue;
        for(unsigned i=0;i<3;i++){
            float w=std::bit_cast<float>(f.pixels[at+lightsIndex+12*i+3]);
            if(std::abs(w+.01f/.72f)<.00001f)++lights;
        }
    }
    std::printf("Fly %u %llu %llu %llu %llu %llu %u %u %u %u %u %zu %u %u %u %.2f %.2f %.2f %u %u\n",n,
        (unsigned long long)elapsed,(unsigned long long)work.request,(unsigned long long)work.sound,
        (unsigned long long)work.mix,(unsigned long long)work.geometry,
        work.events,work.fairy,work.cue,p.sourceStarts-starts,p.mergedFairyStarts-merged,
        f.draws.size(),small,lights,wings,x,y,z,f.tatl,p.submitted);
    if(p.suppressedSourceStarts!=suppressed){
        std::printf("Suppressed frame=%u count=%u\n",n,p.suppressedSourceStarts-suppressed);
        suppressed=p.suppressedSourceStarts;
    }
    if(n%10==0)std::fflush(stdout);
    starts=p.sourceStarts;merged=p.mergedFairyStarts;work={};
    from=now();
}
}
