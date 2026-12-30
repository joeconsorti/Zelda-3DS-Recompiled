// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include "../runtime.hpp"
#include <cstdio>
namespace saria::port {
inline U textureBytes(U w,U h,U fmt){
    if(!w || !h || w>1024 || h>1024 || ((w|h)&7))return 0;
    switch(fmt){
    case 0x67616756:case 0x675a:case 0x67616757:return w*h/2;
    case 0x675b:case 0x14016757:case 0x14016756:case 0x67606758:return w*h;
    case 0x83636754:case 0x14016758:case 0x80336752:case 0x80346752:return w*h*2;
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
