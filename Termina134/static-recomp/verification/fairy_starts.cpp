// SPDX-License-Identifier: GPL-2.0-or-later
// Exercise the real spatial source allocator and mixer with a private archive.
#include "../cartridge_pack.hpp"
#include "../port/platform.hpp"
#include <cassert>
#include <memory>
#include <cmath>
using namespace saria;
using namespace saria::port;
int main(int argc,char**argv){
    assert(argc==2);
    CartridgePack pack;
    assert(pack.open(argv[1]));
    constexpr U player=0x7cbe1c,table=player+0x2ec,mask=player+0x1abc;
    for(U index:{625,1046,1079,1080,2000,2001,2002}){
        auto host=std::make_unique<Platform>();
        auto& p=*host;
        p.jokerSound=true;p.assets=pack.view();
        Context c{};
        assert(p.ram.attach(c));
        auto start=[&](U slot){
            U record=table+slot*0xfc;
            p.ram.put(mask,p.ram.get(mask)|(1u<<slot));
            p.ram.put(record+0xc4,0x310000);
            for(U off:{0xcc,0xd0,0xd8})p.ram.put(record+off,std::bit_cast<U>(1.f));
            c.svc=StartSound;c.r[0]=record;c.r[1]=0x01000000+index;
            assert(p.soundRequest(c));
        };
        float peak=0;
        for(unsigned tick=0;tick<45;tick++){
            if(tick<12)for(unsigned i=0;i<1000;i++)start(i%4);
            ++p.submitted;
            assert(p.updateSources());
            std::array<float,3200> out{};
            p.audio.mixer.render(out.data(),1600);
            for(float x:out){assert(std::isfinite(x));peak=std::max(peak,std::abs(x));}
        }
        assert(p.sourceStarts==1 && peak>0 && p.missingCues==0);
        start(0);++p.submitted;assert(p.updateSources() && p.sourceStarts==2);
        printf("PASS %u: 12000 requests, one onset, peak %.4f, later restart\n",index,peak);
    }
    Platform::FairyStarts events;
    for(int i=0;i<100;++i)assert(!events.repeated(0x01000003,42));
}
