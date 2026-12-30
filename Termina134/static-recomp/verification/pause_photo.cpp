// SPDX-License-Identifier: GPL-2.0-or-later
// Compare to the original capture's scalar address calculation. Exercise
// full RGB range and padding even when the replay contains dark scenery.
#include "../mm_pause_photo.hpp"
#include <cassert>
#include <vector>
using namespace saria::port::PausePhoto;
int main(){
    std::vector<Byte> src(400*240*3),linear(bytes,0xad),tiled(bytes,0);
    unsigned seed=47;
    for(auto& b:src){
        seed=1664525u*seed+1013904223u;
        b=seed>>24;
    }
    pack(src.data(),linear.data());
    tile(linear.data(),tiled.data());
    for(unsigned y=0;y<256;++y)for(unsigned x=0;x<512;++x){
        unsigned val=0xadad;
        if(x<400 && y<240){
            const auto* p=src.data()+720*x+3*y;
            val=(p[2]/32)*2048+(p[1]/16)*32+p[0]/32;
        }
        const unsigned v=255-y;
        unsigned index=(v/8*64+x/8)*64;
        for(unsigned i=1;i<8;i*=2)index+=i*((x&i)+2*(v&i));
        assert(linear[2*(512*y+x)]==val%256 && linear[2*(512*y+x)+1]==val/256);
        assert(tiled[2*index]==val%256 && tiled[2*index+1]==val/256);
    }
}
