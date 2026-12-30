// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include "port/frame.hpp"
namespace saria::port {
// Read the live immediate-mode planes before the vertex buffers are reused.
// The upper-screen threshold, reduction, optional ping-pong filter and
// composite become one native bloom request, never four visible UI quads.
struct MmPost {
    U draws{},chains{},handled{},unknown{},extra{};
    U step{},small{},taps{};
    void finish(){
        unknown+=step+taps;
        step=small=taps=0;
    }
    template<class Ram>
    void submit(const Ram& ram,Frame& frame,U node){
        ++draws;
        auto reject=[&]{finish();++unknown;};
        if(!ram.at(node,0x610) || ram.get(node+0x60c)!=4 ||
           (ram.get(node+0x5f6)&65535)!=5)return reject();
        const U a=ram.get(node+0x2a8),b=ram.get(node+0x2ac),c=ram.get(node+0x2b0);
        auto dimensions=[&](U ptr)->U{
            if(!ptr || !ram.at(ptr,44) || ram.get(ptr+4)!=0xde1 || !ram.get(ptr+24))return 0;
            return ram.get(ptr+28);
        };
        const U op=ram.get(node+0xac),stage=ram.get(node+0xc0);
        if(!a && !b && !c && !op && stage==0x0f0f0f0f){
            finish();
            step=1;return;
        }
        if(step==1 && !b && !c && dimensions(a)==0x1000100 &&
           op==0x030e0e03 && stage==0x0f0e0e0f){
            step=2;return;
        }
        if(step==2 && !b && !c && dimensions(a)==0x400020 && op==0x03000003){
            small=a;step=3;return;
        }
        if(step==3 && op==0x0e0e0e03 && stage==0x0e0f0e04){
            if(a && a==b && b==c && dimensions(a) && taps<64){
                ++taps;return;
            }
            if(a==small && dimensions(b)==0x200010 && !c && !(taps&1)){
                ++chains;
                handled+=4+taps;extra+=taps;
                frame.glowRequested=true;
                step=small=taps=0;
                return;
            }
        }
        reject();
    }
};
}
