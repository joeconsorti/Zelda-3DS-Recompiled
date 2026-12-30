// SPDX-License-Identifier: GPL-2.0-or-later
    MistTrail trail;
    U lastSunClock=~0u;
    float lastSunFocus[3]{};
    Wide previousTick{},effectTicks{};
    GroundMist pausedMist{};
    GroundMist captureMist(Platform& app){
        auto& f=app.frame;
        if(f.title)lastSunClock=~0u;
        // Preserve the last gameplay light while the pause scene is frozen.
        if(f.menu && lastSunClock!=~0u){
            f.sunClock=lastSunClock;
            std::memcpy(f.sunFocus,lastSunFocus,sizeof f.sunFocus);
        }
        const Wide now=app.displayTicks;
        const bool paused=app.frame.menu && (app.frame.menuId&255)==U(OOT3D::AndroidPointer::Menu::Pause);
        if(!paused && now>previousTick)effectTicks+=now-previousTick;
        previousTick=now;
        if(paused && mistEnabled)return pausedMist;
        pausedMist={};
        // The opening uses a title overlay over a live play camera. Validate
        // its actor and collision context below, just as in free play.
        const auto& ram=app.ram;
        const U play=ram.get(0x5043e0);
        if(!play || play>=0x40000000 || ram.get(play+0x438)!=play)return trail.reset();
        const U actor=ram.get(play+0x20ac);
        if(!actor || actor>=0x40000000 || ram.get(play+0x43c)!=actor)return trail.reset();
        // Snapshot on the game thread even with ground mist switched off.
        const auto pos=ram.at(actor+0x28,12);
        if(pos){
            std::memcpy(f.sunFocus,pos,sizeof f.sunFocus);
            const auto& p=f.sunFocus;
            if(std::isfinite(p[0]+p[1]+p[2])){
                lastSunClock=f.sunClock=ram.get(0x587958+0xc)&65535;
                std::memcpy(lastSunFocus,p,sizeof lastSunFocus);
            }
        }
        if(!mistEnabled)return trail.reset();
        if(ram.get(actor+0x1714)&0x400)return trail.reset(); // Underwater
        auto feet=trail.step(actor,ram.at(actor+0x28,12),effectTicks);
        feet.grounded=(ram.get(actor+0x90)&1)!=0;
        // Read the game-thread weather envelopes before mixer playback.
        bool wet=app.nature[14].enabled,wind=app.nature[0].enabled;
        feet.environment(ram.get(play+0x104)&65535,ram.get(0x587958+0xc)&65535,wet,wind);
        if(!feet.water.capture(ram,play))return trail.reset();
        feet.captureAttack(ram);
        return pausedMist=feet;
    }
