// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include "controls.hpp"
#include "gyro_aim.hpp"
#include <atomic>
#include <chrono>

namespace saria::port::AimInput {
// Mouse events can arrive several times before the next pad poll. Keep
// displacement separate from a held stick. Drain even outside aim so a
// mouse turn in a menu can never be replayed when changing cameras.
inline std::atomic<int> mouseX{},mouseY{};
inline std::atomic<int> sensitivity{100};
inline void clear(){mouseX=0;mouseY=0;}
inline void move(float x,float y){
    if(!std::isfinite(x)||!std::isfinite(y))return;
    mouseX.fetch_add(int(std::clamp(x,-1000.f,1000.f)*32));
    mouseY.fetch_add(int(std::clamp(y,-1000.f,1000.f)*32));
}
inline void apply(std::array<U,4>& pad,bool aiming,float right,float up,
                  bool invertX,bool invertY,GyroAim& gyro,unsigned owner){
    const float mx=mouseX.exchange(0)/32.f,my=mouseY.exchange(0)/32.f;
    if(!aiming){
        gyro.aimTime=0;gyro.delta[0]=gyro.delta[1]=0;return;
    }
    using namespace std::chrono;
    gyro.begin(owner,duration_cast<microseconds>(steady_clock::now().time_since_epoch()).count(),1);
    const float scale=sensitivity.load()*.01f/52.f;
    right=(right+mx*scale)*(invertX?-1:1)-gyro.take(1)/715.f;
    up=(up-my*scale)*(invertY?-1:1)-gyro.take(0)/725.f;
    if(!right&&!up)return;
    // Only the native aim handler consumes this sample. Keep all button
    // edges and never route look input through equipment shortcuts.
    auto current=padSample(0,right,-up,0.f);
    pad[0]=(pad[0]&0x0fffffffu)|U(current);
    pad[3]=U(current>>32);
}
}
