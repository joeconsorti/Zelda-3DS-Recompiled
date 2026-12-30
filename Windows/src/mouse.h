// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include <algorithm>
#include <cmath>
namespace desktop {
struct Mouse {
    int x{},y{};
    bool direct{};
    void sample(int dx,int dy,bool stick){
        x=std::clamp(dx,-750,750);
        y=std::clamp(dy,-750,750);
        if(x||y)direct=true;
        else if(stick){direct=false;yawRemainder=pitchRemainder=0;}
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
