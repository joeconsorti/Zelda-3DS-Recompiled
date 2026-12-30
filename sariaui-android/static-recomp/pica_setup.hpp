// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include "runtime.hpp"
#include <array>
#include <vector>
namespace saria {
// Validate startup lists before handing their indexed draws to the caller. Preserve ordered writes for later replay,
// since uniform and LUT ports cannot be represented by the last value alone.
struct PicaSetup {
    struct Write {U id,value,mask;};
    std::array<U,0x300> regs{};
    std::vector<Write> writes;
    U blocked{},vertices{},attributeLane{};
    template<class Draw> bool submit(const unsigned char* data,U size,Draw draw) {
        blocked=vertices=0;
        auto state=regs;
        U lane=attributeLane;
        if(!size || size%8 || size>1024*1024)return false;
        auto word=[&](U i){U v;std::memcpy(&v,data+4*i,4);return v;};
        std::vector<Write> pending;
        bool irq=false;
        struct DrawState {decltype(regs) state;size_t pos;};
        std::vector<DrawState> draws;
        for(U i=0;i<size/4;) {
            U h=word(i+1),extra=h>>20&255,mask=0;
            if(extra+2>size/4-i || irq)return false;
            for(U j=0;j<4;++j)if(h&(1u<<(16+j)))mask|=255u<<(8*j);
            for(U j=0;j<=extra;++j) {
                U id=(h&65535)+(h>>31?j:0),value=word(j?i+j+1:i);
                if(id>=regs.size() || irq)return false;
                if(id==0x22f && draws.size()<64) {
                    draws.push_back({state,pending.size()});
                } else if(id==0x22e || id==0x22f || id==0x23c || id==0x23d) {
                    blocked=id;vertices=state[0x228];return false;
                }
                state[id]=(state[id]&~mask)|(value&mask);
                // 0x232 selects the fixed attribute. Only index 15 is immediate mode.
                if(id==0x232)lane=0;
                if(id>=0x233 && id<=0x235) {
                    if((state[0x232]&15)==15){blocked=id;return false;}
                    if(++lane==3){lane=0;++state[0x232];}
                }
                if(id==0x10) {
                    if(mask!=~0u||value!=0x12345678)return false;
                    irq=true;
                }
                pending.push_back({id,value,mask});
            }
            i+=2+extra+(extra&1);
        }
        if(!irq || pending.size()+writes.size()>262144)return false;
        for(auto& d:draws) {
            blocked=0x22f;vertices=d.state[0x228];
            if(!draw(d.state,writes,pending,d.pos))return false;
        }
        blocked=0;
        writes.insert(writes.end(),pending.begin(),pending.end());
        regs=state;attributeLane=lane;
        return true;
    }
    bool submit(const unsigned char* data,U size) {
        return submit(data,size,[](auto&,auto&,auto&,size_t){return false;});
    }
};
}
