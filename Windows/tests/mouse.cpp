// SPDX-License-Identifier: GPL-2.0-or-later
#include "../src/mouse.h"
#include <cassert>
#include <cstdio>
int main(){
    desktop::ResumeMouse resume;
    resume.closed(true,true);
    assert(!resume.request(true,true,false,true));
    assert(resume.request(true,true,false,false));
    for(int invalid=0;invalid<5;++invalid){
        resume.closed(invalid!=0,invalid!=1);
        assert(!resume.request(invalid!=2,invalid!=3,invalid==4,false));
        assert(!resume.request(true,true,false,false));
    }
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
    desktop::Mouse m;
    m.sample(740,-20,false);
    auto yaw=m.targetAngle(true,0,1,42,200);
    auto pitch=m.targetAngle(false,0,1,42,200);
    assert(yaw==((-740*20)&65535) && pitch==400);
    for(int i=201;i<221;++i){
        m.sample(0,0,false);
        assert(m.targetAngle(true,155,1,42,i)==yaw);
        assert(m.targetAngle(false,900,1,42,i)==pitch);
    }
    m.sample(-740,20,false);
    assert(m.targetAngle(true,222,1,42,221)==0);
    assert(m.targetAngle(false,222,1,42,221)==0);
    m.sample(0,0,true);
    assert(m.targetAngle(true,87,1,42,222)==87);
    assert(m.targetAngle(true,89,1,43,223)==89);
    assert(m.targetAngle(true,91,1,43,228)==91);
    puts("Mouse displacement, sensitivity, release and stick handoff passed");
}
