// SPDX-License-Identifier: GPL-2.0-or-later
#include "../pixels.hpp"
using namespace saria;
extern "C" int convertTexture(const unsigned char* src,U bytes,U w,U h,U fmt,char* key,unsigned char* dst){
    const U n=port::textureBytes(w,h,fmt);
    if(!n || bytes<n)return 0;
    port::textureKey(key,src,w,h,fmt);
    port::expandPixels(src,w,h,fmt,dst);
    return 1;
}
