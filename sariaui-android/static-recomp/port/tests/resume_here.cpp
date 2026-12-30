// SPDX-License-Identifier: GPL-2.0-or-later
#include "../frame.hpp"
#include "../resume_here.hpp"
#include <cassert>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <optional>
#include <unordered_map>
using namespace saria;
using namespace saria::port;

struct Sim {
    struct Memory {
        std::unordered_map<U,U> words;
        unsigned char slot[5340]{};
        U get(U p){return words[p];}
        unsigned char* at(U p,U){return p?slot:nullptr;}
        std::optional<U> Read(U p){return get(p);}
        void Write(U p,U value){words[p]=value;}
    } ram;
    Saves saves;
    Wide displayTicks=70;
};
int main(int argc,char** argv){
    assert(argc==2 && std::filesystem::is_empty(argv[1]));
    Sim game;
    auto& m=game.ram;
    auto& files=game.saves;
    assert(files.openDirectory(argv[1]));
    ResumeHere here;
    constexpr U save=ResumeHere::save,play=0x8200000,actor=0x8400000,scene=0x51; // Hyrule Field
    // Mock a grounded player and an entrance with all four variants.
    m.Write(0x5043e0,play);m.Write(play+0x100,0x203);m.Write(play+0x438,play);
    m.Write(play+0x104,scene);m.Write(play+0x20ac,actor);m.Write(play+0x43c,actor);
    m.Write(play+0x7f24,256);m.Write(0x50af34+0x34,2);
    m.Write(actor+0x90,1);m.Write(actor+0x1708,OOT3D::GroundJump::OrdinaryActions[0]);
    m.Write(save+0x44,0x30);m.Write(save,0x200);
    m.Write(actor+0x28,std::bit_cast<U>(145.5f));m.Write(actor+0xbc,0x45cd0000);
    for(U i=0;i<4;++i)m.Write(ResumeHere::entranceTable+0x800+4*i,scene);
    here.poll(game,m);
    assert(files.location.valid());
    auto loc=files.location;
    constexpr char path[]="data:/save00.bin";
    assert(files.write(path,m.slot,sizeof(m.slot))==Saves::success);
    assert(files.position(0,m.slot).version==2 && files.position(0,m.slot).valid());
    assert(loc.xyz[0]==0 && loc.xyz[1]==0 && loc.xyz[2]==0 && loc.yaw==0);
    // A legacy v1 record must still route the scene, without applying the
    // saved transform to the live player or sweeping through collision.
    loc.version=1;
    loc.xyz[0]=std::bit_cast<U>(145.5f);
    loc.xyz[2]=std::bit_cast<U>(-850.f);
    loc.yaw=0x45cd;
    files.location=loc;
    for(auto id:{0u,4u,0x34u,0x55u,0x3eu}){
        auto p=loc;p.scene=id;assert(!p.valid());
    }
    assert(files.write(path,m.slot,sizeof(m.slot))==Saves::success);
    assert(files.position(0,m.slot).version==1);
    std::vector<unsigned char> copy;
    assert(files.read(path,copy)==Saves::success && copy.size()==sizeof m.slot);
    assert(!std::memcmp(copy.data(),m.slot,copy.size()));
    assert(files.position(0,m.slot).valid() && !files.position(1,m.slot).valid());
    m.slot[45]=3;assert(!files.position(0,m.slot).valid());m.slot[45]=0;
    m.Write(0x587950,0xef000000); // same bank with the alternate quest enabled
    m.Write(0x5043e0,0);m.Write(save,5);m.Write(actor+0x28,0);m.Write(actor+0xbc,0);
    here.arm(game,m,0);here.poll(game,m);
    assert(m.get(save)==0x200);
    m.Write(0x5043e0,play);
    m.Write(actor+0x30,std::bit_cast<U>(20.f));
    const auto initial=m.words;
    for(int i=0;i<1300;++i){here.poll(game,m);++game.displayTicks;}
    for(auto [address,value]:m.words){
        if(address>=actor && address<actor+0x2a4c)
            assert(value==(initial.count(address)?initial.at(address):0));
    }
    // Never replay a late file load on a subsequent warp.
    here.arm(game,m,0);here.poll(game,m);
    m.Write(0x5043e0,0);m.Write(save,5);here.poll(game,m);assert(m.get(save)==5);
    // Recheck the variant table and the active slot at the point of use.
    here.arm(game,m,0);m.Write(ResumeHere::entranceTable+0x80c,0x55);
    here.poll(game,m);assert(m.get(save)==5);
    m.Write(ResumeHere::entranceTable+0x80c,scene);
    here.arm(game,m,0);m.Write(save+0x14dc,1);here.poll(game,m);
    m.Write(save+0x14dc,0);here.poll(game,m);assert(m.get(save)==5);
    here.arm(game,m,0);game.displayTicks+=1201;here.poll(game,m);assert(m.get(save)==5);
    here.arm(game,m,0);Saves::resumeHere=false;here.poll(game,m);
    assert(!files.position(0,m.slot).valid() && m.get(save)==5);
    Saves::resumeHere=true;
    std::ofstream(std::string(argv[1])+"/.return0",std::ios::binary).put(0);
    assert(!files.position(0,m.slot).valid());
    files.location=loc;assert(files.write(path,m.slot,sizeof m.slot)==Saves::success);
    constexpr char dest[]="data:/save01.bin";
    assert(files.write(dest,copy.data(),copy.size())==Saves::success);
    assert(files.erase(path)==Saves::success && !files.position(0,m.slot).valid());
    assert(files.readRecoverable(path,copy)==Saves::missing);
    assert(files.read(dest,copy)==Saves::success && copy.size()==sizeof m.slot);
    assert(!std::memcmp(copy.data(),m.slot,copy.size()));
    puts("Saved-area entrance, legacy records, no post-spawn movement, exclusions, copy and erase passed");
}
