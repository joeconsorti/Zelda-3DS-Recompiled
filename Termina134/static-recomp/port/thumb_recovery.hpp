// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include "../runtime.hpp"
#include <span>
namespace saria::port {
// Interpret only short, read-only Thumb-1 leaves from the verified code image.
// The speculative context is discarded unless BX LR reaches a compiled slot.
inline U thumbLeaf(Context& c,std::span<const U> image,std::span<const U> offsets,U base){
    U target=c.missing_target,lr=c.r[14];
    if(!(target&1)||target<base||target>=0x1000000||!c.thumb_pages||
       !c.thumb_pages[target>>12]||!c.scheduled||!c.remaining||c.remaining>>63||
       c.fault_pc+4!=lr||lr<base||(lr&3)||(lr-base)/4>=offsets.size()||
       offsets[(lr-base)/4]==~0u)return 0;
    Context t=c;
    auto* r=t.r;
    U pc=target-1;
    for(U n=1;n<=24 && n<=c.remaining;n++,pc+=2){
        if((pc>>12)!=(target>>12)||(pc-base)/4>=image.size()||
           c.thumb_pages[pc>>12][(pc>>1)&2047])return 0;
        U op=(image[(pc-base)/4]>>((pc&2)*8))&65535;
        U raw{};
        if(!transfer(t,pc,raw,2,true) || raw!=op)return 0;
        U d=op&7,a=(op>>3)&7,b=(op>>6)&7;
        if(op==0x4770){
            c=t;c.fault_pc=lr;c.missing_target=0;return n;
        }
        if((op&0xe000)==0x2000){
            U k=op&255,i=(op>>8)&7;
            switch((op>>11)&3){
            case 0:r[i]=k;t.flags=nz(k)|(t.flags&0x30000000);break;
            case 1:add(t,r[i],~k,1,true);break;
            case 2:r[i]=add(t,r[i],k,0,true);break;
            case 3:r[i]=add(t,r[i],~k,1,true);break;
            }
        }else if((op&0xf800)==0x1800){
            U v=op&1024?b:r[b];
            r[d]=op&512?add(t,r[a],~v,1,true):add(t,r[a],v,0,true);
        }else if((op&0xf800)==0x6800||(op&0xf800)==0x7800||(op&0xf800)==0x8800){
            U width=(op>>12)==6?4:(op>>12)==7?1:2;
            Wide addr=Wide(r[a])+((op>>6)&31)*width;
            if(addr+width>(1ull<<32)||addr%width||!transfer(t,U(addr),r[d],width,true))return 0;
        }else if((op&0xffc0)==0x4600)r[d]=r[a];
        else if((op&0xffc0)==0){
            r[d]=r[a];t.flags=nz(r[d])|(t.flags&0x30000000);
        }else return 0;
    }
    return 0;
}
}
