// SPDX-License-Identifier: GPL-2.0-or-later
#include "oot3d/pause_description.h"
#include <cassert>
#include <cstdio>
#include <map>

using namespace OOT3D;
struct Memory {
    std::map<uint32_t,uint32_t> words;
    std::optional<uint32_t> Read(uint32_t address) const {
        auto at=words.find(address);
        return at==words.end()?std::nullopt:std::optional{at->second};
    }
    bool Write(uint32_t address,uint32_t value){words[address]=value;return true;}
};
int main(){
    using namespace PauseDescription;
    Memory m;
    m.words[Message]=0x4ed0a0;
    m.words[Message+0xc]=1;
    m.words[Message+0xf38]=4;
    std::array<uint32_t,16> r{};
    std::array<uint32_t,64> f{};
    Hook h;
    r[0]=Message;
    h.Handle(m,r,f,0);
    auto parse=[&](int speed,unsigned count,float from,float to){
        DialogueSpeed::mode=speed;
        r[0]=Message+0xeac;r[1]=count;r[2]=0;
        f[1]=std::bit_cast<unsigned>(from);f[0]=std::bit_cast<unsigned>(to);
        h.Handle(m,r,f,4);
        return r[6];
    };
    for(unsigned i=0;i<20;i++){
        auto n=i%2;
        assert(parse(0,n,i*.5f,(i+1)*.5f)==n);
        assert(parse(1,n,i*.5f,(i+1)*.5f)==1);
        assert(parse(2,n,i*.5f,(i+1)*.5f)==4096);
    }
    assert(parse(1,2,40,42)==4);
    for(int wait:{5,6,7,13}){
        m.words[Message+0xf38]=wait;
        assert(parse(2,0,0,0)==0);
    }
    m.words[Message+0xf38]=4;
    h.advance_candidate=true;
    assert(parse(1,3,0,3)==1 && !r[2]);
    assert(parse(2,3,0,3)==4096 && !r[2]);
    r[0]+=4;r[1]=7;
    h.Handle(m,r,f,4);
    assert(r[6]==7);
    puts("Normal, doubled fractional steps, instant page, waits and other parsers passed");
}
