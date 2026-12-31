// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include "motion.hpp"
#include <atomic>
namespace saria::port {
// Owned by the game thread. Keep aim independent of guest calibration,
// history reads and the number of display frames per simulation step.
struct GyroAim {
    static inline std::atomic<int> gain{100};
    static inline std::atomic<unsigned> invert{};
    static inline std::atomic<unsigned> received{}, applied{};
    Motion fused;
    int64_t last{},aimTime{};
    float upY=1,upZ=0;
    bool gravityReady{};
    double delta[2]{},fraction[2]{};
    unsigned actor{};
    int steps[2]{};
    static void screen(float& x,float& y,int rotation){
        const float a=x,b=y;
        switch(rotation){
        case 1:x=-b;y=a;break;
        case 2:x=-a;y=-b;break;
        case 3:x=b;y=-a;break;
        }
    }
    void gravity(float x,float y,float z){
        const float g=std::hypot(x,y,z);
        if(!(g>7 && g<13 && std::hypot(y,z)>4))return;
        const float t=gravityReady?.08f:1.f;
        upY+=t*(y/g-upY);upZ+=t*(z/g-upZ);gravityReady=true;
    }
    void rate(float x,float y,float z,int64_t ns){
        if(ns<=last || !std::isfinite(x+y+z))return;
        const auto gap=ns-last;
        last=ns;++received;
        if(gap>100000000){aimTime=0;delta[0]=delta[1]=0;return;}
        const double dt=gap*1e-9;
        // Pitch follows the long screen axis. Project yaw onto gravity so
        // turning a flat phone works as well as turning an upright one.
        const float yaw=(y*upY+z*upZ)/std::max(.5f,std::hypot(upY,upZ));
        if(std::abs(x)>.008f)delta[0]-=std::clamp(x,-10.f,10.f)*dt;
        if(std::abs(yaw)>.008f)delta[1]+=std::clamp(yaw,-10.f,10.f)*dt;
    }
    void rotation(float x,float y,float z,float w,int64_t ns){
        if(!fused.rotate(x,y,z,w,ns))return;
        const auto& sample=fused.samples[fused.head];
        rate(sample[0],sample[1],sample[2],ns);
    }
    void begin(unsigned player,int64_t now,float zoom){
        const auto sensitivity=gain.load();
        const bool valid=sensitivity>0 && player==actor && aimTime && now>=aimTime &&
                         now-aimTime<100000 && std::isfinite(zoom);
        actor=player;aimTime=now;
        const unsigned flip=invert.load();
        for(int i=0;i<2;i++){
            const double v=valid?delta[i]*10430.37835047*(sensitivity*.01)*zoom*
                ((flip&(1u<<i))?-1:1)+fraction[i]:0;
            delta[i]=0;
            steps[i]=int(std::round(std::clamp(v,-8192.,8192.)));
            fraction[i]=std::abs(v)<8192?v-steps[i]:0;
        }
        if(steps[0] || steps[1])++applied;
    }
    int take(unsigned axis){const int v=steps[axis];steps[axis]=0;return v;}
};
}
