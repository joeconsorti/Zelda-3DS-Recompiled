// SPDX-License-Identifier: GPL-2.0-or-later
#include "mm_camera.hpp"
#include "port/platform.hpp"
#include <cassert>
#include <cstdio>
#include <fstream>
using namespace saria;
using namespace saria::port;
int main(int argc,char**argv){
    assert(argc==2);
    Platform::SoundSource exit{0x010007ea,8182088,5,1950,0,false,true};
    exit.exitEntrance=0x1234;
    assert(!exit.exitExpired(1998,0x1234));
    assert(exit.exitExpired(2003,0x1235));
    assert(exit.exitExpired(2040,0x1234));
    exit.held=true;assert(!exit.exitExpired(2150,0x1235));
    exit.held=false;exit.id=0x010007e5;assert(!exit.exitExpired(2150,0x1235));
    puts("PASS exit cue transfer, same-entrance timeout, held and instrument exclusions");
    Memory ram;assert(ram.resize(false,0x100000));
    std::ifstream f(argv[1],std::ios::binary|std::ios::ate);
    auto n=f.tellg();assert(n>0);f.seekg(0);
    assert(f.read((char*)ram.at(0x100000,n),n));
    constexpr U context=0x72f444,play=0x801eca0,cam=play+0x408,player=0x8040000,sp=0x80a0000;
    auto write=[&](U a,U b){assert(ram.put(a,b));};
    write(0x72f5c0,context);write(context+0x16c,play);write(play+0x13c,0x402);
    write(play+0x20dc,player);write(player,0xff020000);write(player+0x1fc,3u<<24);
    write(player+0x94,1);write(cam+0xa0,play);write(cam+0xa4,player);
    PlusMemory m{ram};MmCamera lens;lens.orbitEnabled=true;lens.secondary=1ull<<48;
    unsigned added=0;
    for(U i=1;i<91;i++){
        if(!MmCamera::freeRow(m,i)||MmCamera::playerMode(i,31))continue;
        write(cam+0x154,i<<16);write(cam+0x158,0);
        assert(lens.change(m,cam,0)==31);
        assert(lens.change(m,cam,9)==9);
        write(play+0x30,512);assert(lens.change(m,cam,0)==0);write(play+0x30,0);
        ++added;
    }
    assert(added>20);printf("PASS %u additional native orbit rows, lock and L exclusions\n",added);
    for(U i:{9,10,42,57,80})assert(!MmCamera::freeRow(m,i));
    write(cam+0x154,1u<<16);write(cam+0x158,31);
    U regs[16]{};regs[0]=cam;regs[13]=sp;
    lens.entry(m,regs);assert(regs[4]==cam);
    write(sp,std::bit_cast<U>(25.f));lens.radius(m,regs);
    assert(regs[2]==sp && std::bit_cast<float>(ram.get(sp))==31.f);
    write(player+0xdfc,0x8045000);lens.radius(m,regs);
    assert(std::bit_cast<float>(ram.get(sp))==31.f);
    puts("PASS grounded Deku orbit recovery and targeted distance preservation");
}
