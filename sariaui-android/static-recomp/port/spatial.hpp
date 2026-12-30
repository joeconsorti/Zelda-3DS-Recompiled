// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include <algorithm>
#include <cmath>

namespace saria::port {
// US 0x4036c0. Attenuation and priority share the same distance result.
// The caller independently enables volume and priority on each sound.
inline float distanceGain(float x,float y,float z,float radius,float unit,float decay,unsigned curve){
    const float norm=std::sqrt(x*x+y*y+z*z);
    if(!(norm>radius && unit>0 && std::isfinite(norm)))return 1;
    const float distance=(norm-radius)/unit;
    return curve==1?std::pow(decay,distance):std::max(0.f,1.f-distance*(1.f-decay));
}

// US 0x403584 first projects into the speaker plane, clips to the
// panning radius, then scales the original coordinates by that length.
// Keep the order of the float operations near the speaker boundaries.
inline float stereoPan(float x,float y,float z,float radius){
    const float length=std::sqrt(x*x+y*y+z*z);
    if(!(length>0 && radius>0 && std::isfinite(length)))return 0;
    const float horizontal=std::sqrt(x*x+z*z);
    const float scale=horizontal>radius?radius/horizontal:1.f;
    const float a=x*scale,b=z*scale;
    const float clipped=std::sqrt(a*a+b*b);
    const float side=x*clipped/length,forward=z*clipped/length;
    const float amount=std::sqrt(side*side+forward*forward)/radius;
    if(!(amount>0 && std::isfinite(amount)))return 0;

    // 0x40335c. Interpolate between the front speakers, hold the
    // nearest side until the rear speaker, then converge at the back.
    constexpr float pi=3.14159265f,front=pi/6,rear=pi*2/3;
    const float angle=std::atan2(side,-forward);
    auto line=[angle](float from,float to,float start,float end){
        return (start-end)*angle/(from-to)+(from*end-to*start)/(from-to);
    };
    const float pan=angle < -rear?line(-pi,-rear,0,-1):
                    angle < -front?-1:angle < front?line(-front,front,-1,1):
                    angle < rear?1:line(rear,pi,1,0);
    return std::clamp(pan*.9f*amount,-1.f,1.f);
}
}
