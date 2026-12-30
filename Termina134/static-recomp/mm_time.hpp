// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include "mm3d/fast_time.h"
#include <bit>
#include <cmath>
#include <map>

namespace saria::port {
// Restoration source/rst/fixes/time.cpp and DekUI FastTime. A tick
// always means one simulation step, never a generated display frame.
struct CycleClock {
    struct Schedule {float position;U seen;};
    std::map<U,Schedule> positions;
    U owner{},tick{},rate{};
    bool slow{},stopped{};
    template<class M> static bool allowSlow(M& m,U play){
        namespace t=MM3D::FastTime;
        if(!play || m.Read(t::ExtraTimeSpeed)!=~0u ||
           t::Half(m,play+0x13c)!=0x402)return false;
        const U entrance=t::Half(m,t::Common+0x3518).value_or(0)&0xff00;
        const U time=t::Half(m,t::Common+0x20).value_or(0);
        if(entrance==0x6400 && m.Read(t::Common+0x14)==1 &&
           time>=2*65536/24 && time<=315*65536/1440)return false;
        // The NPC list starts after the Player and Explosive lists.
        U count=m.Read(play+0x20f0).value_or(~0u);
        U actor=m.Read(play+0x20f4).value_or(0);
        if(count>256)return false;
        while(count--){
            if(!actor || (actor&3))return false;
            auto id=t::Half(m,actor);
            if(!id || (*id==0xf4 && m.Read(actor+0x144).value_or(0)) ||
               (*id==0x1c5 && entrance==0xd600))return false;
            actor=m.Read(actor+0x134).value_or(0);
        }
        return true;
    }
    template<class M,class R> bool update(M& m,R& r){
        namespace t=MM3D::FastTime;
        const U play=r[4],frame=m.Read(play+0x138).value_or(0);
        if(play!=owner || frame<tick)positions.clear();
        owner=play;tick=frame;
        t::Update(m,r,t::FirstSVC,t::enabled.load(),t::stop_in_dungeons.load());
        stopped=r[15]==t::AfterClockTick;
        rate=r[2]&65535;
        slow=!stopped && (rate==2 || rate==3) && allowSlow(m,play);
        std::erase_if(positions,[&](auto& p){return tick-p.second.seen>=60;});
        return stopped;
    }
    template<class M,class R> void copy(M& m,R& r){
        namespace t=MM3D::FastTime;
        if(slow && owner==r[4] && r[5]==t::Common && (rate==3 || tick%3==0)){
            const U clock=(r[1]-1)&65535;
            t::StoreHalf(m,t::Common+0x20,clock);
            r[0]=clock;
        }
        t::StoreHalf(m,r[9]+0xa2,r[0]);
    }
    template<class M> void schedule(M& m,U position,U& bits){
        namespace t=MM3D::FastTime;
        if(!owner || !position || (position&3))return;
        if(stopped){bits=0;return;}
        if(!slow || !m.Read(position))return;
        const float step=std::bit_cast<float>(bits);
        if(step!=float(rate)-1)return;
        float value=std::bit_cast<float>(*m.Read(position));
        if(!std::isfinite(value) || value<0 || value>65536)return;
        // Preserve a fractional schedule position across native truncation.
        auto& saved=positions[position];
        if(value && value==std::trunc(saved.position) && saved.position>value){
            value=saved.position;
            m.Write(position,std::bit_cast<U>(value));
        }
        saved={value,tick};bits=std::bit_cast<U>(float(rate)/3.f);
    }
};
}
