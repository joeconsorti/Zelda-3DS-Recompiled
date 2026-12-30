// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include "../runtime.hpp"
#include <cstdio>
namespace saria::port {
// Internal tags distinguish raw PICA channels from white RGB font masks.
inline constexpr U picaRG8=0x80000006,picaA8=0x80000008,picaA4=0x8000000b;
inline constexpr U mmTextureFormats[]={0x14016752,0x14016754,0x80346752,0x83636754,0x80336752,0x14016758,
                               picaRG8,0x14016756,picaA8,0x67606758,0x67616756,picaA4,0x675a,0x675b};
inline U textureBytes(U w,U h,U fmt){
    if(!w || !h || w>1024 || h>1024 || ((w|h)&7))return 0;
    switch(fmt){
    case picaA4:case 0x67616756:case 0x675a:case 0x67616757:return w*h/2;
    case picaA8:case 0x675b:case 0x14016757:case 0x14016756:case 0x67606758:return w*h;
    case picaRG8:case 0x83636754:case 0x14016758:case 0x80336752:case 0x80346752:return w*h*2;
    case 0x14016754:return w*h*3;
    case 0x14016752:return w*h*4;
    default:return 0;
    }
}
inline Wide textureKey(char* key,const unsigned char* src,U w,U h,U format){
    Wide hash=14695981039346656037ull;
    for(U i=0,n=textureBytes(w,h,format);i<n;++i)hash=(hash^src[i])*1099511628211ull;
    std::snprintf(key,64,"@rgba/%08x/%ux%u/%016llx",format,w,h,(unsigned long long)hash);
    return hash;
}
}
