// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
// Only in a disposable offline process after its normal boot checks.
// 173454 stages the queued request and starts the fanfare on channel 3.
static bool checkDawn(Boot& host,const phone::Executable& game,Context c){
    auto& ram=host.ram;
    auto& sound=host.sound;
    auto& mixer=host.audio.mixer;
    constexpr U queue=0x7ce458, dayAddr=0x7751ec, player=JokerAudio::streamPlayer;
    constexpr U stack=0x0ff20000, pending=0x0100001d, fanfare=0x01000086;
    c.r[13]=stack;
    c.remaining=20000000;
    auto call=[&](U target,U arg,U flag){
        Context t=c;
        t.r[14]=0xfffffff0;
        t.r[0]=arg;t.r[1]=0;t.r[2]=0;t.r[3]=flag;
        auto result=game.run(&t,target);
        return result==bad_target && t.missing_target==0xfffffff0 && t.r[13]==stack;
    };
    std::array<float,3200> samples{};
    auto queued=[&](){return *ram.at(queue+32,1)==1 && ram.get(queue+36)==pending;};
    for(U day=1;day<=3;++day){
        ram.put(dayAddr,day);
        if(!call(0x1dc0e0,player,1) || !call(0x173454,pending,0))return false;
        if(!queued() || sound.playing[3]!=fanfare || sound.playing[0])return false;
        const U starts=sound.streamStarts;
        U blocks=0;
        while(mixer.musicActive(3,sound.tickets[3]) && blocks<600){
            if(!sound.updateStreams(host,&c,&game) || !queued() || sound.playing[0])return false;
            mixer.render(samples.data(),1600);
            ++blocks;
        }
        // A current-track query between callback completion and producer
        // polling must report silence without consuming the pending event.
        Context poll=c;
        poll.r[0]=player;poll.r[1]=3;
        if(blocks!=570 || !sound.current(host,poll) || poll.r[0]!=~0u || !queued())return false;
        const U expected=0x01000014+day;
        float peak=0;
        for(U j=0;j<30;++j){
            if(!sound.updateStreams(host,&c,&game) || *ram.at(queue+32,1) ||
               sound.playing[3] || sound.playing[0]!=expected ||
               sound.streamStarts!=starts+1)return false;
            mixer.render(samples.data(),1600);
            for(float v:samples){
                if(!std::isfinite(v))return false;
                peak=std::max(peak,std::abs(v));
            }
        }
        if(peak<1e-6f)return false;
        printf("Dawn day=%u blocks=%u score=%x starts=1 peak=%g\n",day,blocks,expected,peak);
    }
    return true;
}
