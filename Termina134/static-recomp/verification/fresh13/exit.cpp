// SPDX-License-Identifier: GPL-2.0-or-later
#include "port/platform.hpp"
#include <cassert>
#include <fcntl.h>
#include <sys/stat.h>
#include <cmath>
using namespace saria;
using namespace saria::port;
int main(int argc,char**argv){
    assert(argc==2);
    int fd=open(argv[1],O_RDONLY);struct stat st{};
    assert(fd>=0 && !fstat(fd,&st));
    void* data=mmap(nullptr,st.st_size,PROT_READ,MAP_PRIVATE,fd,0);close(fd);
    assert(data!=MAP_FAILED);
    auto instance=std::make_unique<Platform>();auto& p=*instance;
    assert(saria_open_assets(&p.assets,data,st.st_size));
    p.jokerSound=true;assert(p.ram.resize(false,0x100000));
    constexpr U player=0x7cbe1c,slot=6,rec=player+0x2ec+slot*0xfc,entrance=0x7751d8+0x3518;
    auto run=[&](bool change){
        p.submitted=1950;p.ram.put(entrance,0x100);
        p.ram.put(player+0x1abc,1u<<slot);p.ram.put(rec+0xc4,8182088);
        p.ram.put(rec+0xe0,0x40000000);
        for(U off:{0xcc,0xd0,0xd8})p.ram.put(rec+off,0x3f800000);
        Context c{};c.svc=StartSound;c.r[0]=rec;c.r[1]=0x010007ea;
        assert(p.soundRequest(c));
        double before=0,after=0;
        U stop=change?2003:2040;
        for(U i=1951;i<=2100;i++){
            p.submitted=i;
            if(change && i==stop)p.ram.put(entrance,0xd800);
            assert(p.updateSources());
            float pcm[3200]{};p.audio.mixer.render(pcm,1600);
            for(float v:pcm)(i<stop?before:after)+=double(v)*v;
            if(i>=stop)assert(!p.soundSources[slot].id && !p.audio.mixer.sourceActive(slot,0));
        }
        printf("Cue 2026 at tick 1950, stop %u, pre-stop energy %.6f, post-stop %.6f\n",stop,before,after);
        assert(before>0 && after==0);
    };
    run(true);run(false);
    instance.reset();munmap(data,st.st_size);
}
