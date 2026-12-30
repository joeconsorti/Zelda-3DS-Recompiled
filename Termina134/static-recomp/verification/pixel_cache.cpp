// SPDX-License-Identifier: GPL-2.0-or-later
#include "../mm_pixel_cache.hpp"
#include <cassert>
#include <cstdio>
using namespace saria;
using namespace saria::port;
int main(){
    MmPixelCache c;
    for(U fmt:{0x675au,0x675bu,0x14016752u,0x80336752u,0x67616757u,0x14016757u}){
        std::vector<unsigned char> src(textureBytes(256,256,fmt),11);
        std::vector<U> a(256*256),b(a);
        auto check=[&](U ptr,bool hit){
            expandPixels(src.data(),256,256,fmt,reinterpret_cast<unsigned char*>(a.data()));
            assert(c.expand(ptr,src.data(),256,256,fmt,b.data())==hit);
            assert(a==b);
        };
        check(1,false);check(1,true);
        src.back()^=127;check(1,false);check(1,true);
        for(U i=2;i<40;++i)check(i,false);
        check(1,false);c.clear();check(1,false);
    }
    puts("Decoded pixels matched on hits, mutations, eviction and clear.");
}
