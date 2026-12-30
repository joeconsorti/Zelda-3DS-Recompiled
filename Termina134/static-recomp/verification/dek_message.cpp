// SPDX-License-Identifier: GPL-2.0-or-later
#include <fstream>
#include <cassert>
#include <iostream>
#include "../mm_owl_return.hpp"
using namespace saria;
using namespace saria::port;
int main(int argc,char** argv){
    Memory ram;PlusMemory m{ram};
    constexpr U owner=0x6b3740,base=0x900000;
    for(int i=1;i<argc;++i){
        std::ifstream f(argv[i],std::ios::binary);
        std::string data(std::istreambuf_iterator<char>(f),{});
        assert(!data.empty()&&m.Mapped(base,data.size()));
        std::memcpy(m.GetPointer(base),data.data(),data.size());
        m.Write(owner+4,base);m.Write(owner+8,base+16);m.Write(owner+12,data.size());m.Write(owner+16,20);
        MM3D::ClassicSaving::enabled=false;assert(owlMessage(m,owner)==owner);
        MM3D::ClassicSaving::enabled=true;
        auto ptr=owlMessage(m,owner);
        std::cout<<"Archive "<<*m.Read(base+12)<<" expanded="<<(ptr!=owner)<<std::endl;
        assert(ptr!=owner && m.Read(ptr+32+16+8)==0xff0000);
        auto lang=*m.Read(base+12);
        MM3D::ClassicSaving::resume_text_active=true;
        assert(owlMessage(m,owner)==ptr && m.Read(ptr+32+16+8)==0xff0001);
        MM3D::ClassicSaving::resume_text_active=false;
        constexpr U control=0x710000,play=0x320000,player=0x340000,owl=0x360000,
                    window=0x380000,pc=0x1fc928;
        m.Write(0x72f5c0,control);m.Write(control+0x16c,play);
        m.Write(0x1fc924,0xe92d4ff0);m.Write(0x224d04,0xe92d41f0);
        m.Write(0x22ce78,0xe92d43f0);m.Write(0x58da44,0xe1d021fc);
        m.Write(0x2004d4,0xe92d4010);m.Write(0x6b372c,window);
        m.Write(play+0x13c,0x402);m.Write(play+0x20dc,player);
        m.Write(player+0xe14,0x1fc924);m.Write(player+0x118,0xabcd00ef);
        m.Write(play+0x2118,owl);m.Write(owl,0x1b2);m.Write(owl+0x268,0x58da44);
        Context c{};assert(ram.attach(c));
        c.r[13]-=36;c.r[0]=player;c.r[1]=play;m.Write(c.r[13]+32,0x543210);
        OwlArrival arrival;
        arrival.arm(m);assert(arrival.remaining && MM3D::ClassicSaving::ResumeNoticeArmed());
        arrival.idle(ram,c,pc);
        assert(c.continuation==0x224d04 && c.r[13]==Memory::stackTop && c.r[14]==0x543210);
        assert(m.Read(player+0x118)==0x0c0100ef && MM3D::ClassicSaving::resume_text_active);
        m.Write(player+0x11dd0,0);
        c.r[4]=player;c.r[6]=play;c.r[0]=2;arrival.finish(m,c);
        assert(m.Read(player+0x11dd0)==owl);
        assert(m.Read(player+0x118)==0xabcd00ef && !MM3D::ClassicSaving::resume_text_active);
        // Closing an unrelated message must not claim the camera or
        // resurrect a stale owl when another actor takes focus.
        auto close=[&](U focus,U activeOwl,U playLink,U result){
            arrival.notice.player=player;arrival.notice.target=owl;arrival.notice.play=play;
            m.Write(player+0x11dd0,focus);m.Write(play+0x2118,activeOwl);
            m.Write(play+0x20dc,playLink);c.r[0]=result;
            arrival.finish(m,c);
            assert(m.Read(player+0x11dd0)==focus);
            arrival.reset();
        };
        close(0x370000,owl,player,2);
        close(0,0,player,2);
        close(0,owl,0,2);
        close(0,owl,player,1);
        arrival.arm(m);for(int n=0;n<=180;++n)arrival.observe(m);
        assert(!MM3D::ClassicSaving::ResumeNoticeArmed());
        assert(!memcmp(data.data(),m.GetPointer(base),data.size()));
        std::cout<<"Owl arrival, two-page return, focus ownership, cleanup and timeout verified for archive "<<lang<<std::endl;
        m.Write(owner+12,33);assert(owlMessage(m,owner)==owner);
    }
}
