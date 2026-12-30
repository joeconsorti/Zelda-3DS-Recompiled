// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include "mm_rumble_sites.hpp"
#include "mm3d/rumble_events.h"
namespace saria::mm {
static_assert(std::size(sites)==std::size(MM3D::Rumble::Sites));
template<class M> bool rumbleSitesMatch(M& m){
    for(auto& site:sites)
        for(unsigned n=0;n<3;++n)if(m.Read(site.pc+4*n)!=site.words[n])return false;
    return true;
}
template<class M,class R> void rumble(unsigned index,M& mem,const R& r){
    using namespace MM3D::Rumble;
    if(!enabled.load())return;
    const auto& s=Sites[index];
    struct View {
        M& m;
        auto Read32OrNullopt(std::uint32_t a){return m.Read(a);}
    } view{mem};
    const auto context=s.event==Event::Cutscene?r[6]:s.stack_actor_offset;
    const auto cue=EventCue(s.event,r[s.first_reg],r[s.second_reg],view,context);
    if(cue.intensity>0)Request(cue);
}
}
