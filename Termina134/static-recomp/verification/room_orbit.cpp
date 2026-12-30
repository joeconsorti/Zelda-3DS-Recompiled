// SPDX-License-Identifier: GPL-2.0-or-later
#include <cassert>
#include <cstdio>
#include <cmath>
#include "../mm_camera.hpp"
using namespace saria;
using namespace saria::port;
namespace cd=MM3D::CameraDistance;
int main(){
    Memory ram;PlusMemory m{ram};MmCamera c;Context cpu{};
    const U game=0x300000,player=0x400000,cam=game+0x408,stack=0x500000;
    m.Write(0x72f5c0,0x200000);m.Write(0x20016c,game);m.Write(game+0x13c,0x402);
    m.Write(game+0x20dc,player);m.Write(cam+0xa0,game);m.Write(cam+0xa4,player);
    m.Write(player,0x20000);m.Write(player+0x1fc,4<<24);
    for(U row:{1,0x39}){
        const U modes=0x150000+row*256;
        m.Write(0x667894+12*row,0x401);m.Write(0x66789c+12*row,modes);
        m.Write(modes,0xa0002);m.Write(modes+4,modes+16);m.Write(modes+24,0x20000+(row==1?320:160));
    }
    m.Write(cam+0x154,0x390000);
    c.orbitEnabled=true;c.secondary=padSample(0,1,0);
    cd::Vec at{0,40,0},eye{0,44,50},pos{};
    cd::WriteVec(m,stack+0x40,at);cd::WriteVec(m,stack+0x34,eye);
    cpu.r[4]=cam;cpu.r[13]=stack;cpu.r[1]=stack+0x34;cpu.r[2]=stack+0x40;
    assert(c.publish(ram,cpu,10) && cpu.continuation==cd::Retail.collision);
    assert(cd::ReadVec(m,cpu.r[13],pos) && pos[0]<-1 && std::abs(cd::Distance(at,pos)-156.16f)<.01f);
    assert(pos[1]<=eye[1]);
    const auto saved=pos;
    pos={-2,40,22};cd::WriteVec(m,cpu.r[13],pos);cpu.r[0]=1;
    assert(c.publish(ram,cpu,10) && cpu.continuation==cd::Retail.look_at && cpu.r[13]==stack);
    assert(cd::ReadVec(m,stack+0x34,eye) && eye==pos);
    cd::WriteVec(m,stack+0x34,{0,44,50});
    c.secondary=0;auto candidate=c.clearance(m,cam,stack+0x34,stack+0x40,11);
    assert(candidate && *candidate==saved);
    m.Write(cam+0x158,10);assert(!c.clearance(m,cam,stack+0x34,stack+0x40,12));
    m.Write(cam+0x158,31);m.Write(cam+0x154,1<<16);
    cd::WriteVec(m,stack+0x34,{30,55,40});
    candidate=c.clearance(m,cam,stack+0x34,stack+0x40,13);
    assert(candidate && (*candidate)[1]==55 && std::abs(cd::Distance(at,*candidate)-156.16f)<.01f);
    m.Write(game+0xa78,1<<16);assert(!c.clearance(m,cam,stack+0x34,stack+0x40,14));
    // Buried, on a follow-only row. It must rotate even when the game
    // cannot accept a switch to native FREECAMERA.
    m.Write(game+0xa78,0);m.Write(player+0x1fc,3<<24);
    m.Write(player+0x11db8,0x100);m.Write(cam+0x158,15);
    c.secondary=padSample(0,1,0);
    cd::WriteVec(m,stack+0x34,{0,44,50});
    auto turn=c.clearance(m,cam,stack+0x34,stack+0x40,16);
    assert(turn && (*turn)[0]<-1);
    c.secondary=0;
    auto held=c.clearance(m,cam,stack+0x34,stack+0x40,17);
    assert(held && *held==*turn);
    m.Write(player+0xdfc,0x500000);
    assert(!c.clearance(m,cam,stack+0x34,stack+0x40,18));
    m.Write(player+0xdfc,0);m.Write(player+0x11db8,0);
    assert(!c.clearance(m,cam,stack+0x34,stack+0x40,19));
    puts("PASS short follow orbit, wall return, stick release, targeting, level retry, subcamera and flower");
}
