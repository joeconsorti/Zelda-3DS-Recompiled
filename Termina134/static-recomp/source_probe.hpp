// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
// Destructive test on a disposable host instance, after the last submission.
// Drive the title's request wrapper and allocator, not just the offline decoder.
static bool probeSources(Boot& host,const phone::Executable& game,Context base){
    using namespace port;
    constexpr U manager=0x7cbe1c,mask=manager+0x1abc,center=manager+0x1b2c;
    constexpr U gates=0x7ce458+0x3c;
    auto& ram=host.ram;
    auto initial=host.imports;
    if(!host.sourcePolicies || !host.sound.infoBuffer || ram.get(mask))return false;
    auto call=[&](U pc,U obj,U id){
        Context c=base;
        c.remaining=250000;
        c.r[13]-=512;c.r[0]=obj;c.r[1]=id;c.r[2]=0;c.r[3]=0;c.r[14]=0xfffffff0;
        Status status=game.run(&c,pc);
        if(status==bad_target && c.missing_target==0xfffffff0 && c.r[13]==base.r[13]-512)return true;
        printf("Probe call failed id=%x at %x status=%u pc=%x lr=%x target=%x\n",
            id,pc,status,c.fault_pc,c.r[14],c.missing_target);
        return false;
    };
    auto tick=[&](float& peak,int frames){
        ++host.submitted;
        if(!host.updateSources() || host.missingCues)return false;
        std::array<float,512> data{};
        while(frames>0){
            int n=std::min(frames,256);
            data.fill(0);
            host.audio.mixer.render(data.data(),n);
            for(float s:data){
                if(!std::isfinite(s))return false;
                peak=std::max(peak,std::abs(s));
            }
            frames-=n;
        }
        return true;
    };
    // Check the real group gate first. Set only the seven documented
    // group bytes (180828) in this isolated instance for the positive cases.
    constexpr U spin=0x010001aa;
    auto* enabled=ram.at(gates,7);
    if(!enabled)return false;
    enabled[0]=1;
    if(!call(0x226008,0,spin) || ram.get(mask))return false;
    memset(enabled,0,7);
    // Stop the effect bus during isolated level measurements. Otherwise the
    // previous sample can echo into a muted cue and create a false pass.
    if(!host.audio.mixer.setDelay(0,0,0))return false;
    U requests=0,audible=0,repeats=0,held=0,filtered=0;
    U rests=0,muted=0,late=0,quiet=0,recovered=0;
    auto word=[&](Wide n){
        U v;
        if(n+4>host.sound.infoSize)throw std::runtime_error("Invalid sound directory");
        std::memcpy(&v,host.sound.sequence+host.sound.infoOffset+n,4);
        return v;
    };
    const Wide table=8+word(12);
    for(U k=0;k<host.cueCount();k++){
        U id=0x01000000+k;
        if(!call(0x226008,0,id))return false;
        U occupancy=ram.get(mask);
        if(!occupancy){++filtered;continue;}
        if(occupancy!=1 || host.soundSources[0].id!=id || host.soundSources[0].source!=center ||
           host.soundSources[0].group!=(host.policy(k).player&127)) {
            printf("Bad slot for %u mask=%x voice=%x owner=%x\n",k,occupancy,host.soundSources[0].id,host.soundSources[0].source);
            return false;
        }
        const U row=table+word(table+8+8*k);
        const U user=word(row+20+4*std::popcount(word(row+20)));
        if(host.soundSources[0].held!=bool(user>>31))return false;
        float peak=0;
        const U prior=host.sourceStarts;
        if(!tick(peak,2048) || host.sourceStarts!=prior+1)return false;
        ++requests;
        const auto* baseCue=host.resolveCue(id,0);
        if(!baseCue)return false;
        const U volume=word(table+word(table+8+8*k)+8)&255;
        const bool onset=peak>1e-6f;
        float refreshPeak=0;
        if(host.soundSources[0].held && host.audio.mixer.sourceActive(0,host.soundSources[0].ticket)){
            auto count=host.sourceRefreshes;
            if(!call(0x226008,0,id) || host.sourceRefreshes!=count+1 ||
               !tick(refreshPeak,256) || host.sourceStarts!=prior+1 || ram.get(mask)!=1)return false;
            ++held;
        }
        if(onset)++audible;
        else if(baseCue->restKind)++rests;
        else if(!volume)++muted;
        else if(!baseCue->notes.empty() && baseCue->notes.front().time>=2048)++late;
        else {
            ++quiet;
            // Run the ordinary held-source check first. Waiting 12 seconds
            // before it could let the source expire. Keep this cue isolated.
            float extended=std::max(peak,refreshPeak);
            std::array<float,512> samples{};
            for(U i=2048;i<48000*12 && extended<1e-6f;i+=256){
                samples.fill(0);
                host.audio.mixer.render(samples.data(),256);
                for(float sample:samples){
                    if(!std::isfinite(sample))return false;
                    extended=std::max(extended,std::abs(sample));
                }
            }
            if(extended>=1e-6f)++recovered;
            printf("Extended cue %u peak=%g\n",k,extended);
        }
        printf("SOURCE_RESULT %u,%u,%u,%u,%u,%u,%.8g\n",k,host.soundSources[0].group,
            host.soundSources[0].held,volume,baseCue->restKind,
            baseCue->notes.empty()?0:baseCue->notes.front().time,peak);
        if(!call(0x1e1078,manager,id) || ram.get(mask) || !tick(peak,32))return false;
    }
    // A short onset test can pass on the attack alone. Exercise the
    // actual refresh wrapper through a sustained section and then stop
    // refreshing. Both voices must retire without an explicit stop.
    for(U k:{836u,1097u}){
        const U before=host.sourceStarts;
        float latePeak=0,initial=0;
        for(U i=0;i<90;++i){
            if(!call(0x226008,0,0x01000000u+k) || !tick(i<30?initial:latePeak,1600) ||
               host.sourceStarts!=before+1 || ram.get(mask)!=1)return false;
        }
        printf("Sustained %u first second=%g next two=%g\n",k,initial,latePeak);
        if(latePeak<=1e-6f || !tick(initial,1600) || ram.get(mask))return false;
    }
    // Repeated commands arrive with no intervening StopSoundId. The
    // compiled allocator should assign distinct slots. The mixer is
    // allowed to steal voices based on its player limit.
    const auto before=host.sourceStarts;
    for(int n=0;n<8;n++){
        float peak=0;
        if(!call(0x226008,0,spin) || !tick(peak,2048) || peak<1e-6f ||
           host.sourceStarts!=before+n+1)return false;
        ++repeats;
    }
    float peak=0;
    if(!call(0x1e1078,manager,spin) || !tick(peak,32) || ram.get(mask))return false;
    // An unrepeated held sound also has to release without an explicit stop.
    if(!call(0x226008,0,0x010003cc) || !tick(peak,256) || !ram.get(mask) ||
       !tick(peak,256) || ram.get(mask))return false;
    // Ensure every generation of an occupied slot is retired, including
    // one-shots that have ended before the next game tick.
    if(!call(0x226008,0,spin) || !tick(peak,256))return false;
    for(int i=0;i<90 && ram.get(mask);++i)if(!tick(peak,1600))return false;
    if(ram.get(mask))return false;
    for(auto [address,count]:host.imports)if(count>initial[address])
        printf("SOURCE_PROBE %x %u\n",address,count-initial[address]);
    printf("Extended onsets %u out of %u other quiet cases\n",recovered,quiet);
    printf("No early samples by base record: %u rests %u volume zero %u scheduled later %u other\n",rests,muted,late,quiet);
    printf("Source sweep %u requested %u starts %u early audio %u held refreshes %u filtered %u spin restarts %u missing\n",
        host.cueCount(),requests,audible,held,filtered,repeats,host.missingCues);
    return requests==host.cueCount() && !filtered && held==369 && audible==2389 && recovered==quiet && !host.missingCues;
}
