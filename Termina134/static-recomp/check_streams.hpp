// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
// Test after the requested run. Never enqueue synthetic events into the
// live mixer or use the game's own transport table for destructive checks.
static bool checkStreams(Boot& boot){
    using namespace saria;
    U tracks=0;
    auto mixer=std::make_unique<port::Mixer>();
    for(U index=0;index<boot.sound.scores.size();++index){
        if(!boot.sound.prepareScore(boot,index))return false;
        const auto& seq=boot.sound.scores[index].music;
        tracks+=seq.notes.size();
        const U slot=index%5;
        if(!mixer->start(port::Mixer::musicBase+4*slot,seq))return false;
        const U ticket=mixer->issued();
        std::array<float,3200> pcm{};
        mixer->render(pcm.data(),1600);
        for(float sample:pcm)if(!std::isfinite(sample))return false;
        if(!mixer->musicActive(slot,ticket) && seq.notes.front().clip.frames>1600)return false;
        if(!mixer->musicControl(slot,true,false,0))return false;
        mixer->render(pcm.data(),1600);
        if(mixer->musicActive(slot,ticket))return false;
    }
    printf("Mixer verified %zu stream IDs, %u instrument tracks across five slots\n",boot.sound.scores.size(),tracks);
    if(tracks!=146)return false;
    auto test=std::make_unique<port::Platform>();
    auto controls=std::make_unique<JokerAudio>();
    constexpr U id=0x01000018, row=JokerAudio::streamPlayer+0x4fc;
    auto& ram=test->ram;
    auto& output=test->audio.mixer;
    if(!ram.at(row,48))return false;
    auto tick=[&](float& peak){
        if(!controls->updateStreams(*test))return false;
        std::array<float,3200> pcm{};
        output.render(pcm.data(),1600);
        peak=0;
        for(float sample:pcm){
            if(!std::isfinite(sample))return false;
            peak=std::max(peak,std::abs(sample));
        }
        return true;
    };
    if(!output.start(port::Mixer::musicBase,boot.sound.scores[24].music))return false;
    controls->playing[0]=id;controls->tickets[0]=output.issued();
    ram.put(row+8,id);
    auto ramp=[&](U state,U next,float gain,float delta){
        ram.put(row,state);ram.put(row+4,next);
        ram.put(row+12,std::bit_cast<U>(delta));ram.put(row+16,std::bit_cast<U>(gain));
        ram.put(row+28,4);
    };
    float peak=0;
    ramp(1,2,0,.25f);
    for(U n=1;n<=4;++n)if(!tick(peak) || controls->gains[0]!=n*.25f ||
         ram.get(row+28)!=4-n)return false;
    if(ram.get(row)!=2 || peak==0)return false;
    ramp(3,4,1,-.25f);
    for(U n=0;n<4;++n)if(!tick(peak))return false;
    if(!controls->paused[0] || !tick(peak) || peak!=0)return false;
    ramp(1,2,0,.25f);
    for(U n=0;n<4;++n)if(!tick(peak))return false;
    if(controls->paused[0] || peak==0)return false;
    ramp(3,0,1,-.25f);
    for(U n=0;n<4;++n)if(!tick(peak))return false;
    if(controls->playing[0] || ram.get(row+8)!=~0u || peak!=0)return false;
    // A finite clip must retire the slot even without a game stop command.
    auto note=boot.sound.scores[24].music.notes.front();
    note.clip.loop=false;note.clip.frames=64;
    port::Sequence shortScore;shortScore.notes.push_back(note);
    if(!output.start(port::Mixer::musicBase,shortScore))return false;
    controls->playing[0]=id;controls->tickets[0]=output.issued();
    ram.put(row,2);ram.put(row+8,id);ram.put(row+16,std::bit_cast<U>(1.f));
    if(!tick(peak) || !tick(peak) || controls->playing[0] || ram.get(row+8)!=~0u)return false;
    puts("Music fade, pause, resume, stop and natural end verified");
    return true;
}
