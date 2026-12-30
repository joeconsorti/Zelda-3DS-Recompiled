// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include <algorithm>
#include <atomic>
#include <bit>
#include <cmath>
#include <cstdint>

namespace saria::port::visibility {
using Word=std::uint32_t;
// Published by the presentation thread. Before its first frame use the
// native frustum. Projection, targeting and collision keep the original W.
inline std::atomic<float> expansion{1.f};
inline std::atomic<bool> castShadows{true};
inline void viewport(float width,bool enabled=true){
    castShadows.store(enabled,std::memory_order_relaxed);
    if(width>0 && std::isfinite(width))
        expansion.store(std::max(width/400.f,400.f/width),std::memory_order_relaxed);
}
template<class Memory>
inline void drawBounds(Memory& ram,Word actor,Word player,Word position,Word projected,
                       Word& wBits,Word& radiusBits,Word forward,float lens=1.f){
    auto value=[](Word v){return std::bit_cast<float>(v);};
    float w=value(wBits),radius=value(radiusBits);
    if(!std::isfinite(w) || !std::isfinite(radius) || !(radius>=0) || !(value(forward)>0))return;
    float scale=expansion.load(std::memory_order_relaxed);
    if(lens>0 && lens<1)scale/=lens;
    if(w>1 && scale>1)wBits=std::bit_cast<Word>(w*scale);
    // Buildings and props can cast into the world shadow tile even from
    // behind the eye. Keep their actual animated draw calls alive within
    // the light's depth budget. Never cache a blade pose or change the
    // actor's stored culling volumes, interaction bounds or spawn distance.
    if(!castShadows.load(std::memory_order_relaxed))return;
    const Word category=(ram.get(actor)>>16)&255;
    if((category!=1 && category!=6 && category!=10) || !player || player>=0x40000000u)return;
    float distance2=0;
    for(unsigned i=0;i<12;i+=4){
        float delta=value(ram.get(actor+position+i))-value(ram.get(player+position+i));
        distance2+=delta*delta;
    }
    if(!(distance2<3360.f*3360.f))return;
    const float x=value(ram.get(actor+projected)),y=value(ram.get(actor+projected+4));
    const float z=value(ram.get(actor+projected+8));
    if(!std::isfinite(x+y+z))return;
    wBits=std::bit_cast<Word>(std::max({value(wBits),std::abs(x)+2,std::abs(y)+2}));
    radiusBits=std::bit_cast<Word>(std::max(radius,std::abs(z)+2));
}
}
