// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include "interpolation.hpp"
#include <mutex>

namespace saria::port {
// Single producer (game) and single consumer (display). The producer can
// replace one pending frame, never the pair being sampled by Vulkan.
class Presentation {
    std::mutex mutex;
    Frame pending;
    Wide pendingTick{},currentTick{},epoch{},observed{},sequence{},consumed{};
    bool ready{},active{},haveFrame{};
    Frame previous,current;
    SampleClock time;
    Interpolator motion;
public:
    Wide sourceSequence()const{return consumed;} // Display thread only
    struct Output {
        // Valid until the consumer calls next() or clear() again.
        const Frame* frame{};
        bool generated{};
        Wide epoch{};
    };
    void submit(Frame& input,Wide tick){
        std::lock_guard lock(mutex);
        input.images.clear(); // cache pointers belong to the game thread
        std::swap(pending,input);
        pendingTick=tick;
        ready=true;
        ++sequence;
    }
    void invalidate(){
        std::lock_guard lock(mutex);
        ++epoch;
        ready=false;
        pending={};
    }
    bool valid(Wide token){
        std::lock_guard lock(mutex);
        return token==epoch;
    }
    // Consumer only, also called before blocking on pause.
    // Consumer stopped. The working pose may be a generated sample;
    // restore its exact endpoint in the copy, never in the live queue.
    bool snapshot(Frame& a,Frame& b,Wide& tick)const{
        if(!haveFrame || current.draws.empty())return false;
        a=previous;b=current;tick=currentTick;
        if(active)motion.restore(b);
        return true;
    }
    void clear(){
        previous={};current={};motion.release();time.reset();
        haveFrame=active=false;
    }
    Output next(int64_t now,int64_t interval,bool enabled=true,
                void (*refreshChart)(Frame&,int64_t)=nullptr){
        bool start=false,continuous=false,endpoint=false;
        Wide elapsed=0;
        {
            std::lock_guard lock(mutex);
            if(observed!=epoch){
                clear();
                observed=epoch;
            }
            // At fractional refresh ratios a pulse may be partway into
            // the next pair. Carry that time instead of rounding to a pose.
            if(ready && (!active || now+SampleClock::tolerance>=time.end || sequence>consumed+1)){
                endpoint=active && std::abs(now-time.end)<=SampleClock::tolerance;
                std::swap(previous,current);
                std::swap(current,pending);
                pending.clear();
                elapsed=pendingTick-currentTick;
                continuous=haveFrame && sequence==consumed+1 && elapsed>0 && elapsed<=4;
                consumed=sequence;
                currentTick=pendingTick;
                haveFrame=start=true;
                ready=false;
            }
        }
        // Android supplies a native chart renderer. Reuse the immutable
        // scene and tiles between submissions, bypassing motion sampling.
        if(haveFrame && current.pause.customChart && refreshChart){
            if(active)motion.restore(previous);
            active=false;
            time.reset();
            refreshChart(current,now);
            return {&current,false,observed};
        }
        if(start){
            // A generated pose lives in the consumer-owned frame. After
            // the swap it is previous. Recover its exact endpoint outside
            // the queue lock, including when a pending frame was skipped.
            if(active)motion.restore(previous);
            active=enabled && continuous && motion.plan(previous,current);
            if(!active){
                time.reset();
                return {&current,false,observed};
            }
            time.begin(now,interval,elapsed);
        }
        if(!active)return {};
        const float t=time.fraction(now);
        if(t>=1){
            motion.restore(current);
            active=false;
            return {&current,false,observed};
        }
        // An exact boundary belongs to the completed pair. Never repeat an
        // endpoint already presented while waiting for the next game frame.
        if(t<=0)return endpoint?Output{&previous,false,observed}:Output{};
        motion.apply(current,t);
        return {&current,true,observed};
    }
};
}
