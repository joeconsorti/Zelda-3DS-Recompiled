// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include "platform.hpp"
#include <algorithm>
namespace saria::port {
struct UiLayout {
    U obj{},base{},index{},start{},count{},topology{};
    U offsets[6]{},strides[6]{},capacity{},bytes{};
};
inline bool planarLayout(UiLayout& layout,U capacity,U flags,bool thirdUv=false){
    if(capacity>65536)return false;
    U offset=0;
    auto plane=[&](U slot,U width,U skip){
        if(flags&skip)return;
        layout.offsets[slot]=offset;
        layout.strides[slot]=width;
        offset+=capacity*width;
    };
    // Position, normal, first UV, color, second UV (0x40fca0..0x40fdf4).
    plane(0,12,0);
    plane(1,12,0x80);
    plane(3,8,0x10);
    plane(2,16,8);
    plane(4,8,0x40);
    // Saria UI meshes can have a separately allocated index buffer below
    // the planar vertex block. The descriptor, not their gap, sets its size.
    // The newer layout descriptor may have a third UV plane.
    if(thirdUv)plane(5,8,0x200);
    layout.capacity=capacity;
    layout.bytes=offset;
    return true;
}
inline bool Platform::finishView(U target){
    reason="unexpected display pass";
    U screen=0;
    switch(target){
    case 0x400:break;
    case 0x410:screen=2;break;
    case 0x401:screen=1;break;
    default:return false;
    }
    const U bit=1u<<screen;
    if((views&bit) || routed>frame.draws.size())return false;
    views|=bit;
    auto begin=frame.draws.begin()+routed;
    frame.draws.erase(std::remove_if(begin,frame.draws.end(),[&](const Draw& draw){
        return (draw.screen==3 && screen==1) || (draw.screen==4 && screen!=1);
    }),frame.draws.end());
    while(routed<frame.draws.size())frame.draws[routed++].screen=screen;
    return true;
}
inline bool Platform::copyBuffer(U destination,U source,U bytes){
    reason="invalid graphics buffer copy";
    if(!ram.at(destination,bytes) || !ram.at(source,bytes) || copies.size()>=65536)return false;
    // The game can still write to staging memory before submission.
    // Keep order, including when a later copy uses an earlier destination.
    copies.push_back({destination,source,bytes});
    return true;
}
inline bool Platform::drainCopies(size_t end){
    for(;copied<end;++copied){
        const auto& copy=copies[copied];
        // Arena extents can change after a copy is queued. Resolve both
        // spans again at the point where the staging bytes are consumed.
        if(!copy.bytes)continue;
        auto* dest=ram.at(copy.destination,copy.bytes);
        const auto* src=ram.at(copy.source,copy.bytes);
        if(!dest || !src){
            reason="retired graphics transfer range";
            return false;
        }
        std::memmove(dest,src,copy.bytes);
    }
    return true;
}
}
