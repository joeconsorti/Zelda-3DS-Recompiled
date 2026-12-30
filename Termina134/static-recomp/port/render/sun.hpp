// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include "../frame.hpp"
#include <algorithm>
namespace saria::port {
// Eye space to a camera-relative, world-aligned sun volume. Snap the XY
// origin to the shadow grid so translating the camera doesn't move shadows.
struct Sun {
    static constexpr U size(U height,U requested=0){
        return requested?std::clamp(requested,256u,2048u):std::min(height,1024u);
    }
    static constexpr U detail(U size){return std::clamp(size/2,192u,768u);}
    float axis[3][4]{};
    static bool valid(const float (&world)[3][4]){
        for(const auto& row:world){
            const float norm=row[0]*row[0]+row[1]*row[1]+row[2]*row[2];
            if(!(norm>1.e-6f && norm<1.e6f && std::isfinite(row[3])))return false;
        }
        return true;
    }
    // Game time is one 16-bit revolution from midnight. Keep a positive
    // elevation at the horizon so the night light takes over continuously.
    float east=.70710678f,elevation=.81649658f;
    void fit(const float (&world)[3][4],U resolution,bool actors=false,
             U clock=~0u,const float* focus=nullptr){
        east=.70710678f;elevation=.81649658f;
        if(clock!=~0u){
            const float angle=float(clock&65535)*6.28318530718f/65536.f;
            east=.945f*std::sin(angle);
            elevation=.28f+.64f*std::abs(std::cos(angle));
        }
        const float south=std::sqrt(1-east*east),flat=std::sqrt(1-elevation*elevation);
        const float basis[3][3]={{south,0,-east},{-east*elevation,flat,-south*elevation},
                                  {-east*flat,-elevation,-south*flat}};
        for(int i=0;i<3;i++){
            auto& row=axis[i];
            for(int j=0;j<4;j++)
                row[j]=basis[i][0]*world[0][j]+basis[i][1]*world[1][j]+basis[i][2]*world[2][j];
            // A camera turn must not recenter or rotate either cascade.
            float offset=focus?basis[i][0]*focus[0]+basis[i][1]*focus[1]+basis[i][2]*focus[2]
                              :row[3]-row[2]*290.f;
            if(i<2){
                // Both tiles share the depth coordinate. The smaller tile
                // resolves moving characters even underneath solid scenery.
                const float span=actors?352.f:1792.f;
                if(actors && !focus)offset=row[3]-row[2]*180.f;
                const float unit=span/resolution;
                row[3]-=std::round(offset/unit)*unit;
                for(float& v:row)v*=2.f/span;
            }else{
                row[3]-=offset;
                for(float& v:row)v/=4800.f;
                row[3]+=.70f; // Reserve 3360 units toward tall, sun-facing occluders.
            }
        }
    }
    void project(Draw::Constants& constants)const{
        // The scene vertex shader exchanges the first two projection rows.
        auto& p=constants.projection;
        for(int i=0;i<4;i++){
            p[0][i]=-axis[1][i];p[1][i]=-axis[0][i];p[2][i]=-axis[2][i];p[3][i]=i==3?1.f:0.f;
        }
    }
};
}
