// SPDX-License-Identifier: GPL-2.0-or-later
#include "../../port/plus_memory.hpp"
#include "../../port/controls.hpp"
#include "../../mm_aim.hpp"
#include <cassert>
#include <cstdio>
using namespace saria;
using namespace saria::port;
int main(){
    for(int orientation=0;orientation<4;orientation++){
        float x=1,y=2;
        GyroAim::screen(x,y,(4-orientation)%4);
        GyroAim::screen(x,y,orientation);
        assert(x==1 && y==2);
        GyroAim g;
        g.gravity(0,9.8,0);
        g.rate(0,0,0,1000000000);
        g.begin(1,1000000,1);
        g.rate(x,y,0,1010000000);
        g.begin(1,1010000,1);
        assert(g.take(0)==-104 && g.take(1)==209 && !g.take(1));
        g.rate(x,y,0,1010000000);
        g.begin(1,1030000,1);
        assert(!g.take(0) && !g.take(1));
        g.rate(x,y,0,2010000000);
        g.begin(1,2030000,1);
        assert(!g.take(0) && !g.take(1));
    }
    GyroAim g;
    g.gravity(0,0,9.8);
    g.rate(0,0,0,1000000000);g.begin(17,1000000,1);
    g.rate(0,0,1,1010000000);g.begin(17,1010000,1);
    assert(!g.take(0) && g.take(1)==104);
    g={};
    g.rotation(0,0,0,1,1000000000);g.begin(17,1000000,1);
    g.rotation(0,.005f,0,.9999875f,1010000000);g.begin(17,1010000,1);
    assert(g.take(1)==104);
    Memory ram;PlusMemory m{ram};Context c{};FirstPerson controls;
    namespace a=MM3D::FirstPersonAim;
    auto step=[&](U i){assert(controls.step(m,c,i,a::Sites[i].retail,&g));};
    g={};c.r[4]=123;
    g.rate(0,0,0,1000000000);step(a::StickPitch);step(a::StickYaw);
    g.rate(1,2,0,1010000000);step(a::StickPitch);
    assert(int32_t(c.r[0])==-104);
    step(a::StickYaw);assert(c.r[0]==209);
    c.fp[17]=std::bit_cast<U>(150.f);
    g.rate(1,2,0,1020000000);step(a::ZoomPitch);
    assert(std::bit_cast<float>(c.fp[1])==-52);
    c.fp[1]=0;step(a::ZoomYaw);assert(std::bit_cast<float>(c.fp[0])==104);
    g={};g.rate(1,2,0,3000000000);step(a::StickPitch);assert(c.r[0]==0);
    puts("PASS rotation, flat yaw, fused sensor, pause, normal and zoom aim");
}
