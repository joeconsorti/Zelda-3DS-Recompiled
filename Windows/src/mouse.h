// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>
namespace desktop {
// A modal dialog releases the clip and can close outside the game client.
// Remember mouse ownership through the release of F2 / Done / Escape.
struct ResumeMouse {
    bool pending{};
    void closed(bool mousePlayer,bool cameraEnabled){pending=mousePlayer&&cameraEnabled;}
    bool request(bool gameplay,bool focused,bool padLook,bool closingInput){
        if(!gameplay || !focused || padLook)pending=false;
        return pending && !closingInput;
    }
};
struct Mouse {
    // The MM free camera rebuilds its angular input from last frame's
    // collision-adjusted eye. Keep the raw target separate from that eye,
    // just as OOT does, and publish no residual stick velocity on release.
    struct Target {
        std::uint32_t owner{},tick{};
        float angle{};
        bool held{};
    } aim[2];
    int x{},y{};
    bool direct{};
    void sample(int dx,int dy,bool stick){
        x=std::clamp(dx,-750,750);
        y=std::clamp(dy,-750,750);
        if(x||y)direct=true;
        else if(stick){direct=false;yawRemainder=pitchRemainder=0;aim[0]=aim[1]={};}
    }
    // Raw counts are displacement, not a stick target. Each axis is
    // consumed at most once per sample, including during rapid turns.
    static constexpr float radiansPerCount=.001917476f;
    float radians(bool horizontal,float sensitivity){
        return take(horizontal)*radiansPerCount*std::clamp(sensitivity,.25f,3.f);
    }
    int binaryAngle(bool horizontal,float sensitivity){
        if(!(horizontal?x:y))return 0; // Never re-emit a half-unit on release.
        // One signed turn is 65536 units. Carry rounding at nonintegral scales.
        float& remainder=horizontal?yawRemainder:pitchRemainder;
        const float turn=radians(horizontal,sensitivity)*(65536.f/6.28318530718f)+remainder;
        const int step=int(std::round(turn));
        remainder=turn-step;
        return std::clamp(step,-16383,16383);
    }
    int targetAngle(bool horizontal,std::int16_t current,float gain,
                    std::uint32_t camera,std::uint32_t tick){
        auto& a=aim[horizontal?0:1];
        constexpr float units=65536.f/6.28318530718f;
        if(!a.held || a.owner!=camera || tick-a.tick>1)
            a={camera,tick,float(current),true};
        a.tick=tick;
        a.angle-=radians(horizontal,gain)*units;
        if(horizontal)a.angle=std::remainder(a.angle,65536.f);
        else a.angle=std::clamp(a.angle,-5461.f,6372.f);
        return int(std::lround(a.angle))&65535;
    }
    float yawRemainder{},pitchRemainder{};
    int take(bool horizontal){
        int& axis=horizontal?x:y;
        const int n=axis;
        axis=0;
        return n;
    }
};
inline thread_local Mouse mouse;
void audio(void*,const float*);
}
