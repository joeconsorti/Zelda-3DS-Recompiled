// SPDX-License-Identifier: GPL-2.0-or-later
#include "../mm_lights.hpp"
#include "../mm_file_fx.hpp"
#include "../mm_owl.hpp"
#include <cassert>
#include <cstdio>
using namespace saria;
using namespace saria::port;
int main(){
    unsigned char slot[0x118]{};
    float rows[3][4]{};
    const auto put=[&](int offset,float x){std::memcpy(slot+offset,&x,4);};
    // Captured Clock Town light geometry. Poison unused direction fields.
    std::memset(slot+0xa8,0xcc,12);
    put(0x84,-6.67f);put(0x88,63.8f);put(0x8c,-221.f);
    put(0xb4,.15f);put(0x10c,.01f);slot[0x114]=1;
    for(int j=0;j<3;++j)put(0xc4+4*j,1.f);
    packLight(slot,rows);
    assert(rows[0][0]==-6.67f && rows[0][2]==-221 && std::abs(rows[0][3]+1.f/72)<1.e-6f);
    assert(rows[1][0]==.48f && rows[2][0]==.15f);
    put(0xcc,.51f);packLight(slot,rows);
    assert(rows[1][0]==1 && rows[1][2]==.51f && rows[0][3]==-.01f);
    slot[0x114]=0;packLight(slot,rows);
    assert(!rows[0][0] && rows[1][0]==0 && rows[2][0]==.15f);
    put(0xa8,-.94f);put(0xac,.03f);put(0xb0,.01f);
    packLight(slot,rows);
    assert(rows[0][0]==.94f && rows[0][3]==1 && rows[1][0]==1);
    Frame f;
    f.vertices.resize(12);
    f.vertices[0].position[1]=240;f.vertices[0].color[3]=1;
    Draw bg{};bg.params.flags=2;bg.params.width=512;bg.params.height=256;bg.count=12;
    f.draws.push_back(bg);f.draws.push_back({});
    FileFx fx;fx.append(f,125);assert(f.draws.size()==2);
    f.dekPage=Frame::Files;
    Frame marked=f;
    fx.pending=5;fx.badges[0]={186,80,.75f,1};fx.badges[2]={186,175,.75f,1};
    fx.append(marked,120);assert(marked.draws.size()==4 && marked.draws.back().count==12);
    assert(marked.draws.back().params.texel==marked.draws[1].params.texel);
    fx.pending=0;
    Frame g=f;fx.append(f,130);fx.append(g,131);
    assert(f.draws.size()==3 && f.draws[1].count && f.draws[1].count%6==0 && !f.draws[2].count);
    assert(f.vertices[12].position[1]!=g.vertices[12].position[1]);
    Memory ram;PlusMemory m{ram};
    constexpr U actor=0x120000,hit=0x129000;
    m.Write(actor,0x1b2);m.Write(actor+0x1c,0x200);
    OwlMemory owl{{ram},actor};
    MM3D::ClassicSaving::enabled=true;
    assert(owl.feather() && !owl.locked());
    m.Write(actor+0x1c,2);m.Write(0x775324,0);m.Write(0x626c64,4);
    m.Write(actor+4,0);m.Write(actor+0x268,OwlMemory::idle);
    m.Write(actor+0x264,0);m.Write(actor+0x21c,0x200);m.Write(actor+0x248,hit);
    m.Write(hit,2);
    assert(!owl.feather() && !owl.locked());
    MM3D::OwlSword::enabled=true;
    assert(owl.locked());owl.update();
    assert(m.Read(actor+0x268)==OwlMemory::activate && !*m.Read(actor+0x21c));
    m.Write(0x775324,4);assert(!owl.locked());
    puts("Point, directional, invalid light, particle order/motion and owl hit passed");
}
