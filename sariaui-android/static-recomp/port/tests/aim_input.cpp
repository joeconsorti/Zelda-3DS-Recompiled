// SPDX-License-Identifier: GPL-2.0-or-later
#include "../aim_input.hpp"
#include "oot3d/camera.h"
#include <map>
#include <cassert>
#include <cstdio>
using namespace saria;
using namespace saria::port;
int main(){
    struct TestRam {
        std::map<U,U> cells;
        std::optional<U> Read(U address) const {
            if(auto i=cells.find(address);i!=cells.end())return i->second;
            return {};
        }
    } ram;
    constexpr U play=0x110000,view=play+0x188,camera=play+0x364,actor=0x130000;
    ram.cells={{0x5043e0,play},{view,0},{view+4,400},{view+8,0},{view+12,240},
        {play+0xa64,0},{camera+0x188,7},{camera+0xd4,play},{camera+0xd8,actor}};
    for(U mode:{6u,7u,11u}){
        ram.cells[camera+0x18c]=mode;
        assert(OOT3D::Camera::FirstPersonView(ram,view));
        ram.cells[play+0xa64]=1;
        assert(!OOT3D::Camera::FirstPersonView(ram,view));
        ram.cells[play+0xa64]=0;
    }
    ram.cells[camera+0x18c]=0;
    assert(!OOT3D::Camera::FirstPersonView(ram,view));
    ram.cells[actor+0x1710]=0x100000;
    assert(OOT3D::Camera::FirstPersonView(ram,view));
    assert(!OOT3D::Camera::FirstPersonView(ram,view+4));
    GyroAim gyro;
    auto aim=[&](bool active,float x=0,float y=0,bool invert=false){
        std::array<U,4> sample{123,0,0,0};
        AimInput::apply(sample,active,x,y,invert,invert,gyro,32);
        assert((sample[0]&0xffff)==123);
        return sample[3];
    };
    AimInput::move(17,12);
    assert(!aim(false,1,1)&&!aim(true));
    assert(int16_t(aim(true,1))==156);
    assert(int16_t(aim(true,0,1)>>16)==156);
    assert(int16_t(aim(true,1,0,true))==-156);
    AimInput::move(15,-2);AimInput::move(10,-6);
    auto a=aim(true);assert(int16_t(a)>0&&int16_t(a>>16)>0&&!aim(true));
    gyro.delta[1]=-.025;auto b=aim(true,0,0.5f);
    assert(int16_t(b)>0&&int16_t(b>>16)>0);
    gyro.delta[0]=.1;
    assert(!aim(false)&&!aim(true));
    puts("Camera ownership, independent axes, inversion, motion blending and mouse release passed.");
}
