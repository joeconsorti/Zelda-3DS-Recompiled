// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include "port/display_ops.hpp"
#include <bit>

namespace saria::port {
// The index span has already been checked by mmLayout. Quad strips link
// successive quads with duplicated endpoints, even at the end of a full
// buffer. The last triangle (N-1,N-1,N) has zero area. Keep its length
// and winding but never fetch a vertex from beyond the plane.
inline U mmUiIndex(const Memory& ram,const UiLayout& layout,U i){
    auto read=[&](U at){
        uint16_t value;
        std::memcpy(&value,ram.at(layout.index+2*at,2),2);
        return U(value);
    };
    const U id=read(i);
    if(id==layout.capacity && layout.topology==5 && i>=2 && i+1==layout.count &&
       read(i-1)==id-1 && read(i-2)==id-1)return id-1;
    return id;
}

// MM 0x1320c4 binds the currently selected plane pair, 0x132380
// prepares a static UI node and emits its indexed geometry. Do not
// confuse a template prepared at startup with a visible screen draw.
inline bool mmLayout(const Memory& ram,U node,UiLayout& out,const char** failure=nullptr){
    auto reject=[&](const char* reason){
        if(failure)*failure=reason;
        return false;
    };
    if(!ram.at(node,0x594))return reject("UI node");
    const U material=ram.get(node+0x584),instance=ram.get(node+0x588);
    if(!ram.at(instance,0x248))return reject("UI instance");
    const U count=ram.get(instance+0x244);
    // Same signed primitive guard as OoT3D Platform::draw. Empty nodes
    // don't need a material, vertex planes, or any frame allocations.
    if(std::bit_cast<int32_t>(count)<3){
        out={};
        out.obj=node;
        return true;
    }
    if(!ram.at(material,0x200))return reject("UI material");
    const U desc=ram.get(material);
    if(!ram.at(desc,40))return reject("UI descriptor");
    const U flags=ram.get(desc+28),capacity=ram.get(desc+12);
    UiLayout layout{};
    layout.obj=node;
    layout.count=count;
    layout.topology=(flags&0x20)?4:5;
    if(count>65535 || (layout.topology==4 && count%3))return reject("UI primitive count");
    if(!planarLayout(layout,capacity?capacity:4,flags,true))return reject("UI capacity");
    // Vertex and index owners have independent active buffer selectors.
    auto current=[&](U owner,U offset)->U{
        if(!ram.at(owner,offset+12))return 0;
        U slot=*ram.at(owner+offset,1)==1?(*ram.at(owner+offset+1,1)&1):0;
        return ram.get(owner+offset+4+slot*4);
    };
    layout.base=current(ram.get(material+0x1f8),0x18);
    layout.index=current(ram.get(material+0x1fc),0x14);
    if(layout.index!=ram.get(node+0x64))return reject("UI selected index");
    if(!layout.base || !ram.at(layout.base,layout.bytes))return reject("UI vertex range");
    if(!layout.index || !ram.at(layout.index,layout.count*2))return reject("UI index range");
    // 132104 tail-calls 141930 for dynamic planes. It refreshes the
    // vertex offsets only. The original index binding remains live.
    // Accept a retained binding only if the same owner lists it as its
    // second buffer and the selected slot agrees with the object's handle.
    const U plane=node+0x60;
    const U origin=ram.get(plane+0x194)<<3;
    const U offset=ram.get(plane+0x2fc);
    if((origin!=0x18000000 && origin!=0x18180000) || offset>=0x10000000)return reject("UI plane origin");
    const U address=origin+offset;
    const U bound=address>=0x20000000 && address<0x28000000?address-0xc000000:
                  address>=0x18000000 && address<0x18600000?address+0x7000000:0;
    if(layout.index!=bound){
        const U owner=ram.get(material+0x1fc);
        const U alternate=ram.get(owner+0x18+4*(1-(*ram.at(owner+0x15,1)&1)));
        if(!bound || !(flags&0x100) || *ram.at(owner+0x14,1)!=1 ||
           layout.index!=ram.get(node+0x64) || bound!=alternate || !ram.at(bound,layout.count*2)){
            printf("Unrecognized UI index plane selected=%x bound=%x alternate=%x mode=%u flags=%x\n",
                layout.index,bound,alternate,*ram.at(owner+0x14,1),flags);
            return reject("UI index binding");
        }
        if(getenv("TRACE_CUES"))printf("Retained UI binding selected=%x bound=%x count=%u\n",layout.index,bound,layout.count);
        layout.index=bound;
    }
    for(U i=0;i<layout.count;i++){
        const U index=mmUiIndex(ram,layout,i);
        if(index>=layout.capacity){
            if(failure)printf("UI index node=%x base=%x index=%x element=%u value=%u capacity=%u\n",
                              node,layout.base,layout.index,i,unsigned(index),layout.capacity);
            return reject("UI index outside plane");
        }
    }
    out=layout;
    return true;
}
}
