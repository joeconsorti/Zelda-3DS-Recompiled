// SPDX-License-Identifier: GPL-2.0-or-later
#include "../mm_atlas.hpp"
#include <cassert>
#include <cstdio>
using namespace saria;
using namespace saria::port;
int main(){
    Memory ram;
    PlusMemory m{ram};
    using A=MmAtlas;
    constexpr U page=0x6f45c0, game=0x800000, ui=0x820000, win=0x840000;
    for(int mode:{A::Closed,A::Browse,A::Fly,A::Question}){
        A::State state{};state[A::Screen]=mode;
        assert(!A::coversFrame(state,false));
        assert(A::coversFrame(state,true)==(mode!=A::Closed));
    }
    auto request=[&](U mode,U action){return A::request(m,mode<<8|action);};
    assert(!request(A::Fly,0));
    m.Write(0x656b14,page);m.Write(page,0x639e04);
    m.Write(A::manager+8,page);m.Write(A::manager+4,ui);
    m.Write(ui+0x16c,game);m.Write(game+0x13c,4<<8);
    m.Write(game+0x148,0x45);
    m.Write(page+0x74c,0x04030201);m.Write(page+0x78c,0x100);
    assert(A::capture(m,true,0)[A::Screen]==A::Browse);
    assert(A::capture(m,true,0)[A::Scene]==0x45);
    assert(!A::capture(m,false,0)[A::Screen]);
    assert(request(A::Browse,10)==2 && request(A::Browse,11)==512);
    assert(!request(A::Fly,4) && !request(A::Browse,0));
    m.Write(page+0x78c,0); // Interior map stays native.
    assert(!A::capture(m,true,0)[A::Screen] && !request(A::Browse,10));
    m.Write(page+0x78c,0x10100);
    for(U mask=0;mask<1024;mask++){
        m.Write(A::save+0x14c,mask);
        for(U i=0;i<10;i++){
            m.Write(page+0x74c,0x04030201);m.Write(game+0x86a8,4);
            bool unlocked=(mask>>i)&1;
            assert(request(A::Fly,i)==U(unlocked));
            U dest=unlocked?i:4;
            assert(m.Read(game+0x86a8)==dest);
            assert(m.Read(page+0x74c)==(dest<<24|0x030201));
            assert(m.Read(A::save+0x14c)==mask);
        }
    }
    m.Write(A::manager+12,game);assert(!request(A::Fly,4));
    m.Write(A::manager+12,0);m.Write(page+0x78c,0x1010100);
    m.Write(0x6b372c,win);m.Write(win+0x3f4,0x1b93);
    assert(!request(A::Question,14)); // Prompt still opening.
    m.Write(win+0x3dc,9);
    assert(!request(A::Fly,3) && request(A::Question,14)==1);
    m.Write(win+0x430,1);assert(request(A::Question,14)==2);
    m.Write(win+0x430,0);m.Write(A::save+0x14c,0);
    assert(!request(A::Question,14) && request(A::Question,10)==2);
    puts("PASS locked destinations, cursor copies, screen ownership and confirmation");
}
