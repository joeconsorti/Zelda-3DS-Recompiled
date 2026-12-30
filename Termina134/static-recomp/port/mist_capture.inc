// SPDX-License-Identifier: GPL-2.0-or-later
    MistTrail trail;
    U lastSunClock=~0u;
    float lastSunFocus[3]{};
    GroundMist captureMist(Platform& app){
        auto& f=app.frame;
        if(f.title)lastSunClock=~0u;
        // Preserve the last gameplay light while the pause scene is frozen.
        if(f.menu && lastSunClock!=~0u){
            f.sunClock=lastSunClock;
            std::memcpy(f.sunFocus,lastSunFocus,sizeof f.sunFocus);
        }
        // The opening uses a title overlay over a live play camera. Validate
        // its actor and collision context below, just as in free play.
        const auto& ram=app.ram;
        const U ctx=ram.get(0x72f5c0);
        if(ctx<0x100000 || ctx>=0x40000000)return trail.reset();
        const U play=ram.get(ctx+0x16c);
        if(play<0x08000000 || play>=0x40000000 || ram.get(play+0x4a8)!=play)return trail.reset();
        const U actor=ram.get(play+0x20dc);
        if(actor<0x08000000 || actor>=0x40000000 || ram.get(play+0x4ac)!=actor ||
           (ram.get(actor)&0xffffff)!=0x020000)return trail.reset();
        // Snapshot on the game thread even with ground mist switched off.
        const auto pos=ram.at(actor+0x24,12);
        if(pos){
            std::memcpy(f.sunFocus,pos,sizeof f.sunFocus);
            const auto& p=f.sunFocus;
            if(std::isfinite(p[0]+p[1]+p[2])){
                lastSunClock=f.sunClock=ram.get(0x7751d8+0x20)&65535;
                std::memcpy(lastSunFocus,p,sizeof lastSunFocus);
            }
        }
        if(!mistEnabled)return trail.reset();
        if(ram.get(actor+0x11db4)&0x400)return trail.reset(); // Underwater
        auto feet=trail.step(actor,ram.at(actor+0x24,12),app.displayTicks);
        feet.grounded=(ram.get(actor+0x94)&1)!=0;
        // Read the game-thread weather envelopes before mixer playback.
        bool wet=app.nature[14].enabled,wind=app.nature[0].enabled;
        for(const auto& sound:app.soundSources){
            wet|=sound.id==0x01000330 || sound.id==0x01000a38;
            wind|=sound.id==0x01000378;
        }
        feet.environment(ram.get(play+0x148)&65535,ram.get(0x7751d8+0x20)&65535,wet,wind);
        if(!feet.water.capture(ram,play))return trail.reset();
        feet.captureAttack(ram);
        return feet;
    }
