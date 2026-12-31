// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include "phone/native.hpp"
#include <bit>
#include <cstring>

namespace saria::win64 {
// The MM scene and animation routines move many contiguous groups of words.
// Resolve a complete span once, keeping the ordinary path for contexts with
// I/O callbacks, malformed instructions, faults or a live store reservation.
inline Status mmTransfer(Context& c,U kind,U a,U pc){
    const U n=(a>>16)&15;
    const bool load=a&0x100000,wb=a&0x200000,up=a&0x800000,pre=a&0x1000000;
    const auto slow=[&]{return phone::phone_helper(&c,kind,a,pc);};
    if(c.access || (!load && c.exclusive_width))return slow();
    if(kind==phone::fp_mem){
        const U first=((a>>11)&30)|((a>>22)&1);
        const U off=(a&255)*4,count=pre&&!wb?1+((a>>8)&1):a&255;
        if(!count || first+count>32 || (wb&&n==15))return slow();
        const U addr=(n==15?pc+8:c.r[n])+(pre?(up?off:-off):0);
        if(addr&3)return slow();
        auto* p=memorySpan(c,addr,count*4);
        if(!p)return slow();
        if(load)std::memcpy(c.fp+first,p,count*4);
        else std::memcpy(p,c.fp+first,count*4);
        if(wb)c.r[n]+=up?off:-off;
        return ok;
    }
    U mask=a&65535;
    if(!mask || n==15 || (!load && (mask&32768)))return slow();
    const U delta=4*std::popcount(mask);
    const U addr=c.r[n]+(up?4*U(pre):4*U(!pre)-delta);
    auto* p=memorySpan(c,addr,delta);
    if(!p)return slow();
    do{
        const U i=std::countr_zero(mask);
        U& reg=i==15?c.missing_target:c.r[i];
        if(load)std::memcpy(&reg,p,4);
        else std::memcpy(p,&reg,4);
        mask&=mask-1;
        p+=4;
    }while(mask);
    if(wb)c.r[n]+=up?delta:-delta;
    return a&32768?branch_request:ok;
}
}
