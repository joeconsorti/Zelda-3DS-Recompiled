// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include <algorithm>
#include <cmath>
#include <cstring>
#include <span>

namespace saria::port {
// Retail CMB light, relative to the 0x118-byte element at state+0x70.
// Negative w encodes reciprocal radius. w=1 retains Saria's directional ABI.
inline void packLight(const unsigned char* entry,float (*rows)[4]){
    auto read=[&](float* dst,unsigned offset,size_t n){std::memcpy(dst,entry+offset,n*sizeof(float));};
    read(rows[1],0xc4,4);read(rows[2],0xb4,4);
    const bool point=entry[0x114]==1;
    read(rows[0],point?0x84:0xa8,3);
    const float x=rows[0][0],y=rows[0][1],z=rows[0][2];
    const float length2=x*x+y*y+z*z;
    if(point){
        float inverse;
        read(&inverse,0x10c,1);
        if(std::isfinite(length2) && length2<1.e12f && inverse>0 && inverse<=1){
            // Neutral local glow around the companion. Keep the authored
            // intensities of colored lamps and the two outdoor suns intact.
            const bool glow=rows[1][0]==1 && rows[1][1]==1 && rows[1][2]==1 &&
                            std::abs(inverse-.01f)<.00001f;
            rows[0][3]=-inverse/(glow?.72f:1.f);
            if(glow)for(int j=0;j<3;++j)rows[1][j]*=.48f;
            return;
        }
    }else if(length2>1.e-8f && length2<=4.f){
        for(int j=0;j<3;++j)rows[0][j]=-rows[0][j];
        rows[0][3]=1.f;
        return;
    }
    // Preserve ambient and alpha when a light has no usable direct component.
    std::fill_n(rows[0],3,0.f);rows[0][3]=1.f;
    std::fill_n(rows[1],3,0.f);
}
}
