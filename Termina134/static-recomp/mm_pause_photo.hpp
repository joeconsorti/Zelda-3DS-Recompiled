// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include <cstdint>
#include <cstring>

namespace saria::port::PausePhoto {
using Byte=unsigned char;
constexpr unsigned width=512,height=256,bytes=2*width*height;
constexpr unsigned transfer=0x6b7b74;

// US 1.1 0x120648. Keep the unusual 3/4/3-bit quantization of the
// inventory capture and leave the unused right and bottom margins alone.
inline void pack(const Byte* src,Byte* dst){
    for(unsigned x0=0;x0<400;x0+=8)
        for(unsigned y=0;y<240;++y){
            auto* out=dst+2*(width*y+x0);
            for(unsigned i=0;i<8;++i){
                auto* p=src+3*(240*(x0+i)+y);
                std::uint16_t v=((p[2]>>5)<<11)|((p[1]>>4)<<5)|(p[0]>>5);
                std::memcpy(out+i*2,&v,2);
            }
        }
}

// The native upload vertically flips rows before interleaving three
// bits of x and y. Emit one complete 8x8 tile at a time.
inline void tile(const Byte* src,Byte* dst){
    constexpr unsigned spread[]={0,1,4,5,16,17,20,21};
    for(unsigned y=0;y<height;y+=8)
        for(unsigned x=0;x<width;x+=8){
            for(unsigned line=0;line<8;++line){
                auto* row=src+2*((height-1-y-line)*width+x);
                auto* out=dst+4*spread[line];
                for(unsigned i=0;i<8;++i)std::memcpy(out+2*spread[i],row+2*i,2);
            }
            dst+=128;
        }
}
} // namespace saria::port::PausePhoto
