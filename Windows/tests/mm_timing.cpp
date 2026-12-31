// SPDX-License-Identifier: GPL-2.0-or-later
#include "mm_timing.hpp"
#include <cassert>
#include <cstdio>

int main(){
    using namespace std::chrono;
    using Time=desktop::MmTiming::Time;
    constexpr auto tick=nanoseconds{16666667};
    desktop::MmCadence cadence;
    Time next=Time{}+seconds(1),now=next;
    auto callback=[&]{
        next=cadence.deadline(next,now,tick);
        if(next>now)now=next;
        next+=tick;
    };
    auto pair=[&]{callback();callback();cadence.presented();};
    pair();
    auto initial=now;
    for(int i=0;i<300;++i){now+=milliseconds(12);pair();}
    assert(now-initial==tick*600);
    // 38 ms of game work means both callbacks are overdue. Neither should
    // wait, even on consecutive missed pairs or the first frame after a stall.
    for(auto d:{38,38,40,700,36}){
        now+=milliseconds(d);
        auto before=now;
        pair();
        assert(now==before);
    }
    // Allow the next short frame to regain the phase lost to the 36 ms frame.
    auto expected=next+tick;
    pair();assert(now==expected);
    initial=now;
    for(int i=0;i<150;++i){
        now+=milliseconds(40);pair();
        now+=milliseconds(20);pair();
    }
    assert(now-initial==600*tick);
    now+=seconds(2);pair();
    initial=now;pair();
    assert(now==initial+2*tick);
    for(int i=0;i<60;++i){callback();cadence.presented();}
    assert(now==initial+62*tick);
    desktop::MmTiming meter;
    auto end=Time{}+seconds(1);
    meter.finish(end,end,end);
    for(int i=0;i<30;++i){
        meter.waited(milliseconds(10));meter.waited(milliseconds(8));
        auto start=end+milliseconds(i>=28?36:30);
        end=start+milliseconds(3);
        meter.finish(start,end-milliseconds(1),end);
    }
    assert(meter.avg==33400&&meter.p95==39000&&meter.game==12400);
    assert(meter.ui==2000&&meter.send==1000&&meter.ticks==60&&meter.vblank==18000);
    puts("Paired and single display ticks, slow frames, stall recovery and timing counters passed.");
}
