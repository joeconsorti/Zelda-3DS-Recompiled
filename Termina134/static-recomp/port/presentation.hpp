// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include "interpolation.hpp"
#include "game_budget.hpp"
#include <mutex>

namespace saria::port {
// Single producer (game) and single consumer (display). The producer can
// replace one pending frame, never the pair being sampled by Vulkan.
// A scene can publish its new camera before the fade actor has attached.
// Keep the last complete black frame across that gap, bounded to two source
// frames. A real partial fade always wins, including its very first step.
struct SceneFade {
    unsigned hold{};
    static bool cover(const Frame& f,const Draw& d,float& opacity){
        const auto& p=d.params;
        if(d.screen || d.mesh || d.count!=4 || d.uiState!=9 || p.width || p.height ||
           p.projection[3][2] || std::abs(p.model[0][0])<399 || std::abs(p.model[1][1])<239 ||
           std::abs(p.model[0][3]-200)>1 || std::abs(p.model[1][3]-120)>1 ||
           Wide(d.first)+4>f.vertices.size())return false;
        const U id=uiOffset(p.flags);
        if(!id || id>f.pixels.size() || f.pixels[id-1]!=0x320)return false;
        opacity=1;
        for(U i=0;i<4;++i){
            const auto& c=f.vertices[d.first+i].color;
            if(c[0]>.005f || c[1]>.005f || c[2]>.005f)return false;
            opacity=std::min(opacity,c[3]);
        }
        return true;
    }
    bool suppress(const Frame& f){
        if(f.title || f.menu || f.dekPage || f.pausePage || f.startupPrompt){hold=0;return false;}
        float a=0;
        bool black=false,world=false;
        for(auto it=f.draws.rbegin();it!=f.draws.rend();++it){
            if(it->screen)continue;
            if(it->params.projection[3][2] || (it->params.flags&1)){world=true;break;}
            if(cover(f,*it,a)){
                if(a<.999f){hold=0;return false;}
                black=true;break;
            }
        }
        if(black || (f.draws.empty() && !f.upperClear)){hold=2;return false;}
        if(world && hold){--hold;return true;}
        if(!world)hold=0;
        return false;
    }
};
class Presentation {
    SceneFade fade;
    std::mutex mutex;
    Frame pending;
    Wide pendingTick{},currentTick{},epoch{},observed{},sequence{},consumed{};
    bool ready{},active{},haveFrame{};
    Frame previous,current;
    SampleClock time;
    GameBudget budget;
    Interpolator motion;
public:
    struct Output {
        const Frame* frame{};
        bool generated{};
        Wide epoch{};
    };
    bool submit(Frame& input,Wide tick){
#ifdef TERMINA_SESSION
        // Never publish an incomplete or mixed frame to interpolation,
        // swapchain, history, or the software readback surface.
        if(!input.singleScreenReady())return false;
        input.hudInput.clear();
#endif
        std::lock_guard lock(mutex);
        if(fade.suppress(input)){
            input.clear();
            return true;
        }
        input.images.clear(); // cache pointers belong to the game thread
        std::swap(pending,input);
        pendingTick=tick;
        ready=true;
        ++sequence;
        return true;
    }
    void invalidate(){
        std::lock_guard lock(mutex);
        ++epoch;fade={};
        ready=false;
        pending={};
    }
    bool valid(Wide token){
        std::lock_guard lock(mutex);
        return token==epoch;
    }
    // Read on the presentation thread, immediately after next().
    Wide sourceSequence()const{return consumed;}
    // Consumer only, also called before blocking on pause.
    void clear(){
        previous={};current={};motion.release();time.reset();
        haveFrame=active=false;budget={};
    }
    Output next(int64_t now,int64_t interval,bool enabled=true){
        bool start=false,continuous=false,endpoint=false;
        Wide elapsed=0;
        {
            std::lock_guard lock(mutex);
            if(observed!=epoch){
                clear();
                observed=epoch;
            }
            if(!enabled)budget={};
            else if(!budget.allow(now,sequence)){
                enabled=false;
                // Present the pending endpoint even if the previous pair is unfinished.
                if(ready)active=false;
            }
            // At fractional refresh ratios a pulse may be partway into
            // the next pair. Carry that time instead of rounding to a pose.
            if(ready && (!active || now+SampleClock::tolerance>=time.end || sequence>consumed+1)){
                // At fractional refresh rates a pulse may cross the end of
                // a pair without landing on it. A history transfer needs the
                // original endpoint before sampling the next pair.
                endpoint=active && (std::abs(now-time.end)<=SampleClock::tolerance ||
                    (sequence==consumed+1 && current.samplesHistory()));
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
        if(start){
            active=enabled && continuous && motion.prepare(previous,current);
            if(!active){
                time.reset();
                return {&current,false,observed};
            }
            time.begin(now,interval,elapsed);
        }
        if(!active)return {};
        const float t=time.fraction(now);
        if(t>=1){
            active=false;
            return {&current,false,observed};
        }
        // An exact boundary belongs to the completed pair. Never repeat an
        // endpoint already presented while waiting for the next game frame.
        if(endpoint)return {&previous,false,observed};
        if(t<=0)return {};
        return {&motion.at(t),true,observed};
    }
};
}
