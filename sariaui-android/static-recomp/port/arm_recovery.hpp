// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include "../runtime.hpp"
#include <bit>
#include <span>
namespace saria::port {
// Only direct calls or BLX register calls to a fully missing, read-only
// ARM leaf are eligible. Discard speculative registers on any mismatch.
inline U armLeaf(Context& c,std::span<const U> image,std::span<const U> entries,U base,Wide budget){
    const U target=c.missing_target,lr=c.r[14],site=c.fault_pc;
    if(!budget || !c.ram || c.base!=base || (target|lr|site)&3 || target<base || site<base ||
       Wide(site)+4!=lr || (lr-base)/4>=entries.size() || entries[(lr-base)/4]==~0u ||
       entries[(site-base)/4]==~0u || (site-base)/4>=image.size())return 0;
    const U call=image[(site-base)/4];
    if((call>>28)==15 || Wide(site-base)+4>c.size ||
       std::memcmp(c.ram+(site-base),&call,4))return 0;
    if((call&0x0f000000)==0x0b000000){
        const U offset=((call&0xffffff)<<2);
        if(site+8+(offset^0x2000000)-0x2000000!=target)return 0;
    }else if((call&0x0ffffff0)!=0x012fff30 || (call&15)>=14 || c.r[call&15]!=target)return 0;
    Context t=c;
    for(U i=0;i<24 && i<budget;++i){
        const Wide pos=Wide(target-base)+4*i;
        if(pos+4>t.size || pos/4>=image.size() || pos/4>=entries.size() || entries[pos/4]!=~0u)return 0;
        const U op=image[pos/4];
        if(std::memcmp(t.ram+pos,&op,4))return 0;
        if(op==0xe12fff1e){
            c=t;c.fault_pc=lr;c.missing_target=0;
            return i+1;
        }
        const U rd=(op>>12)&15,rn=(op>>16)&15;
        if(op>>28!=14 || rd>=13 || rn>=13)return 0;
        if((op&0x0fb00000)==0x05900000){
            const U width=op&0x400000?1:4;
            const Wide address=Wide(t.r[rn])+(op&4095);
            if(address+width>(1ull<<32) || address%width ||
               !transfer(t,U(address),t.r[rd],width,true))return 0;
        }else if((op&0x0e000000)==0x02000000 || ((op&0x0e000ff0)==0 && (op&15)<13)){
            const U b=op&0x02000000?std::rotr(op&255u,int((op>>8)&15)*2):t.r[op&15];
            const U a=t.r[rn];
            const bool flags=op&0x100000;
            switch((op>>21)&15){
            case 2:t.r[rd]=add(t,a,~b,1,flags);break;
            case 4:t.r[rd]=add(t,a,b,0,flags);break;
            case 13:if(flags || rn)return 0;t.r[rd]=b;break;
            default:return 0;
            }
        }else return 0;
    }
    return 0;
}
}
