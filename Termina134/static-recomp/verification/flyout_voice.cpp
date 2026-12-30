// SPDX-License-Identifier: GPL-2.0-or-later
// Real archive, source ownership and callback. Private pack path only.
// MM3D US: verify the option stored by 1fdf78, not a timer or a list of IDs.
#include "../cartridge_pack.hpp"
#include "../port/platform.hpp"
#include <cassert>
#include <cmath>
#include <memory>
#include <ctime>

using namespace saria;
using namespace saria::port;
namespace {
constexpr U player=0x7cbe1c,table=player+0x2ec,mask=player+0x1abc;
constexpr U actor=0x310000, dash=0x01000000u+1013, once=0x40000002u;
struct Session {
    std::unique_ptr<Platform> host=std::make_unique<Platform>();
    Platform& p=*host;
    Context c{};
    double energy{};
    unsigned samples{},maxLive{};
    Session(CartridgePack& pack){
        p.jokerSound=true;p.assets=pack.view();
        assert(p.ram.attach(c));
    }
    void request(U slot,U source=actor,U flags=once,U id=dash){
        const U record=table+slot*0xfc;
        assert(p.ram.put(mask,p.ram.get(mask)|(1u<<slot)));
        assert(p.ram.put(record+0xc4,source));
        assert(p.ram.put(record+0xe0,flags));
        for(U off:{0xcc,0xd0,0xd8})assert(p.ram.put(record+off,std::bit_cast<U>(1.f)));
        c.svc=StartSound;c.r[0]=record;c.r[1]=id;
        assert(p.soundRequest(c) && c.r[0]==0);
    }
    void submit(){
        ++p.submitted;
        assert(p.updateSources() && !p.missingCues);
        maxLive=std::max(maxLive,unsigned(std::popcount(p.ram.get(mask))));
    }
    void tick(){
        submit();
        // 48 kHz, game at 30 Hz, short asynchronous-style callback blocks.
        std::array<float,384> out{};
        for(int left=1600;left>0;left-=192){
            int n=std::min(left,192);
            p.audio.mixer.render(out.data(),n);
            for(int j=0;j<2*n;++j){
                assert(std::isfinite(out[j]));
                energy+=double(out[j])*out[j];
                ++samples;
            }
        }
    }
};
}
int main(int argc,char**argv){
    CartridgePack pack;
    assert(argc==2 && pack.open(argv[1]));
    // Recorded spatial slots on the Deku street route, frames 1245..1251.
    const auto begin=std::clock();
    for(unsigned pass=0;pass<80;++pass){
        Session s(pack);
        for(U slot:{2,0,5,7,8,9,10}){s.request(slot);s.tick();}
        if(!pass)printf("Seven-frame dash: starts=%u max_slots=%u rms=%.6f\n",
            s.p.sourceStarts,s.maxLive,std::sqrt(s.energy/s.samples));
#ifndef FLYOUT_PROFILE
        assert(s.p.sourceStarts==1 && s.maxLive==1 && s.energy>0);
#endif
    }
    printf("CPU for 80 bursts: %.2f ms\n",1000.*(std::clock()-begin)/CLOCKS_PER_SEC);
#ifndef FLYOUT_PROFILE
    Session s(pack);
    s.request(2);s.request(2);s.request(5);
    s.submit(); // mixer has not consumed the start yet
    s.request(6);s.tick();
    assert(s.p.sourceStarts==1 && s.p.ram.get(mask)==4 && s.energy>0);
    s.request(4,actor+16);s.tick();
    assert(s.p.sourceStarts==2);
    for(int i=0;i<90;++i)s.tick();
    assert(!s.p.ram.get(mask));
    s.request(0);s.tick();
    assert(s.p.sourceStarts==3);
    s.request(3,actor,2);s.tick();
    assert(s.p.sourceStarts==4);
    // The same actor's vanish sound (693) has its own bit-30 rule.
    // It must not be muted by the dash, even before the first callback.
    Session other(pack);
    other.request(0);
    other.request(1,actor,0x50000020u,0x01000000u+693);
    other.request(2,actor,0x50000020u,0x01000000u+693);
    other.tick();
    assert(other.p.sourceStarts==2 && other.p.suppressedSourceStarts==1);
    // A completed record whose slot was reassigned cannot veto a new onset.
    assert(other.p.ram.put(table+0xc4,actor+32));
    other.request(4);
    other.tick();
    assert(other.p.sourceStarts==3 && other.p.ram.get(table+0xc4)==actor+32);
    Session ordinary(pack);
    ordinary.request(2,actor,0x10000000u,0x01000003u);
    ordinary.request(3,actor,0x10000000u,0x01000003u);
    ordinary.tick();
    assert(ordinary.p.sourceStarts==2);
    puts("PASS pending, same slot, independent sources, rearm and unflagged repeats");
#endif
}
