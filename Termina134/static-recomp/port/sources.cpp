// SPDX-License-Identifier: GPL-2.0-or-later
#include "platform.hpp"
#include "spatial.hpp"
#include <cmath>

namespace saria::port {
// US Rev 1 builds a world-to-listener matrix at player+0x458. The
// camera can move between sound ticks. Snapshot all three rows together
// and leave position and displacement available to linked game code.
// MM 13b6fc constructs 24 sources, 120c18 walks the occupancy mask,
// 1c0390 stores the owner, and 124914 updates the listener from the matrix.
namespace {
struct SourceLayout {
    U table,stride,mask,center,owner,limit,listener;
    U at(U slot)const{return table+slot*stride;}
};
SourceLayout layout(const Platform& p){
    constexpr U mm=0x7cbe1c;
    if(p.jokerSound)return {mm+0x2ec,0xfc,mm+0x1abc,mm+0x1b2c,0xc4,24,mm+0x3c};
    return {Platform::sourceTable,Platform::sourceStride,Platform::sourceMask,
            Platform::centeredSource,0x84,32,0x5b1244};
}
}
void Platform::setListener(U matrix,bool initial){
    const U listener=layout(*this).listener;
    auto put=[&](U where,float value){ram.put(where,std::bit_cast<U>(value));};
    if(initial){
        for(U i=0;i<12;++i)put(matrix+4*i,i%5==0?1.f:0.f);
        for(U field:{0x48,0x4c,0x50})put(listener+field,5.f);
        *ram.at(listener+0x60,1)=1;
    }
    auto* first=ram.at(listener+0x60,1);
    float m[12];
    std::memcpy(m,ram.at(matrix,sizeof(m)),sizeof(m));
    std::memcpy(ram.at(listener,sizeof(m)),m,sizeof(m));
    for(U axis=0;axis<3;++axis){
        const U field=listener+0x30+4*axis;
        const float last=std::bit_cast<float>(ram.get(field));
        const float position=-(m[axis]*m[3]+m[4+axis]*m[7]+m[8+axis]*m[11]);
        put(field,position);
        put(field+12,*first?0.f:position-last);
    }
    *first=0;
}

bool Platform::releaseSource(U slot,bool stop){
    const auto map=layout(*this);
    if(slot>=map.limit)return false;
    auto& s=soundSources[slot];
    if(!s.id)return true;
    if(stop && !audio.mixer.stopOwner(Mixer::sourceBase+slot))return false;
#ifdef __ANDROID__
    if(jokerSound)flight.event(submitted,s.pending?10:stop?9:8,s.id,slot,U(s.volume*1000.f),s.source);
#endif
    U record=map.at(slot);
    // A scene change can release and reassign a record before we observe
    // completion. Never clear the replacement's source or occupancy bit.
    if(ram.get(record+map.owner)==s.source){
        ram.put(record+map.owner,0);
        ram.put(map.mask,ram.get(map.mask)&~(1u<<slot));
    }
    s={};
    ++sourceReleases;
    return true;
}
bool Platform::soundRequest(Context& c){
    auto* r=c.r;
    reason="native sound source";
    const auto map=layout(*this);
    if(c.svc==StartSound || c.svc==RefreshSound){
        const U offset=r[0]-map.table;
        if(offset%map.stride || offset/map.stride>=map.limit)return false;
        const U slot=offset/map.stride;
        auto& s=soundSources[slot];
        const U source=ram.get(r[0]+map.owner);
        if(!source || r[1]>>24!=1)return false;
        const bool held=c.svc==RefreshSound;
#ifdef __ANDROID__
        if(!held)flight.requested(submitted,r[1],FairyStarts::index(r[1])>=0);
        flight.event(submitted,held?2:1,r[1],slot,jokerSound?ram.get(r[0]+0xe0):0,source);
#endif
        // MM 1fdf78 saves the archive options on the newly reserved record.
        // 1fe4a4 -> 1c07e4 tests bit 30 against the live SDK handle's ID
        // and source. Native playback has no SDK handle at record+0xc0.
        // Apply that rule here, before stopping a voice or queuing another.
        // A pending start counts too, including before the first callback.
        if(jokerSound && !held && (ram.get(r[0]+0xe0)&0x40000000u)){
            const U occupied=ram.get(map.mask);
            for(U i=0;i<map.limit;++i){
                const auto& active=soundSources[i];
                if(active.id!=r[1] || active.source!=source || !(occupied&(1u<<i)) ||
                   ram.get(map.at(i)+map.owner)!=source ||
                   (!active.pending && !audio.mixer.sourceActive(i,active.ticket)))continue;
                if(i!=slot){
                    // Give back only the unused reservation. A previous
                    // occupant may have been detached since the last tick.
                    if(s.id && !releaseSource(slot,true))return false;
                    ram.put(r[0]+map.owner,0);
                    ram.put(map.mask,occupied&~(1u<<slot));
                }
#ifdef __ANDROID__
                flight.event(submitted,3,r[1],slot,i,source);
#endif
                ++suppressedSourceStarts;
                r[0]=0;
                return true;
            }
        }
        const bool sameFairy=jokerSound && FairyStarts::index(r[1])>=0 && submitted-s.last<=1;
        if(((held && s.held) || sameFairy) && s.source==source && s.id==r[1] &&
           (s.pending || audio.mixer.sourceActive(slot,s.ticket))){
            // A repeated fly-out start must not stop its own playing voice.
            if(sameFairy && !s.pending)fairyStarts.repeated(s.id,submitted);
            s.held=held;
            s.last=submitted;
            ++sourceRefreshes;
        }else{
            if(s.id && !audio.mixer.stopOwner(Mixer::sourceBase+slot))return false;
#ifdef __ANDROID__
            if(jokerSound && s.id)flight.event(submitted,11,s.id,slot,r[1]&0xffffff,s.source);
#endif
            // The original request routine finishes writing the live pitch
            // and gain references after returning from this start call.
            const U index=r[1]&0xffffff;
            if(!sourcePolicies){
                Wide bytes{};
                const auto* policies=saria_asset(&assets,"@audio/sources",&bytes);
                if(!policies || bytes!=cueCount()*sizeof(SourcePolicy))return false;
                sourcePolicies=policies;
            }
            if(index>=cueCount())return false;
            const U group=policy(index).player&127;
            if(group>=10)return false;
            if(!jokerSound)*ram.at(r[0]+0x83,1)=static_cast<unsigned char>(group);
            s={r[1],source,group,submitted,0,held,true};
            if(jokerSound && s.id==0x010007eau)s.exitEntrance=ram.get(0x7751d8+0x3518)&65535;
        }
        if(jokerSound){
            ram.put(r[0]+0xdc,r[1]);
            *ram.at(r[0]+0xe4,1)=held;
        }
        r[0]=0;
        return true;
    }
    const U id=(c.svc==FindSoundSource || c.svc==SetSourceVariable)?r[1]:r[0];
    if(!jokerSound && id==ocarinaCue && (c.svc==SoundIdPlaying || c.svc==StopSoundId)){
        r[0]=instrument.held;
        if(c.svc==StopSoundId){
            if(instrument.held && !audio.mixer.stopOwner(instrumentOwner))return false;
            instrument.held=instrument.pending=false;
            r[0]=0;
        }
        return true;
    }
    const U source=r[0]?r[0]:map.center;
    r[0]=0;
    for(U i=0;i<map.limit;++i){
        auto& s=soundSources[i];
        if(!s.id || s.id!=id)continue;
        if(c.svc==StopSoundId){
            if(!releaseSource(i,true))return false;
            continue;
        }
        if(!s.pending && !audio.mixer.sourceActive(i,s.ticket))continue;
        const U record=map.at(i);
        if(ram.get(record+map.owner)!=s.source)continue;
        if(c.svc==SoundIdPlaying){r[0]=1;break;}
        if(s.source!=source)continue;
        if(c.svc==SetSourceVariable){
            if(id==timerCue && r[2]==6){
                const U urgency=std::min(r[3],2u);
                if(s.variation!=urgency){s.variation=urgency;s.pending=true;}
                r[0]=1;
            }
        }else r[0]=record;
        break;
    }
    return true;
}
bool Platform::updateSources(){
    const auto map=layout(*this);
    const U listener=map.listener;
    if(jokerSound)setListener(0x7cbe1c+0x1a8c,false);
    auto value=[&](U address,float fallback){
        if(!ram.at(address,4))return fallback;
        const float f=std::bit_cast<float>(ram.get(address));
        return std::isfinite(f)?f:fallback;
    };
    // US Rev 1 source updates at 0x4647f0 share this generator across
    // active slots. Only advance it for enabled pitch controls.
    constexpr U controls=0x54abb4,randomState=0x54abd0;
    auto random=[&]{
        const U previous=ram.get(randomState);
        const U next=previous*0x19660du+(previous>>1);
        ram.put(randomState,next);
        return next;
    };
    for(U i=0;i<map.limit;++i){
        auto& s=soundSources[i];
        if(!s.id)continue;
        const U record=map.at(i);
        if(ram.get(record+map.owner)!=s.source || !(ram.get(map.mask)&(1u<<i)) ||
           (s.held && submitted-s.last>1) ||
           (jokerSound && s.id==0x010007eau && s.exitExpired(submitted,ram.get(0x7751d8+0x3518)&65535))){
            if(!releaseSource(i,true))return false;
            continue;
        }
        const U owner=Mixer::sourceBase+i;
        if(!s.pending && !audio.mixer.sourceActive(i,s.ticket)){
            releaseSource(i,false);
            continue;
        }
        if(auto* position=ram.at(s.source,12)){
            // Mirror the source position and per-tick displacement read by
            // game code. The first observation only initializes the origin.
            auto* initial=ram.at(record+0x80,1);
            if(!*initial)for(U axis=0;axis<12;axis+=4){
                float difference=value(s.source+axis,0)-value(record+0x68+axis,0);
                ram.put(record+0x74+axis,std::bit_cast<U>(difference));
            }
            std::memmove(ram.at(record+0x68,12),position,12);
            *initial=0;
        }
        float pitch,volume,echo=0;
        bool lowPass=false;
        if(jokerSound){
            // 1c02e4 and 1b3418 use scalars where OOT stores references.
            pitch=std::clamp(value(record+0xcc,1)*value(record+0xd0,1),.125f,8.f);
            volume=std::clamp(value(record+0xd8,1),0.f,4.f);
        }else{
            float base=value(record+0x94,1);
            if(*ram.at(record+0x98,1))base-=float(random()&15)/192.f;
            base*=value(ram.get(record+0x88),1);
            const bool alternate=s.group==1 && sourcePolicies && (policy(s.id&0xffffff).player&128);
            const bool first=s.group==0 || (s.group==1 && !alternate) || s.group==6;
            const bool second=alternate || s.group==2 || s.group==3;
            if((first && *ram.at(controls,1)) || (second && *ram.at(controls+1,1)))
                base+=float(random()&65535)*(.1f/32767.f)-.1f;
            // 0x4647f0 applies -0.5 to the first group for either switch
            // and to the second group for the global switch alone.
            lowPass=(first && *ram.at(controls+2,1)) ||
                               ((first || second) && *ram.at(controls+3,1));
            pitch=std::clamp(base,.125f,8.f);
            if(s.group!=4){
                const auto* amount=ram.at(ram.get(record+0x90),1);
                const U sum=ram.get(controls+12)+ram.get(controls+16)+
                            (amount?U(std::bit_cast<int8_t>(*amount)):0u);
                echo=std::clamp(float(std::bit_cast<int32_t>(sum))*(1.35f/127.f),-1.f,1.f);
            }
            volume=std::clamp(value(ram.get(record+0x8c),1),0.f,4.f);
        }
        float pan=0;
        U penalty=0;
        if(s.source!=map.center && ram.at(s.source,12)){
            const auto params=policy(s.id&0xffffff);
            const float x=value(s.source,0),y=value(s.source+4,0),z=value(s.source+8,0);
            if(!(params.decay>=0 && params.decay<=1) || (params.curve!=1 && params.curve!=2))return false;
            if(params.flags&3){
                // Volume and priority are independent switches on the same
                // attenuation curve. The game writes radius and unit by scene.
                const float gain=distanceGain(x-value(listener+0x30,0),y-value(listener+0x34,0),
                                              z-value(listener+0x38,0),value(listener+0x4c,5),
                                              value(listener+0x50,5),params.decay,params.curve);
                if(params.flags&1)volume*=gain;
                if(params.flags&2)penalty=U(32.f*(1.f-gain));
            }
            if(params.flags&4){
                auto row=[&](U offset){
                    const U base=listener+offset;
                    return value(base,0)*x+value(base+4,0)*y+value(base+8,0)*z+value(base+12,0);
                };
                pan=stereoPan(row(0),row(16),row(32),value(listener+0x48,5));
            }
        }
        if(s.pending){
            if(jokerSound && fairyStarts.repeated(s.id,submitted)){
#ifdef __ANDROID__
                flight.event(submitted,4,s.id,i,0,s.source);
#endif
                ++mergedFairyStarts;
                releaseSource(i,false);
                continue;
            }
            const int preset=!jokerSound && s.id==timerCue?int(s.variation):-1;
#ifdef TERMINA_BOOT
            if(jokerSound)printf("Mixer start %u slot=%u group=%u rate=%g gain=%g\n",s.id&0xffffff,i,s.group,pitch,volume);
#endif
#ifdef __ANDROID__
            const auto cueStart=diag::now();
#endif
            if(!playCue(s.id,owner,preset,pitch,volume,pan,echo,0,penalty,lowPass)){
#ifdef __ANDROID__
                flight.event(submitted,6,s.id,i,diag::now()-cueStart,s.source);
#endif
#ifndef __ANDROID__
                if(missingCues<16)std::fprintf(stderr,"Unavailable effect %08x at frame %u\n",s.id,submitted);
#endif
                ++missingCues;
                releaseSource(i,false);
                continue;
            }
#ifdef __ANDROID__
            flight.event(submitted,5,s.id,i,diag::now()-cueStart,s.source);
            if(jokerSound)flight.event(submitted,7,s.id,i,U(volume*1000.f),s.source);
#endif
            s.pending=false;
            s.ticket=audio.mixer.issued();
            ++played;++sourceStarts;
        }else if(pitch!=s.pitch || volume!=s.volume || pan!=s.pan || echo!=s.echo ||
                 penalty!=s.penalty || lowPass!=s.lowPass){
            if(!audio.mixer.sourceLevels(owner,pitch,volume,pan,0,echo,penalty,lowPass))return false;
        }
        s.pitch=pitch;s.volume=volume;s.pan=pan;s.echo=echo;s.penalty=penalty;s.lowPass=lowPass;
    }
    return true;
}

bool Platform::instrumentRequest(Context& c){
    auto* r=c.r;
    reason="ocarina controller";
    if(r[0]!=instrumentOwner)return false;
    switch(c.svc){
    case BeginInstrument:
        if(!ram.at(r[1],4) || !ram.at(r[2],4))return false;
        ram.put(instrumentOwner+4,r[1]);
        ram.put(instrumentOwner+8,r[2]);
        instrument.held=instrument.pending=true;
        break;
    case SetInstrument:{
        // A live button press sets the program before the note starts.
        // Song playback supplies it after start, within the same frame.
        const U program=r[1]<6?r[1]:0;
        if(instrument.program!=program && instrument.held)instrument.pending=true;
        instrument.program=program;
        ram.put(instrumentOwner+12,std::bit_cast<U>(r[1]?1.f:1.4f));
        break;
    }
    case SetNote:instrument.note=r[1]&63;break;
    case SetVibrato:instrument.depth=std::min(r[1],127u);break;
    default:return false;
    }
    r[0]=0;
    return true;
}
bool Platform::updateInstrument(){
    auto& o=instrument;
    if(!o.held)return true;
    const float bend=std::bit_cast<float>(ram.get(ram.get(instrumentOwner+4)));
    const float gain=std::bit_cast<float>(ram.get(ram.get(instrumentOwner+8)))*
                     std::bit_cast<float>(ram.get(instrumentOwner+12));
    return updateInstrument(instrumentOwner,ocarinaCue,bend,gain);
}
bool Platform::updateInstrument(U owner,U cue,float bend,float gain){
    auto& o=instrument;
    if(!o.held)return true;
    if(o.note>=64)return false;
    if(!std::isfinite(bend) || !std::isfinite(gain))return false;
    if(!ratios){
        Wide size{};
        auto* data=saria_asset(&assets,"@audio/ocarina",&size);
        if(!data || size!=64*sizeof(float))return false;
        ratios=data;
    }
    float base;
    std::memcpy(&base,ratios+o.note*sizeof(float),sizeof(base));
    const float pitch=base*std::clamp(bend,.5f,2.f);
    const float volume=std::clamp(gain,0.f,4.f);
    // Variable 6 drives the same CA control as a written note.
    const float depth=float(o.depth)/128.f;
    if(o.pending){
        auto* notes=resolveCue(cue,o.program);
        if(!notes || !audio.mixer.start(owner,*notes,pitch,volume,0,0,depth)){
            ++missingCues;
            o.held=o.pending=false;
            return audio.mixer.stopOwner(owner);
        }
        ++played;
        o.pending=false;
    }else if(pitch!=o.pitch || volume!=o.gain || depth!=o.modulation){
        if(!audio.mixer.sourceLevels(owner,pitch,volume,0,depth))return false;
    }
    o.pitch=pitch;o.gain=volume;o.modulation=depth;
    return true;
}
}
