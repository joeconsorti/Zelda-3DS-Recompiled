// SPDX-License-Identifier: GPL-2.0-or-later
#include "port/pixels.hpp"
using namespace saria;
extern "C" U mmTexture(const unsigned char* src,U size,U w,U h,U fmt,unsigned char* dst){
 U bytes=port::textureBytes(w,h,fmt);
 if(!bytes || bytes>size)return 0;
 port::expandPixels(src,w,h,fmt,dst);return bytes;
}
