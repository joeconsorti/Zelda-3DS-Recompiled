// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include "../phone/native.hpp"

namespace saria::port {
inline constexpr U wideReader=0x1003f9;
// Translated slots are appended to the local module, outside original text.
// Check the real BLX halfword, never guest data at a synthetic PC.
inline bool thumbCaller(Context& c,std::span<const U> original,std::span<const U> entries,
                        U raw,U target){
    constexpr U base=phone::base;
    U pc=c.fault_pc;
    if(!c.scheduled || !c.ram || c.base!=base || pc<base || (pc&3) ||
       c.r[14]!=pc+4 || (pc-base)/4+1>=entries.size() ||
       entries[(pc-base)/4]==~0u || entries[(pc-base)/4+1]==~0u)return false;
    U op=0,reg;
    if(pc>=0x61cfb4){
        if(!(raw&1)||raw<base||raw>=0x61cfb4)return false;
        U off=raw-1-base;
        if(off/4>=original.size() || !transfer(c,raw-1,op,2,true) ||
           (op&0xff87)!=0x4780 || op!=((original[off/4]>>((off&2)*8))&65535))return false;
        reg=(op>>3)&15;
    }else{
        if((pc-base)/4>=original.size() || !transfer(c,pc,op,4,true) ||
           op!=original[(pc-base)/4] || (op&0x0ffffff0)!=0x012fff30 || (op>>28)==15)return false;
        reg=op&15;
    }
    return reg<14 && c.r[reg]==target && (target!=wideReader || reg==1);
}

// Rev 1's wide formatter advances a pointer, unlike the read-only leaves
// supported by thumbLeaf. Validate the original call, callback ABI and
// verified function before allowing exactly one cursor write.
inline U nativeWideRead(Context& c,std::span<const U> text){
    constexpr U entry=wideReader, offset=entry-1-phone::base;
    constexpr U length=10;
    if(!c.scheduled || !c.ram || c.base!=phone::base || c.r[1]!=entry ||
       c.fault_pc+4!=c.r[14] || c.r[14]<0x622e98 || c.r[14]>=0x623300 || c.r[0]!=c.r[4] ||
       offset+length>text.size_bytes() || offset+length>c.size)return 0;
    auto* code=reinterpret_cast<const unsigned char*>(text.data())+offset;
    if(std::memcmp(c.ram+offset,code,length))return 0;
    auto op=[&](U i){return U(code[i*2])|(U(code[i*2+1])<<8);};
    // LDR cursor, ADDS +2, STR cursor, LDRH character, BX LR.
    if(op(0)!=0x6901 || op(1)!=0x1c8a || op(2)!=0x6102 ||
       op(3)!=0x8808 || op(4)!=0x4770)return 0;
    U st=c.r[0],callback{},cursor{},ch{};
    if(st<0x61cfb4 || st>0xffffffec || (st&3) ||
       !transfer(c,st+12,callback,4,true) || callback!=entry ||
       !transfer(c,st+16,cursor,4,true) || (cursor&1) || cursor>0xfffffffd ||
       (cursor>=st+16 && cursor<=st+19) || !transfer(c,cursor,ch,2,true))return 0;
    U next=cursor+2;
    if(!transfer(c,st+16,next,4,false))return 0;
    c.r[1]=cursor;
    c.r[2]=add(c,cursor,2,0,true);
    c.r[0]=ch;
    c.fault_pc=c.r[14];
    c.missing_target=0;
    return 5;
}
}
