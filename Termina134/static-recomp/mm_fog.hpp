// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include "port/frame.hpp"
#include "port/memory.hpp"
#include <bit>
#include <cmath>
#include <cstring>

namespace saria::port {
// 5e508c/5ead90 and 5e5ce8 pass environment+0x68's object to 5e6948.
// MM stores its 128 segments inline. Emit the same one-based table as
// Platform::captureFog for both mesh and interface material programs.
struct MmFog {
    U last{},used{},tables{};
    bool capture(const Memory& ram,Frame& frame,U object,U& dst){
        dst=0;
        if(!object)return true;
        const auto* values=ram.at(object,0x6c+512);
        if(!values)return false;
        U rgb=0;
        for(U i=0;i<3;++i){
            const float v=std::bit_cast<float>(ram.get(object+4*i));
            if(!std::isfinite(v))return false;
            rgb|=U(std::clamp(v,0.f,1.f)*255.f)<<(8*i);
        }
        const U orientation=ram.get(object+0x1c)?2:1;
        const auto* lut=values+0x6c;
        if(!last || Wide(last-1)+fogWords>frame.pixels.size() ||
           frame.pixels[last-1]!=rgb || frame.pixels[last]!=orientation ||
           std::memcmp(frame.pixels.data()+last+1,lut,512)){
            if(frame.pixels.size()+fogWords>4194304)return false;
            last=frame.pixels.size()+1;
            frame.pixels.resize(last-1+fogWords);
            frame.pixels[last-1]=rgb;frame.pixels[last]=orientation;
            std::memcpy(frame.pixels.data()+last+1,lut,512);
            ++tables;
        }
        dst=last;
        ++used;
        return true;
    }
};
}
