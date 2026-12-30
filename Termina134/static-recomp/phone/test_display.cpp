// SPDX-License-Identifier: GPL-2.0-or-later
#include "draw.hpp"
#include <cassert>
#include <cstdio>
#define detile reference
#include "../display.hpp"
#undef detile
namespace saria {bool detile(const unsigned char*,unsigned char*);}
int main(){
    unsigned char src[32768],dst[32768]{},expected[32768]{};
    for(unsigned i=0;i<16384;++i) {src[i*2]=i;src[i*2+1]=i>>8;}
    saria::reference(src,expected);
    assert(saria::detile(src,dst));
    assert(!std::memcmp(dst,expected,sizeof(dst)));
    std::puts("ES compute matched all 16384 RGBA4 texels");
    using namespace saria::draw;
    Program p;
    p.desc[0]=15|(27<<5); // Write all lanes, identity swizzle.
    p.code[0]=19u<<26;
    p.code[1]=(19u<<26)|(1<<21)|(2<<12);
    p.code[2]=(19u<<26)|(2<<21);
    p.code[3]=34u<<26;
    Regs regs{};
    regs[0x2bb]=0x20;regs[0x50]=0x03020100;regs[0x51]=0x0b0a0908;
    auto shader=Translator(p,0).shader(regs);
    assert(!shader.empty());
    Mesh m;
    m.width=m.height=16;
    m.positions={-1,-1,-0.5,1,-1,-0.5,-1,1,-0.5,1,1,-0.5};
    m.indices={0,2,1,3};
    for(int i=0;i<4;i++)m.colors.insert(m.colors.end(),{0,1,0,1});
    Pixels result;
    assert(raster(m,p,shader,result));
    for(unsigned i=0;i<256;i++) {
        assert(result.color[i]==0xff00ff00);
        assert((result.depth[i]>>24)==255);
    }
    m.colors.assign(16,1);
    m.tw=m.th=2;
    m.texture.assign(4,0x800000ff);
    m.blend=true;
    m.background=result.color;
    assert(raster(m,p,shader,result));
    for(auto rgba:result.color) {
        assert((rgba&255)==128 && ((rgba>>8)&255)==127 && ((rgba>>16)&255)==0);
    }
    p.code[0]=63u<<26;
    assert(Translator(p,0).shader(regs).empty());
    assert(!Renderer::map({},0x185fffff,4));
    std::puts("Indexed green quad and blended red texture passed for all 256 pixels");
}
