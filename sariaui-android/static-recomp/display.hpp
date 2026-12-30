// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include "runtime.hpp"
namespace saria {
// 128x128 RGBA4. The reference host detiles 8x8 Morton tiles to a linear buffer.
#ifdef SARIA_EMBED_HOST
bool detile(const unsigned char* src,unsigned char* dst);
#else
inline bool detile(const unsigned char* src,unsigned char* dst) {
    for(U y=0;y<128;++y)for(U x=0;x<128;++x) {
        U index=(y/8*16+x/8)*64;
        for(U i=0;i<3;++i)index|=(((x>>i)&1)|(((y>>i)&1)<<1))<<(2*i);
        std::memcpy(dst+2*(128*y+x),src+2*index,2);
    }
    return true;
}
#endif
}
