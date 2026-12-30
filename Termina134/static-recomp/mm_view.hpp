// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include "port/memory.hpp"
#include <cmath>
#include <cstring>

namespace saria::port {
// US Rev 1. Room geometry already contains the view transform. The sun
// tiles and projected texture coordinates require its inverse, separately
// from the CMB's final eye-space correction in vertex uniforms 4..6.
struct MmView {
    float world[3][4]{};
    bool ready{};

    bool decode(const unsigned char* object){
        ready=false;
        if(!object)return false;
        U bounds[4];
        memcpy(bounds,object+4,sizeof bounds);
        if(bounds[0] || bounds[1]!=400 || bounds[2] || bounds[3]!=240)return false;
        float view[3][4];
        memcpy(view,object+0x17c,sizeof view);
        for(unsigned i=0;i<3;++i){
            if(!(std::abs(view[i][3])<1.e7f))return false;
            for(unsigned j=0;j<=i;++j){
                float dot=0;
                for(unsigned k=0;k<3;++k)dot+=view[i][k]*view[j][k];
                if(!(std::abs(dot-float(i==j))<.001f))return false;
            }
        }
        for(unsigned i=0;i<3;++i){
            float t=0;
            for(unsigned j=0;j<3;++j){
                world[i][j]=view[j][i];
                t-=view[j][i]*view[j][3];
            }
            world[i][3]=t;
        }
        ready=true;
        return true;
    }
    void capture(const Memory& ram){
        constexpr U address=0x656b5c;
        const U camera=ram.at(address,4)?ram.get(address):0;
        decode(camera>=0x08000000 && !(camera&3)?ram.at(camera,0x1ac):nullptr);
    }
};
}
