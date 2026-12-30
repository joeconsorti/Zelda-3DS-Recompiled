// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include "textures.hpp"
#include <algorithm>
// Static assets are converted on the host. The native game also creates
// mutable images (font atlases, intensity maps and effect buffers).
namespace saria::port {
// Stock shadow combiners consume a luminance mask through t0.a. Restrict
// the swizzle to that three-stage layout. Smoke also uses L8.
template<class Ram>
inline bool luminanceMask(const Ram& ram,U material,U format){
    return format==0x14016756 && ram.get(material+0x13c)==0x03030302 &&
           ram.get(material+0x120)==3 && ram.get(material+0x124)==0x10000 &&
           ram.get(material+0x128)==0xffff0002;
}
namespace {
U rgba(U r,U g,U b,U a=255){return r|(g<<8)|(b<<16)|(a<<24);}
U five(U x){return ((x&31)<<3)|((x&31)>>2);}
U six(U x){return ((x&63)<<2)|((x&63)>>4);}
U etc(const unsigned char* p,U x,U y,bool alpha){
    constexpr int step[8][2]={{2,8},{5,17},{9,29},{13,42},{18,60},{24,80},{33,106},{47,183}};
    const U bit=4*x+y;
    const U a=alpha?((p[bit/2]>>(4*(bit%2)))&15)*17:255;
    if(alpha)p+=8;
    const bool other=((p[4]&1)?y:x)>=2;
    const U table=(p[4]>>(other?2:5))&7;
    int diff=step[table][(p[bit/8]>>(bit%8))&1];
    if((p[2+bit/8]>>(bit%8))&1)diff=-diff;
    auto channel=[&](int b){
        int v;
        if(p[4]&2){
            const int delta=(b&3)-(b&4);
            v=five(std::clamp((b>>3)+(other?delta:0),0,31));
        }else v=(other?(b&15):(b>>4))*17;
        return std::clamp(v+diff,0,255);
    };
    return rgba(channel(p[7]),channel(p[6]),channel(p[5]),a);
}
U sample(const unsigned char* src,U i,U fmt){
    if(fmt==0x675a || fmt==0x675b){
        U j=i%16,x=(j&1)|((j>>1)&2),y=((j>>1)&1)|((j>>2)&2);
        return etc(src+(i/16)*(fmt==0x675a?8:16),x,y,fmt==0x675b);
    }
    if(fmt==0x14016754){auto* p=src+3*i;return rgba(p[2],p[1],p[0]);}
    if(fmt==0x14016752){auto* p=src+4*i;return rgba(p[3],p[2],p[1],p[0]);}
    if(fmt==0x14016757)return rgba(255,255,255,src[i]);
    if(fmt==0x67616757)return rgba(255,255,255,((src[i/2]>>(4*(i%2)))&15)*17);
    if(fmt==0x67616756){U l=((src[i/2]>>(4*(i%2)))&15)*17;return rgba(l,l,l);}
    if(fmt==0x14016756)return rgba(src[i],src[i],src[i]);
    if(fmt==0x67606758){U v=(src[i]>>4)*17;return rgba(v,v,v,(src[i]&15)*17);}
    U v=src[2*i]+256u*src[2*i+1];
    switch(fmt){
    case 0x83636754:return rgba(five(v>>11),six(v>>5),five(v));
    case 0x80346752:return rgba(five(v>>11),five(v>>6),five(v>>1),(v&1)*255);
    case 0x80336752:return rgba((v>>12)*17,((v>>8)&15)*17,((v>>4)&15)*17,(v&15)*17);
    default:return rgba(v>>8,v>>8,v>>8,v&255);
    }
}
inline void expandPixels(const unsigned char* src,U w,U h,U fmt,unsigned char* dst){
    for(U y=0;y<h;++y)for(U x=0;x<w;++x){
        U i=(y/8*w/8+x/8)*64;
        for(U bit=0;bit<3;++bit)i|=(((x>>bit)&1)|(((y>>bit)&1)<<1))<<(bit*2);
        U value=sample(src,i,fmt);
        std::memcpy(dst+4*(w*y+x),&value,4);
    }
}
}
}
