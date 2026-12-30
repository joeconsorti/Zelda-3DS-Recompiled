// SPDX-License-Identifier: GPL-2.0-or-later
#include "../src/mouse.h"
#include <cassert>
#include <cstdio>
int main(){
    for(float gain:{.25f,.475f,.83f,1.f,1.1f,2.5f,3.f}){
        desktop::Mouse m;
        long yaw=0,pitch=0;
        double want=0;
        for(int i=0;i<1536;++i){
            int n=i%29-13;
            m.sample(n,-n,false);
            yaw+=m.binaryAngle(true,gain);
            pitch+=m.binaryAngle(false,gain);
            want+=n*20.*gain;
            assert(std::abs(yaw-want)<.55 && yaw==-pitch);
            assert(m.binaryAngle(false,gain)==0 && m.binaryAngle(true,gain)==0);
        }
        m.sample(0,0,true);
        assert(!m.direct && !m.yawRemainder && !m.pitchRemainder);
        m.sample(20,-25,false);
        assert(m.direct && std::abs(m.radians(true,gain)-20*desktop::Mouse::radiansPerCount*gain)<1e-6);
        assert(m.radians(true,gain)==0 && m.radians(false,gain)<0);
    }
    puts("Mouse displacement, sensitivity, release and stick handoff passed");
}
