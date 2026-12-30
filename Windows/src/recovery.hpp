// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include "backend.hpp"
#include "port/render_journal.hpp"
#include <array>
#ifdef TERMINA_BOOT
#include "port/thumb_recovery.hpp"
#else
#include "port/arm_recovery.hpp"
#endif

namespace saria::win64 {
// Use the same bounded interpreter as the phone. Only a missing branch
// target is eligible. Normal native blocks never enter this path.
inline U recoverCall(Context& c,std::span<const U> text,std::span<const U> slots,
                     const std::unordered_map<U,U>& redirects){
    constexpr U base=phone::base;
    if(!c.scheduled || !c.remaining || c.remaining>>63 || !c.ram || c.base!=base ||
       c.fault_pc<base || (c.fault_pc&3) || c.fault_pc+4!=c.r[14] ||
       (c.fault_pc-base)/4>=text.size() || slots.size()!=text.size())return 0;
    const U site=(c.fault_pc-base)/4;
    if(slots[site]==~0u || Wide(site)*4+4>c.size ||
       std::memcmp(c.ram+4*site,&text[site],4))return 0;
#ifdef TERMINA_BOOT
    U target=c.missing_target,reg=text[site]&15;
    if(!(target&1) || target<base || target>=0x1000000 ||
       (text[site]&0x0ffffff0)!=0x012fff30 || reg>=14 || c.r[reg]!=target)return 0;
    std::array<const U*,4096> pages{};
    std::array<U,2048> occupied{};
    pages[target>>12]=occupied.data();
    for(U i=0;i<24;i++){
        U addr=target+2*i;
        if((addr>>12)!=(target>>12))break;
        auto pos=addr-1-base;
        if(redirects.contains(addr) || pos/4>=text.size() || Wide(pos)+2>c.size ||
           std::memcmp(c.ram+pos,reinterpret_cast<const unsigned char*>(text.data())+pos,2))
            occupied[(addr>>1)&2047]=1;
    }
    auto original=c.thumb_pages;
    c.thumb_pages=pages.data();
    U count=port::thumbLeaf(c,text,slots,base);
    c.thumb_pages=original;
    return count;
#else
    return port::armLeaf(c,text,slots,base,c.remaining);
#endif
}

inline bool recoveryTest(){
    constexpr U base=phone::base;
    U code[]={0xe12fff33,0,0xe3a00007,0xe12fff1e};
    U slots[]={0,4,~0u,~0u};
    Context c{};
    c.base=base;c.fault_pc=base;c.scheduled=true;c.remaining=2;
    c.r[14]=base+4;
    c.r[3]=base+8;
#ifdef TERMINA_BOOT
    c.r[3]|=1;
    code[2]=0x47702007;
#endif
    c.missing_target=c.r[3];
    U ram[4];std::memcpy(ram,code,sizeof(code));
    c.size=sizeof(ram);c.ram=reinterpret_cast<unsigned char*>(ram);
    ram[2]^=1;
    if(recoverCall(c,code,slots,{}) || c.r[0])return false;
    ram[2]^=1;c.remaining=1;
    if(recoverCall(c,code,slots,{}) || c.r[0])return false;
    c.remaining=2;
    return recoverCall(c,code,slots,{})==2 && c.r[0]==7 && c.fault_pc==base+4 && !c.missing_target;
}
}
