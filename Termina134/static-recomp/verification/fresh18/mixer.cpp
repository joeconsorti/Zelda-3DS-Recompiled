// SPDX-License-Identifier: GPL-2.0-or-later
#include "platform.hpp"
#include <cassert>
#include <cstdio>
using namespace saria::port;
int main(){
    auto m=std::make_unique<Mixer>();
    Sequence s{};
    short samples[]={500,-500};
    Sequence::Note note{};
    note.duration=~0u;note.gain=note.pitch=1;note.clip={samples,2,48000,1,0,true};
    s.notes.push_back(note);s.group=1;
    auto cue=[&](unsigned owner){
        assert(m->start(owner,s,1,1,0,0,0,0,0,0,0,false,0x010007ea));
    };
    cue(Mixer::sourceBase+4);
    cue(Mixer::musicBase);
    float out[960]{};
    for(int i=0;i<801;i++)m->render(out,480);
    assert(m->watch[0].load()==0x000807eafa000004ULL);
    assert(!m->watch[1].load());
    assert(m->stopOwner(Mixer::sourceBase+4));
    m->render(out,480);
    assert(!m->watch[0].load());
    puts("PASS mixer duration, effect ID, owner, music exclusion and release");
}
