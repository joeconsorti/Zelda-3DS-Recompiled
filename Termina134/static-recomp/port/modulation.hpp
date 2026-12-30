// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>

namespace saria::port {
// Immutable after the first prepared cue is installed. Playback retains
// the session's tables, never a pointer into an evictable cue record.
struct ModulationBank {
    float cycle[128]{},semitones[12]{},fraction[256]{},volume[965]{};
    bool open(const unsigned char* data,uint64_t bytes){
        if(!data || bytes!=sizeof(*this)+8 || std::memcmp(data,"SARMOD01",8))return false;
        ModulationBank table;
        std::memcpy(&table,data+8,sizeof(table));
        for(float x:table.cycle)if(!(x>=-1 && x<=1))return false;
        for(float x:table.semitones)if(!(x>=1 && x<=2))return false;
        for(float x:table.fraction)if(!(x>=1 && x<=1.06f))return false;
        for(float x:table.volume)if(!(x>=0 && x<=2))return false;
        if(table.semitones[0]!=1 || table.fraction[0]!=1 || table.volume[904]!=1)return false;
        *this=table;
        return true;
    }
    bool loaded()const{return semitones[0]!=0;}
    // Pitch is truncated to 1/256 semitone. Negative bends index the
    // preceding octave, with the fractional component always positive.
    float pitch(float semis)const{
        int units=int(std::clamp(semis,-24.f,24.f)*256);
        float octave=1;
        while(units<0){units+=3072;octave*=.5f;}
        while(units>=3072){units-=3072;octave*=2;}
        return octave*semitones[units>>8]*fraction[units&255];
    }
    float tremolo(float amount)const{
        return volume[904+int(std::clamp(amount*6.f,-90.4f,6.f)*10.f)];
    }
};
static_assert(sizeof(ModulationBank)==4*(128+12+256+965));

struct ModulationClock {
    float phase{};
    uint32_t frames{};
    // US 0x47fb90 advances the phase by five milliseconds per sound
    // update. A change of depth or speed never retriggers the waveform.
    float next(const ModulationBank& bank,float hz,float depth,float range){
        const float result=depth*bank.cycle[uint32_t(phase*128.f)&127]*range;
        if(++frames==240){
            frames=0;
            phase+=hz*(5.f*.001f);
            if(phase>=1)phase-=1;
        }
        return result;
    }
};
}
