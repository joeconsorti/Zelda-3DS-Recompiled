// SPDX-License-Identifier: GPL-2.0-or-later
#include "../mm_view.hpp"
#include <cassert>
#include <cstdio>
using namespace saria;
using namespace saria::port;

int main(){
    unsigned char data[0x1ac]{};
    MmView view;
    assert(!view.decode(nullptr));
    assert(!view.decode(data));
    U bounds[]={0,400,0,240};
    memcpy(data+4,bounds,sizeof bounds);
    float pose[3][4]={{0,0,1,-32},{0,1,0,-7},{-1,0,0,88}};
    memcpy(data+0x17c,pose,sizeof pose);
    assert(view.decode(data) && view.ready);
    assert(view.world[0][3]==88 && view.world[1][3]==7 && view.world[2][3]==32);
    for(U i=0;i<3;i++)for(U j=0;j<4;j++){
        float v=j==3?pose[i][3]:0.f;
        for(U k=0;k<3;k++)v+=pose[i][k]*view.world[k][j];
        assert(v==float(i==j));
    }
    data[8]=0;
    assert(!view.decode(data) && !view.ready);
    memcpy(data+4,bounds,sizeof bounds);
    for(float bad:{0.f,2.f,NAN,INFINITY}){
        pose[0][2]=bad;
        memcpy(data+0x17c,pose,sizeof pose);
        assert(!view.decode(data) && !view.ready);
    }
    puts("MM inverse view, missing camera, viewport and invalid basis checks passed");
}
