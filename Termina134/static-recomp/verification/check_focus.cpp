// SPDX-License-Identifier: GPL-2.0-or-later
#include "../port/audio.hpp"
#include <cassert>
#include <cmath>
#include <memory>
#include <cstdio>
int main(){
    using namespace saria::port;
    auto mixer=std::make_unique<Mixer>();
    const int16_t wave[]={12000,12000,12000,12000};
    assert(mixer->play(1,{wave,4,Mixer::rate,1,0,true},1,0,1));
    auto sample=[&](){
        float pcm[32]{};
        mixer->render(pcm,16);
        assert(pcm[30]==pcm[31]);
        return pcm[30];
    };
    const float full=sample();
    assert(full>0);
    mixer->setOutputLevel(0);
    mixer->setGameLevel(.75f);
    assert(!sample());
    mixer->setOutputLevel(.2f);
    assert(std::abs(sample()-.15f*full)<.00001f);
    mixer->setGameLevel(0);
    mixer->setOutputLevel(1);
    assert(!sample());
    mixer->setGameLevel(1);
    assert(sample()==full);
    puts("Game volume, Android focus loss, ducking and focus recovery passed");
}
