// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include <algorithm>
#include <array>
#include <atomic>
#include <chrono>
#include <cstdint>

namespace desktop {
// Gameplay normally has two display callbacks per source frame. If both
// deadlines have elapsed, rebasing the first to "now" makes the second
// callback sleep a fresh 16.67 ms on top of an already late game frame.
// Preserve the absolute phase across short overruns. Allow the next pair
// to recover at most one tick, and discard any debt after a real stall.
// No callbacks are dropped and single-tick menus keep their usual clock.
struct MmCadence {
    unsigned calls{};
    bool paired{};
    void presented(){paired=calls==2;calls=0;}
    template<class T,class D> T deadline(T next,T now,D period){
        const bool firstOfPair=paired && calls==0;
        ++calls;
        const auto due=firstOfPair?now-period:now;
        if(next>=due-period)return next;
        // Ordinary 60 Hz menus retain the original reset policy. Only
        // allow recovery on the two callbacks of a known gameplay pair.
        if(!paired || calls>2 || next<due-period*2)return due;
        return due-period;
    }
};
// Wall times for 30 source frames. The rendering thread never writes these
// counters. The ZIP worker reads only the completed sample, never game RAM.
struct MmTiming {
    using Clock=std::chrono::steady_clock;
    using Time=Clock::time_point;
    using Duration=Clock::duration;
    std::atomic<unsigned> avg{},p95{},game{},vblank{},ui{},send{},ticks{};
private:
    std::array<Duration,30> frames{};
    unsigned count{},blanks{};
    Time last{};
    Duration total{},waiting{},composing{},submitting{};
    static unsigned us(Duration d){
        return unsigned(std::chrono::duration_cast<std::chrono::microseconds>(d).count());
    }
public:
    void reset(){
        last={};count=blanks=0;
        total=waiting=composing=submitting=Duration{};
    }
    void waited(Duration elapsed){
        if(last!=Time{}){waiting+=elapsed;++blanks;}
    }
    void finish(Time start,Time handoff,Time end){
        if(last==Time{}){last=end;return;}
        total+=end-last;
        composing+=handoff-start;
        submitting+=end-handoff;
        frames[count++]=end-last;
        last=end;
        if(count<frames.size())return;
        std::sort(frames.begin(),frames.end());
        avg=us(total/count);
        p95=us(frames[(count*95+99)/100-1]);
        game=us(std::max(Duration{},total-waiting-composing-submitting)/count);
        vblank=us(waiting/count);
        ui=us(composing/count);
        send=us(submitting/count);
        ticks=blanks;
        reset();last=end;
    }
};
}
