// SPDX-License-Identifier: GPL-2.0-or-later
// Run against a private prepared pack. No instrument samples are embedded.
#include "../port/platform.hpp"
#include <memory>
#include <cassert>
#include <cmath>
#include <fcntl.h>
#include <unistd.h>
using namespace saria;
using namespace saria::port;
int main(int argc,char** argv){
    assert(argc==2);
    int fd=open(argv[1],O_RDONLY);
    assert(fd>=0);
    auto length=lseek(fd,0,SEEK_END);
    void* bytes=mmap(nullptr,length,PROT_READ,MAP_PRIVATE,fd,0);
    close(fd);
    assert(bytes!=MAP_FAILED);
    auto app=std::make_unique<Platform>();
    auto& p=*app;
    assert(saria_open_assets(&p.assets,bytes,length));
    p.jokerSound=true;
    constexpr U cue=0x010007e5,owner=0x7cb2d0;
    auto& mix=p.audio.mixer;
    auto energy=[&](int blocks){
        double sum=0;
        float samples[256];
        while(blocks--){
            mix.render(samples,128);
            for(float v:samples){assert(std::isfinite(v));sum+=v*v;}
        }
        return sum;
    };
    auto press=[&](U program,U key){
        auto& note=p.instrument;
        note.held=note.pending=true;note.program=program;note.note=key;
        assert(p.updateInstrument(owner,cue,1,.685039f));
    };
    for(U program=0;program<16;program++){
        press(program,5);
        double playing=energy(48);
        assert(playing>0 && !p.missingCues);
        assert(mix.releaseOwner(owner));
        double tail=energy(6);
        if(!program)assert(tail>0);
        unsigned blocks=6;
        while(blocks<4000 && energy(4)>0)blocks+=4;
        printf("Program %u held=%.6f release=%.6f blocks=%u\n",program,playing,tail,blocks);
        assert(blocks<4000 && !energy(4));
    }
    for(int n=0;n<24;n++){
        press(0,n%2?11:5);
        assert(energy(36)>0);
        assert(mix.releaseOwner(owner));
    }
    assert(energy(6)>0);energy(400);assert(!energy(4));
    app.reset();munmap(bytes,length);
}
