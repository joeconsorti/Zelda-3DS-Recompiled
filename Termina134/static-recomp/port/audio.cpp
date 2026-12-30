// SPDX-License-Identifier: GPL-2.0-or-later
#include "platform.hpp"
#include <cmath>
namespace saria::port {
bool EnvelopeBank::open(const unsigned char* data,uint64_t size){
    if(loaded() || !data || size<8)return false;
    const bool spatial=!std::memcmp(data,"SARENV02",8);
    const size_t prefix=8+(spatial?sizeof(stereo):0);
    const size_t header=prefix+sizeof(curves);
    if(size<=header || size>header+128ull*16384*4 ||
       (size-header)%4 || (!spatial && std::memcmp(data,"SARENV01",8)))return false;
    if(spatial){
        std::memcpy(stereo.data(),data+8,sizeof(stereo));
        if(stereo.front()!=1 || stereo.back()!=0)return false;
        for(size_t i=1;i<stereo.size();++i)
            if(!(stereo[i]>=0 && stereo[i]<=stereo[i-1]))return false;
    }
    const size_t count=(size-header)/4;
    std::memcpy(curves.data(),data+prefix,sizeof(curves));
    for(const auto& c:curves)
        if(!c.count || c.count>16384 || uint64_t(c.first)+c.count>count ||
           c.hold>4096*48 || !(c.sustain>=0 && c.sustain<=1 && c.fall>=0 && c.fall<=1))
            return false;
    std::vector<float> values(count);
    std::memcpy(values.data(),data+header,count*4);
    for(float gain:values)if(!(gain>=0 && gain<=1))return false;
    hasStereo=spatial;
    points.swap(values);
    return true;
}
bool EnvelopeBank::select(const unsigned char* controls,Envelope& result)const{
    if(!loaded())return false;
    for(int i=0;i<5;++i)if(controls[i]>=128)return false;
    const auto& a=curves[controls[0]];
    result={points.data()+a.first,a.count,curves[controls[3]].hold,curves[controls[1]].fall,
            curves[controls[2]].sustain,curves[controls[4]].fall};
    return true;
}
bool Mixer::enqueue(const Voice& v) {
    const auto seq=head.load(std::memory_order_relaxed);
    if(seq-tail.load(std::memory_order_acquire)>=queue.size())return false;
    queue[seq%queue.size()]=v;
    head.store(seq+1,std::memory_order_release);
    return true;
}
bool Mixer::play(uint32_t id,Clip clip,float gain,float pan,float pitch) {
    if(!id || !clip.pcm || !clip.frames || clip.frames>0x10000000 ||
       (clip.channels!=1 && clip.channels!=2) || clip.rate<1000 || clip.rate>192000 ||
       (clip.loop && clip.loopStart>=clip.frames) || !(gain>=0 && gain<=8) ||
       !(pan>=-1 && pan<=1) || !(pitch>=0.0625f && pitch<=16))return false;
    uint64_t step=uint64_t(double(clip.rate)*pitch*(1ull<<32)/rate);
    return enqueue({clip,0,step,id,gain*std::min(1.f,1-pan),gain*std::min(1.f,1+pan)});
}
static bool unpack(Clip& clip,const unsigned char* data,uint64_t size){
    if(!data || size<32 || uintptr_t(data)%2 || std::memcmp(data,"SARPCM01",8))return false;
    uint32_t header[6];
    std::memcpy(header,data+8,sizeof(header));
    if((header[2]!=1 && header[2]!=2) || header[4]>1 || header[5] ||
       size!=32+2ull*header[0]*header[2])return false;
    clip={reinterpret_cast<const int16_t*>(data+32),header[0],header[1],header[2],header[3],bool(header[4])};
    return clip.frames && clip.rate>=1000 && clip.rate<=192000 && (!clip.loop || clip.loopStart<clip.frames);
}
bool Mixer::readPcm(Clip& clip,const unsigned char* data,uint64_t bytes){
    return unpack(clip,data,bytes);
}
bool Mixer::playPacked(uint32_t id,const unsigned char* data,uint64_t size,
                       float gain,float pan,float pitch) {
    Clip clip;
    return unpack(clip,data,size) && play(id,clip,gain,pan,pitch);
}
U Platform::selector(U id){
    const U index=id&0xffffff;
    if(id>>24!=1 || index>=cueCount())return 0;
    if(!selectors){
        Wide size{};
        auto* table=saria_asset(&assets,"@audio/selectors",&size);
        if(!table || size!=cueCount())return 0;
        selectors=table;
    }
    return selectors[index];
}
bool Platform::playCue(U id,U owner,int preset,float rate,float volume,float pan,float echo,U fade,U penalty,bool lowPass){
    if(id>>24!=1 || !owner)return false;
    if(!jokerSound && id==fieldMusic)return playField(owner,preset==1,fade);
    if(id==birdId() && preset<0)preset=0;
    const U policy=selector(id),kind=policy>>4,count=policy&15;
    const U random=U(slots^(slots>>19));
    U variation=preset<0?random&3u:U(preset);
    if(preset<0 && (kind==1 || kind>=4))variation=0;
    if(preset<0 && (kind==2 || kind==3)){
        if(count<2)return false;
        // Store index plus one so zero can represent the first request.
        const U prior=lastVoice[id&0xffffff];
        variation=kind==2?prior%count:random%count;
        if(variation+1==prior)variation=(variation+1)%count;
    }
    auto* music=resolveCue(id,variation);
    if(!music && variation && preset<0 && !policy)music=resolveCue(id,0);
    if(!music || !audio.mixer.start(owner,*music,rate,volume,0,pan,0,echo,0,fade,penalty,lowPass,id))return false;
    if(kind==2 || kind==3)lastVoice[id&0xffffff]=variation+1;
    return true;
}
const Sequence* Platform::resolveCue(U id,U variation){
    const bool bird=id==birdId();
    if(id>>24!=1 || (id&0xffffff)>=cueCount() || variation>(bird?71u:15u))return nullptr;
    const U key=id|(variation<<(bird?16:28));
    auto it=cues.find(key);
    if(it==cues.end()){
        char path[64];
        Wide bytes{};
        if(variation)std::snprintf(path,sizeof(path),"@cue/%04x/%u",id&0xffffff,variation);
        else std::snprintf(path,sizeof(path),"@cue/%04x",id&0xffffff);
        const auto* data=saria_asset(&assets,path,&bytes);
        if(!data || bytes<24)return nullptr;
        const bool rankedRest=!std::memcmp(data,"SARREST2",8);
        if(!bird && bytes==24 && (rankedRest || !std::memcmp(data,"SARREST1",8))){
            U info[4];
            std::memcpy(info,data+8,16);
            Sequence rest;
            if(!rest.policy(info[0],rankedRest) || info[2]<1 || info[2]>4 || info[3])return nullptr;
            rest.restFrames=info[1];rest.restKind=info[2];
            return &cues.emplace(key,std::move(rest)).first->second;
        }
        const bool clocked=!std::memcmp(data,bird?"SARBIR10":"SARCUE13",8);
        const bool timed=!bird && (clocked || !std::memcmp(data,"SARCUE12",8));
        const bool tied=clocked || timed || !std::memcmp(data,bird?"SARBIR09":"SARCUE11",8);
        const bool squaredGain=tied || !std::memcmp(data,bird?"SARBIR08":"SARCUE10",8);
        const bool ranked=squaredGain || !std::memcmp(data,bird?"SARBIR07":"SARCUE09",8);
        const bool liveEffects=ranked || !std::memcmp(data,bird?"SARBIR06":"SARCUE08",8);
        const bool automated=liveEffects || !std::memcmp(data,bird?"SARBIR05":"SARCUE07",8);
        const bool modulated=automated || !std::memcmp(data,bird?"SARBIR04":"SARCUE06",8);
        const bool roomSend=modulated || !std::memcmp(data,bird?"SARBIR03":"SARCUE05",8);
        const bool shaped=roomSend || !std::memcmp(data,bird?"SARBIR02":"SARCUE04",8);
        const bool routed=shaped || (!bird && !std::memcmp(data,"SARCUE03",8));
        if(!routed && std::memcmp(data,bird?"SARBIR01":"SARCUE02",8))return nullptr;
        const U stride=automated?100:modulated?92:shaped?52:routed?44:40;
        if(shaped && !envelopes.loaded()){
            Wide length{};
            const auto* bank=saria_asset(&assets,"@audio/envelopes",&length);
            if(!envelopes.open(bank,length))return nullptr;
        }
        U header[4];std::memcpy(header,data+8,16);
        Sequence seq;
        if(!seq.policy(header[0],ranked))return nullptr;
        seq.squaredGain=squaredGain;
        if(clocked){
            if(!modulationBank.loaded()){
                Wide size{};
                auto* table=saria_asset(&assets,"@audio/modulation",&size);
                if(!modulationBank.open(table,size))return nullptr;
            }
            seq.controlTable=&modulationBank;
        }
        auto validOscillator=[clocked](const auto& item){
            if(item.target>2)return false;
            if(clocked)return item.depth>=0 && item.depth<=2 &&
                item.frequency>=0 && item.frequency<=100 && item.extent>=0 && item.extent<=255;
            // Older private packs contain sine and cosine increments.
            return item.depth>=0 && item.depth<=3 &&
                std::abs(item.frequency)<=1 && std::abs(item.extent)<=1;
        };
        if(shaped)seq.panCurve=envelopes.panCurve();
        seq.end=header[3];
        if(timed && !seq.end)seq.scoreFrames=header[2];
        else seq.repeat=header[2];
        const Wide notesEnd=24+Wide(stride)*header[1];
        if(seq.group>=10 || !header[1] || header[1]>60000 || bytes<notesEnd ||
           (seq.end && seq.repeat>=seq.end))return nullptr;
        Wide payloadEnd=notesEnd;
        if(automated){
            U bounds[2];
            std::memcpy(bounds,data+notesEnd-8,8);
            Wide count=Wide(bounds[0])+bounds[1];
            const U changeBytes=liveEffects?sizeof(NoteChange):32;
            payloadEnd+=count*changeBytes;
            if(payloadEnd>bytes || count>1000000)return nullptr;
            if(count){
                seq.changes.resize(count);
                for(U k=0;k<count;++k)
                    std::memcpy(&seq.changes[k],data+notesEnd+k*changeBytes,changeBytes);
            }
        }
        if(bird){
            const Wide extra=bytes-payloadEnd;
            if(!extra || extra%4 || extra>4096 || seq.group!=(jokerSound?8u:9u) || !seq.end)return nullptr;
            seq.pauses.resize(extra/4);
            std::memcpy(seq.pauses.data(),data+payloadEnd,extra);
            if(!std::is_sorted(seq.pauses.begin(),seq.pauses.end()) ||
               seq.pauses.back()>=seq.end)return nullptr;
        }else if(bytes!=payloadEnd)return nullptr;
        seq.notes.reserve(header[1]);
        for(U i=0;i<header[1];++i){
            const auto* note=data+24+stride*i;
            U send=0;
            if(routed)std::memcpy(&send,note+40,4);
            if(send>127)return nullptr;
            U values[3],length[2];float controls[5];
            std::memcpy(values,note,12);
            std::memcpy(controls,note+12,20);
            std::memcpy(length,note+32,8);
            auto wave=waves.find(values[2]);
            if(wave==waves.end()){
                std::snprintf(path,sizeof(path),jokerSound?
                    "@pcm/sound/sequence/JokerSound.bcsar/%08x":
                    "@pcm/sound/QueenSound.bcsar/%08x",values[2]);
                auto* pcm=saria_asset(&assets,path,&bytes);
                Clip clip;
                if(!unpack(clip,pcm,bytes))return nullptr;
                wave=waves.emplace(values[2],clip).first;
            }
            if(!values[1] ||
               (i && values[0]<seq.notes.back().time) || !(controls[0]>=0 && controls[0]<=8) ||
               !(std::abs(controls[1])<=1 && controls[2]>=.0625f && controls[2]<=16) ||
               !(controls[3]>=0 && controls[3]<=8 && std::abs(controls[4])<=1) ||
               length[0]>values[1] || length[1]>values[1])return nullptr;
            seq.notes.push_back({values[0],values[1],wave->second,controls[0],controls[1],controls[2],
                                 controls[3],controls[4],length[0],length[1],send/127.f});
            if(tied){
                auto& current=seq.notes.back();
                std::memcpy(&current.previous,note+50,2);
                if(current.previous){
                    if(current.previous>i)return nullptr;
                    const auto& prev=seq.notes[current.previous-1];
                    if(prev.clip.pcm!=current.clip.pcm || prev.time>=current.time)return nullptr;
                }
            }
            if(roomSend){
                if(note[49]>127)return nullptr;
                seq.notes.back().reverbSend=note[49]/127.f;
            }
            if(automated){
                auto& n=seq.notes.back();
                std::memcpy(&n.firstChange,note+92,4);
                std::memcpy(&n.changeCount,note+96,4);
                if(Wide(n.firstChange)+n.changeCount>seq.changes.size())return nullptr;
                for(U j=0;j<n.changeCount;++j){
                    auto& item=seq.changes[n.firstChange+j];
                    if(liveEffects && (!validOscillator(item) || !(item.room>=0 && item.room<=1 && item.echo>=0 && item.echo<=1)))return nullptr;
                    if(item.sample>=n.duration || (j && seq.changes[n.firstChange+j-1].sample>item.sample) ||
                       !(item.gain>=0 && item.gain<=8 && std::abs(item.pan)<=1 &&
                         item.targetGain>=0 && item.targetGain<=8 && std::abs(item.targetPan)<=1 &&
                         item.rate>=.0625f && item.rate<=16))return nullptr;
                }
            }
            if(modulated){
                auto& shape=seq.notes.back().shape;
                std::memcpy(&shape,note+52,sizeof(shape));
                if(!validOscillator(shape) || !(shape.initial>=.0625 && shape.initial<=16 && shape.factor>=.0625 &&
                   shape.factor<=16))return nullptr;
            }
            if(shaped && !envelopes.select(note+44,seq.notes.back().envelope))return nullptr;
        }
        it=cues.emplace(key,std::move(seq)).first;
    }
    // Also protects a start queued after a pending snapshot was requested.
    it->second.trimCandidate=false;
    return &it->second;
}
void Platform::requestCueTrim(){
    collectIdleCues();
    if(cues.empty() || !audio.mixer.requestLiveCues())return;
    for(auto& [key,seq]:cues)seq.trimCandidate=true;
}
void Platform::collectIdleCues(){
    audio.mixer.collectCues([this](const auto& live){
        std::erase_if(cues,[&](const auto& item){
            const auto& seq=item.second;
            if(!seq.trimCandidate || std::find(live.begin(),live.end(),&seq)!=live.end())return false;
            // Field playback selects future sections directly on the mixer
            // thread without a new request to resolveCue.
            for(const auto& part:fieldScore.parts)if(part.sequence==&seq)return false;
            return true;
        });
    });
}
bool Platform::playField(U owner,bool intro,U fade){
    if(!fieldScore.parts[0].sequence){
        Wide bytes{};
        auto* data=saria_asset(&assets,"@cue/0585",&bytes);
        FieldScore score;
        if(!data || bytes!=8+8*score.parts.size() || std::memcmp(data,"SARFLD01",8))return false;
        for(U i=0;i<score.parts.size();++i){
            U pair[2];
            std::memcpy(pair,data+8+8*i,8);
            if(pair[0]!=1498+i || !pair[1])return false;
            auto* seq=resolveCue(0x01000000|pair[0],0);
            if(!seq || seq->group!=8 || seq->end || seq->notes.empty() ||
               seq->notes.back().time>=pair[1])return false;
            score.parts[i]={seq,pair[1]};
        }
        fieldScore=score;
    }
    return audio.mixer.startField(owner,fieldScore,intro,U(slots),fade);
}
bool Mixer::startField(uint32_t owner,const FieldScore& music,bool intro,uint32_t seed,uint32_t fade){
    if(!owner)return false;
    for(const auto& p:music.parts)
        if(!p.sequence || !p.frames || p.sequence->group!=8 || p.sequence->notes.empty() ||
           p.sequence->notes.back().time>=p.frames)return false;
    Voice v{};
    v.fadeIn=fade;
    v.field={&music,intro?0u:1u,0,seed?seed:1};
    v.sequence=music.parts[v.field.section].sequence;
    v.owner=owner;
    return enqueue(v);
}
void FieldCursor::advance(){
    // US field conductor: A has eleven main sections, S has four and X
    // has three. S0 and X0 are bridges on entering their respective modes.
    if(mode==1 && (section<13 || section>=18)){section=13;return;}
    if(mode==2 && section<18){section=18;return;}
    random^=random<<13;
    random^=random>>17;
    random^=random<<5;
    const U first=mode==0?2:mode==1?14:19;
    const U count=mode==0?11:mode==1?4:3;
    U choice=first+random%count;
    if(choice==section)choice=first+(choice-first+1)%count;
    section=choice;
}
bool Mixer::stop(uint32_t id) {return id && enqueue({{},0,0,id});}

void Mixer::Voice::advanceEnvelope(){
    if(releasing){
        amplitude*=envelope.release;
        return;
    }
    // Each stored point closes one millisecond of the original attack.
    // Interpolate adjacent points, then hold for the authored duration.
    constexpr U samples=rate/1000;
    const U index=age/samples;
    if(index<envelope.steps){
        const float prior=index?envelope.attack[index-1]:envelope.attack[0];
        amplitude=prior+(envelope.attack[index]-prior)*float(age%samples+1)/samples;
        ++age;
    }else if(age<envelope.steps*samples+envelope.hold)++age;
    else amplitude=std::max(envelope.sustain,amplitude*envelope.decay);
}
void Mixer::Voice::automate(){
    while(changeCount && changes->sample<=elapsed){
        const auto& change=*changes++;
        --changeCount;
        gain=change.gain;
        pan=change.pan;
        bend=change.rate;
        if(change.target<=2){
            shape.target=change.target;
            shape.depth=change.depth;
            shape.frequency=change.frequency;
            shape.extent=change.extent;
            reverbSend=change.room;
            delaySend=change.echo;
        }
        gainFrames=change.gainFrames;
        panFrames=change.panFrames;
        if(gainFrames)gainStep=(change.targetGain-gain)/gainFrames;
        if(panFrames)panStep=(change.targetPan-pan)/panFrames;
        balance();
    }
}
void Mixer::Voice::balance(float offset){
    const float p=pan+bias+offset;
    const float level=volume*(squaredGain?gain*gain:gain);
    if(panCurve){
        // Each stereo source has its own position. At the center the two
        // inputs stay separate. At the edges both feed the same speaker.
        auto weight=[&](float x){
            const auto index=uint32_t((std::clamp(x,-1.f,1.f)+1)*128+.5f);
            return level*panCurve[index];
        };
        if(clip.channels==1){
            left=weight(p);right=weight(-p);
        }else{
            left=weight(p-1);fromLeft=weight(1-p);
            right=weight(-1-p);fromRight=weight(1+p);
        }
        return;
    }
    const float legacy=std::clamp(p,-1.f,1.f);
    left=level*std::min(1.f,1-legacy);
    right=level*std::min(1.f,1+legacy);
}
bool Mixer::queueDelay(unsigned frames,float gain,float smoothing,float input){
    if(frames>rate)return false;
    Voice v{};
    v.control=Control::Delay;v.remaining=frames;
    v.gain=gain;v.pan=smoothing;v.echo=input;
    return enqueue(v);
}
bool Mixer::setTitleDelay(unsigned ms,float feedback,float damping){
    if(ms>1000 || !(feedback>=0 && feedback<=1 && damping>=0 && damping<=1))return false;
    // 0x2d3bd0 rounds down to whole 4,888 us blocks, with at least one
    // block for an installed effect. Convert once to the mixer clock.
    const U blocks=std::max(1u,ms*1000/4888);
    const U frames=U((Wide(blocks)*4888*rate+500000)/1000000);
    // The two filter coefficients are truncated independently at +48/+4c.
    auto q7=[](float v){return U(v*128.f)/128.f;};
    damping=std::min(damping,.95f);
    return queueDelay(frames,q7(feedback),q7(damping),q7(1-damping));
}
void Mixer::Delay::process(float* stereo,unsigned count){
    for(unsigned i=0;i<count;++i){
        auto out=sample({sendSample(sends[2*i]),sendSample(sends[2*i+1])});
        stereo[2*i]+=out[0]/32768.f;
        stereo[2*i+1]+=out[1]/32768.f;
    }
}
bool Mixer::setReverb(ReverbSettings settings){
    Voice v{};
    v.control=Control::Reverb;
    return v.reverb.prepare(settings,rate) && enqueue(v);
}
void Mixer::Room::process(float* stereo,unsigned count){
    for(unsigned i=0;i<count;++i){
        auto out=sample({sendSample(sends[2*i]),sendSample(sends[2*i+1])});
        stereo[2*i]+=out[0]/32768.f;
        stereo[2*i+1]+=out[1]/32768.f;
    }
}
void Mixer::Transport::ramp(float to,uint32_t frames){
    // Fade lengths are sound updates. The game runs one per two 60 Hz ticks.
    // Reversing a partial fade only traverses the remaining distance.
    target=to;
    remaining=uint32_t(std::min(double(UINT32_MAX),double(frames)*(rate/30)*std::abs(target-gain)));
    delta=remaining?(target-gain)/float(remaining):0.f;
    if(!remaining)gain=target;
}
void Mixer::moveMusic(const Voice& command,Transport& channel){
    if(command.control==Control::StopMusic){
        if(channel.suspended || !command.remaining){
            silence(command.owner);
            channel={};
            return;
        }
        channel.stopping=true;
        channel.ramp(0,command.remaining);
        if(!channel.remaining)silence(command.owner);
    }else if(!channel.stopping){
        bool pause=command.control==Control::PauseMusic;
        channel.ramp(pause?0.f:1.f,command.remaining);
        channel.suspended=pause && !channel.remaining;
    }
}
void Mixer::render(float* stereo,int frames) {
    // Acquire the request BEFORE the queue boundary, so none of the
    // producer's earlier commands can be omitted from a snapshot.
    const bool snapshot=capture.load(std::memory_order_acquire)==Requested;
    auto seq=tail.load(std::memory_order_relaxed);
    const auto end=head.load(std::memory_order_acquire);
    while(seq!=end){
        const Voice& command=queue[seq++%queue.size()];
        if(command.control==Control::MusicLevels){
            if(auto* channel=lane(command.owner)){
                channel->volume=command.volume;
                channel->pitch=command.rateScale;
                channel->tempo=U(command.gain*65536.f+.5f);
            }
            continue;
        }
        if(command.control==Control::StopMusic || command.control==Control::PauseMusic ||
           command.control==Control::ResumeMusic){
            if(auto* channel=lane(command.owner))moveMusic(command,*channel);
            continue;
        }
        if(command.control==Control::Reverb){
            room.set(command.reverb);
            continue;
        }
        if(command.control==Control::Delay){
            delay.set(command.remaining,command.gain,command.pan,command.echo);
            continue;
        }
        if(command.owner && !command.sequence && !command.clip.pcm){
            if(command.control==Control::Release){
                // A key-up ends the sequence but leaves its waveform and
                // bank envelope running. Detach the tail so a new note on
                // the same handle cannot retune it or cut it short.
                for(auto& track:tracks)if(track.owner==command.owner)track={};
                for(auto& voice:voices)if(voice.owner==command.owner){
                    if(!voice.envelope.attack || !(voice.envelope.release<1.f)){
                        voice={};continue;
                    }
                    voice.owner=0;voice.releasing=true;voice.remaining=0;
                }
            }else if(command.control==Control::FieldMode){
                for(auto& t:tracks)if(t.owner==command.owner && t.field.score)
                    t.field.mode=command.field.mode;
            }else if(command.control==Control::Pitch || command.control==Control::SourceLevels){
                for(auto& t:tracks)if(t.owner==command.owner){
                    t.rateScale=command.rateScale;
                    if(command.control==Control::SourceLevels){
                        t.volume=command.volume;t.bias=command.bias;t.modulation=command.modulation;t.echo=command.echo;
                        t.penalty=command.penalty;t.lowPass=command.lowPass;
                    }
                }
                for(auto& v:voices)if(v.owner==command.owner && v.unscaledStep){
                    v.step=uint64_t(double(v.unscaledStep)*command.rateScale);
                    if(command.control==Control::SourceLevels){
                        v.volume=command.volume;v.bias=command.bias;v.modulation=command.modulation;v.echo=command.echo;
                        v.lowPass=command.lowPass;v.balance();
                    }
                }
            }else silence(command.owner);
            continue;
        }
        if(command.control==Control::StopGroup){
            for(auto& v:voices)if((v.id>>24)==command.id)v={};
            for(auto& t:tracks)if(t.sequence && t.sequence->group==command.id)t={};
            continue;
        }
        if(command.sequence)startTrack(command);
        else activate(command);
    }
    tail.store(seq,std::memory_order_release);
    if(snapshot){
        size_t i=0;
        for(const auto& track:tracks)liveCues[i++]=track.sequence;
        for(const auto& voice:voices)liveCues[i++]=voice.sequence;
        capture.store(Published,std::memory_order_release);
    }
    if(frames<=0)return;
#ifdef __ANDROID__
    const U rendered=U(frames);
#endif
    while(frames>0){
        uint32_t step=(delay.frames || room.active())?std::min(uint32_t(frames),Delay::block):uint32_t(frames);
        for(const auto& channel:transport)if(channel.remaining)step=std::min(step,channel.remaining);
        for(auto& t:tracks)if(auto* seq=t.sequence){
            const auto* channel=lane(t.owner);
            if((channel && channel->suspended) || t.draining)continue;
            auto until=[&](U at){
                const U distance=at-t.frame;
                step=std::min(step,channel?channel->until(distance):distance);
            };
            if(seq->restKind){
                if(t.frame>=seq->restFrames)t={};
                else until(seq->restFrames);
                continue;
            }
            if(t.rest){
                step=std::min(step,t.rest);
                continue;
            }
            if(auto* score=t.field.score){
                while(t.frame>=score->parts[t.field.section].frames){
                    t.frame-=score->parts[t.field.section].frames;
                    t.field.advance();
                    seq=t.sequence=score->parts[t.field.section].sequence;
                    t.position=0;
                }
                until(score->parts[t.field.section].frames);
            }else if(seq->end && t.frame>=seq->end){
                t.frame=seq->repeat+(t.frame-seq->end)%(seq->end-seq->repeat);
                if(!seq->pauses.empty())
                    t.pauseIndex=std::lower_bound(seq->pauses.begin(),seq->pauses.end(),t.frame)
                                 -seq->pauses.begin();
                t.position=std::lower_bound(seq->notes.begin(),seq->notes.end(),seq->repeat,
                    [](const auto& note,U time){return note.time<time;})-seq->notes.begin();
            }
            while(t.position<seq->notes.size() && seq->notes[t.position].time<=t.frame){
                const auto& n=seq->notes[t.position++];
                const U key=(seq->group<<24)|((serial++%0xffffff)+1);
                const auto rateStep=uint64_t(double(n.clip.rate)*n.pitch*(1ull<<32)/rate);
                Voice voice{n.clip,0,rateStep,key,0,0,seq,n.duration,t.owner};
                voice.priority=seq->channelPriority;
                voice.squaredGain=seq->squaredGain;
                voice.panCurve=seq->panCurve;
                voice.delaySend=n.delaySend;
                voice.reverbSend=n.reverbSend;
                voice.shape=n.shape;
                if(n.changeCount){
                    voice.changes=seq->changes.data()+n.firstChange;
                    voice.changeCount=n.changeCount;
                }
                voice.envelope=n.envelope;
                voice.volume=t.volume;voice.bias=t.bias;voice.modulation=t.modulation;voice.echo=t.echo;
                voice.lowPass=t.lowPass;
                voice.unscaledStep=rateStep;
                voice.step=uint64_t(double(rateStep)*t.rateScale);
                if(n.duration==UINT32_MAX)voice.remaining=0;
                voice.gain=n.gain;voice.pan=n.pan;voice.balance();
                voice.gainFrames=n.gainFrames;voice.panFrames=n.panFrames;
                if(n.gainFrames)voice.gainStep=(n.targetGain-n.gain)/n.gainFrames;
                if(n.panFrames)voice.panStep=(n.targetPan-n.pan)/n.panFrames;
                voice.noteSlot=t.position;
                if(!n.previous || !continueNote(voice,n.previous))activate(voice);
            }
            if(t.pauseIndex<seq->pauses.size()){
                const U pause=seq->pauses[t.pauseIndex];
                if(pause==t.frame){
                    // The prepared bird track already includes one tick.
                    // Freeze this track alone while sustaining active voices.
                    restRandom=1664525u*restRandom+1013904223u;
                    t.rest=(89+(restRandom>>16)%38+t.spacing)*500;
                    ++t.pauseIndex;
                    step=std::min(step,t.rest);
                    continue;
                }
                step=std::min(step,pause-t.frame);
            }
            if(t.position<seq->notes.size())until(seq->notes[t.position].time);
            if(!t.field.score){
                if(seq->end)until(seq->end);
                else if(t.position==seq->notes.size()){
                    if(t.frame<seq->scoreFrames)until(seq->scoreFrames);
                    else t.draining=true;
                }
            }
        }
        mix(stereo,int(step));
        frames-=int(step);stereo+=step*2;
        for(auto& t:tracks)if(t.sequence){
            if(auto* channel=lane(t.owner);channel && channel->suspended)continue;
            // A trailing rest can end exactly at the callback boundary.
            // Retire it immediately, retaining any release tails.
            if(!t.draining && !t.field.score && !t.sequence->end && t.sequence->scoreFrames &&
               t.position==t.sequence->notes.size()){
                const auto* channel=lane(t.owner);
                const U ticks=channel?channel->ticks(step):step;
                if(ticks>=t.sequence->scoreFrames-t.frame)t.draining=true;
            }
            if(t.draining){
                if(std::none_of(voices.begin(),voices.end(),[&](const Voice& v){return v.id && v.owner==t.owner;}))t={};
                continue;
            }
            if(t.rest)t.rest-=step;
            else if(auto* channel=lane(t.owner))t.frame+=channel->ticks(step);
            else t.frame+=step;
            if(t.sequence->restKind && t.frame>=t.sequence->restFrames)t={};
        }
        for(U i=0;i<transport.size();++i){
            auto& channel=transport[i];
            if(!channel.suspended)channel.fraction=(channel.fraction+step*channel.tempo)&65535;
            if(!channel.remaining)continue;
            channel.remaining-=step;
            if(channel.remaining){
                channel.gain+=channel.delta*step;
                continue;
            }
            channel.gain=channel.target;
            channel.delta=0;
            if(channel.stopping){
                silence(musicBase+4*i);
                channel={};
            }else channel.suspended=channel.gain==0;
        }
    }
    uint32_t active=0,music=0;
    auto mark=[&](uint32_t owner){
        if(auto* channel=lane(owner))music|=1u<<U(channel-transport.data());
        const uint32_t slot=owner-sourceBase;
        if(slot<32)active|=1u<<slot;
    };
    for(auto& t:tracks){
        if(t.sequence)mark(t.owner);
#ifdef __ANDROID__
        // One lock-free word per track. Only MM archive effects use
        // 0x0100xxxx. Dedicated BGM and streams have no reportCue.
        uint64_t value=0;
        if(t.sequence && (t.reportCue>>16)==0x100 && !lane(t.owner)){
            t.played+=rendered;
            const auto seconds=std::min<uint64_t>(65535,t.played/rate);
            value=(seconds<<48)|(uint64_t(t.reportCue&65535)<<32)|t.owner;
        }
        auto& slot=watch[&t-tracks.data()];
        if(slot.load(std::memory_order_relaxed)!=value)slot.store(value,std::memory_order_relaxed);
#endif
    }
    for(const auto& v:voices)if(v.id)mark(v.owner);
    sourceState.store((uint64_t(end)<<32)|active,std::memory_order_release);
    musicState.store((uint64_t(end)<<32)|music,std::memory_order_release);
}
// The callback owns all allocation decisions. Keep a player occupied
// through its last voice's release, even after the final note starts.
void Mixer::startTrack(const Voice& command){
    const auto& music=*command.sequence;
    const U player=command.player?command.player:command.owner;
    silence(command.owner);
    Track* free=nullptr;
    Track* victim=nullptr;
    Track* global=nullptr;
    U count=0;
    bool shared=false;
    auto lower=[](const Track& a,const Track* b){
        return !b || a.priority()<b->priority() ||
               (a.priority()==b->priority() && a.order<b->order);
    };
    for(auto& t:tracks){
        if(!t.sequence){if(!free)free=&t;continue;}
        if(lower(t,global))global=&t;
        if(t.sequence->group!=music.group)continue;
        if(t.player==player)shared=true;
        // Bird layers run on separate clocks but own one archive player.
        if(std::any_of(tracks.data(),&t,[&](const Track& prior){
            return prior.sequence && prior.player==t.player;
        }))continue;
        ++count;
        if(lower(t,victim))victim=&t;
    }
    if(!shared && music.playerLimit && count>=music.playerLimit)free=nullptr;
    else victim=global;
    if(!free){
        if(!victim || victim->priority()>int(music.playerPriority)-int(command.penalty))return;
        U drop=victim->player;
        for(auto& t:tracks)if(t.sequence && t.player==drop)silence(t.owner);
        free=victim;
    }
    if(auto* channel=lane(command.owner)){
        *channel={};
        if(command.fadeIn){
            channel->gain=0;
            channel->ramp(1,command.fadeIn);
        }
    }
    *free={command.sequence,command.owner,0,0,command.rateScale,command.field,
           command.volume,command.spacing,0,0,command.bias,command.modulation,command.echo,
           player,++order,false,command.penalty,command.lowPass,command.reportCue};
}
void Mixer::silence(uint32_t owner){
    for(auto& v:voices)if(v.owner==owner)v={};
    for(auto& t:tracks)if(t.owner==owner)t={};
}
bool Mixer::continueNote(Voice& next,uint16_t previous){
    // Reuse the exact preceding voice. A matching clip on another track
    // may be an independent harmony, including under the same owner.
    for(auto& v:voices){
        if(v.noteSlot!=previous || v.owner!=next.owner || v.sequence!=next.sequence)continue;
        next.id=v.id;next.order=v.order;next.cursor=v.cursor;
        next.age=v.age;next.amplitude=v.amplitude;next.envelope=v.envelope;
        next.oscSin=v.oscSin;next.oscCos=v.oscCos;next.shape.delay=v.shape.delay;
        next.oscillator=v.oscillator;
        next.history[0]=v.history[0];next.history[1]=v.history[1];
        v=next;
        return true;
    }
    // A one-shot may have ended, or this voice may have been stolen.
    return false;
}
void Mixer::activate(const Voice& command){
    Voice* available=nullptr;
    for(auto& v:voices){
        if(v.id==command.id && v.owner==command.owner){available=&v;break;}
        if(!v.id && !available)available=&v;
    }
    if(!command.clip.pcm){
        if(available)*available={};
        return;
    }
    if(!available){
        available=&*std::min_element(voices.begin(),voices.end(),[](const Voice& a,const Voice& b){
            if(a.priority!=b.priority)return a.priority<b.priority;
            if(a.releasing!=b.releasing)return a.releasing;
            return a.order<b.order;
        });
        if(available->priority>command.priority)return;
    }
    *available=command;
    available->order=++order;
}
namespace {
// The normalized LPF value 1 - 0.5 selects index 10 (800 Hz) in the
// table used by 0x4867cc. Recompute the single pole from 0x485908 at
// the Android mix rate. Full-scale bypasses the filter at 0x47f5b0.
const float sourcePole=[]{
    const double x=2.-std::cos(6.283185307179586*800./Mixer::rate);
    return float(x-std::sqrt(x*x-1.));
}();
}
void Mixer::mix(float* stereo,int frames){
    std::fill_n(stereo,size_t(frames)*2,0.f);
    if(room.active())std::fill_n(room.sends,frames*2,0.f);
    if(delay.frames)std::fill_n(delay.sends,frames*2,0.f);
    for(auto& v:voices){
        if(!v.id)continue;
        auto* channel=lane(v.owner);
        if(channel && channel->suspended)continue;
        const auto& c=v.clip;
        const float level=(v.id>>24)<levels.size()?levels[v.id>>24].load(std::memory_order_relaxed):1.f;
        const uint64_t limit=uint64_t(c.frames)<<32;
        for(int i=0;i<frames;++i){
            auto a=uint32_t(v.cursor>>32);
            auto b=a+1==c.frames ? (c.loop?c.loopStart:a) : a+1;
            const float t=float(uint32_t(v.cursor))*0x1p-32f;
            auto sample=[&](unsigned channel){
                float start=c.pcm[a*c.channels+channel];
                float value=(start+(c.pcm[b*c.channels+channel]-start)*t)*(1.f/32768);
                auto& prior=v.history[channel];
                if(v.lowPass)value+=sourcePole*(prior-value);
                prior=value;
                return value;
            };
            if(v.envelope.attack){
                v.advanceEnvelope();
                if(v.releasing && v.amplitude<=.000031f){v={};break;}
            }
            auto& shape=v.shape;
            const U ticks=channel?channel->ticks(i+1)-channel->ticks(i):1;
            if(v.changeCount){
                v.automate();
                v.elapsed+=ticks;
            }
            double ratio=shape.initial*v.bend;
            if(channel)ratio*=channel->pitch;
            for(U n=0;n<ticks && shape.glideFrames;++n)
                shape.initial=--shape.glideFrames?std::clamp(shape.initial*shape.factor,.0625,16.):1.;
            float gain=v.amplitude*level,offset=0;
            if(channel)gain*=channel->volume*std::clamp(channel->gain+channel->delta*i,0.f,1.f);
            if(shape.delay)--shape.delay;
            else if(v.sequence && v.sequence->controlTable){
                const auto& table=*v.sequence->controlTable;
                const auto value=v.oscillator.next(table,shape.frequency,
                    v.modulation?v.modulation:shape.depth,shape.extent);
                if(shape.target==0)ratio*=table.pitch(value);
                else if(shape.target==1)gain*=table.tremolo(value);
                else offset=value;
            }else if(shape.depth || v.modulation){
                const double next=v.oscSin*shape.extent+v.oscCos*shape.frequency;
                v.oscCos=v.oscCos*shape.extent-v.oscSin*shape.frequency;
                v.oscSin=next;
                const double value=std::clamp(next,-1.,1.);
                if(shape.target==0){
                    const float depth=v.modulation?v.modulation*.0594631f:shape.depth;
                    ratio*=value>=0?1+value*depth:1/(1-value*depth);
                }else if(shape.target==1)gain*=float(1+value*shape.depth);
                else offset=float(value*shape.depth);
            }
            const float first=sample(0),second=c.channels==1?first:sample(1);
            if(v.panCurve && shape.target==2){
                v.balance(offset);
                offset=0;
            }
            const float left=(first*v.left+second*v.fromRight)*gain*(1-std::max(offset,0.f));
            const float right=(second*v.right+first*v.fromLeft)*gain*(1+std::min(offset,0.f));
            stereo[2*i]+=left;
            stereo[2*i+1]+=right;
#ifdef TERMINA_BOOT
            if(measuredOwner && v.owner==measuredOwner)
                measuredEnergy+=double(left)*left+double(right)*right;
#endif
            if(v.reverbSend && room.active()){
                room.sends[2*i]+=left*v.reverbSend;
                room.sends[2*i+1]+=right*v.reverbSend;
            }
            const float send=std::clamp(v.delaySend+v.echo,0.f,1.f);
            if(send && delay.frames){
                delay.sends[2*i]+=left*send;
                delay.sends[2*i+1]+=right*send;
            }
            if(v.remaining){
                v.remaining-=std::min(v.remaining,ticks);
                if(!v.remaining){
                    if(!v.envelope.attack){v={};break;}
                    v.releasing=true;
                }
            }
            if(v.gainFrames || v.panFrames){
                const U a=std::min(ticks,v.gainFrames),b=std::min(ticks,v.panFrames);
                v.gain+=a*v.gainStep;v.gainFrames-=a;
                v.pan+=b*v.panStep;v.panFrames-=b;
                v.balance();
            }
            v.cursor+=uint64_t(double(v.step)*ratio);
            if(v.cursor>=limit){
                if(!c.loop){v={};break;}
                const uint64_t first=uint64_t(c.loopStart)<<32;
                v.cursor=first+(v.cursor-limit)%(limit-first);
            }
        }
    }
    if(room.active())room.process(stereo,frames);
    if(delay.frames)delay.process(stereo,frames);
    const float output=outputLevel.load(std::memory_order_relaxed)*gameLevel.load(std::memory_order_relaxed);
    for(int i=0;i<frames*2;++i)stereo[i]=output*std::clamp(stereo[i],-1.f,1.f);
}
#ifdef __ANDROID__
void AudioStream::write(void* buffer,int frames){
    if(floating && channels==2){
        conversion.render(*source,static_cast<float*>(buffer),frames);
        return;
    }
    float stereo[512];
    size_t pos=0;
    while(frames>0){
        const int count=std::min(256,frames);
        conversion.render(*source,stereo,count);
        if(channels==1){
            for(int i=0;i<count;++i)stereo[i]=.5f*(stereo[i*2]+stereo[i*2+1]);
        }
        const auto n=channels*count;
        if(floating)std::copy_n(stereo,n,static_cast<float*>(buffer)+pos);
        else for(unsigned i=0;i<n;++i)
            static_cast<int16_t*>(buffer)[pos+i]=int16_t(std::lround(stereo[i]*32767.f));
        pos+=n;
        frames-=count;
    }
}
#endif
bool AudioStream::start([[maybe_unused]] Mixer& mixer,[[maybe_unused]] std::atomic_bool& failed) {
#ifdef __ANDROID__
    AAudioStreamBuilder* builder{};
    if(AAudio_createStreamBuilder(&builder)!=AAUDIO_OK)return false;
    AAudioStreamBuilder_setDirection(builder,AAUDIO_DIRECTION_OUTPUT);
    AAudioStreamBuilder_setUsage(builder,AAUDIO_USAGE_GAME);
    AAudioStreamBuilder_setPerformanceMode(builder,AAUDIO_PERFORMANCE_MODE_LOW_LATENCY);
    AAudioStreamBuilder_setDataCallback(builder,
        [](AAudioStream*,void* user,void* ptr,int32_t frames)->aaudio_data_callback_result_t{
            auto& self=*static_cast<AudioStream*>(user);
            const auto start=perfMicros(CLOCK_MONOTONIC);
            auto& monitor=*self.source;
            if(self.previousCallback && start>self.previousCallback)monitor.callbackGap.add(start-self.previousCallback);
            self.previousCallback=start;
            monitor.callbacks.fetch_add(1,std::memory_order_relaxed);
            monitor.bufferFrames.store(frames,std::memory_order_relaxed);
            self.write(ptr,frames);
            const auto end=perfMicros(CLOCK_MONOTONIC);
            if(start && end>=start){
                monitor.callbackTime.add(end-start);
                monitor.callbackPeak.add(end-start);
            }
            return AAUDIO_CALLBACK_RESULT_CONTINUE;
        },this);
    static_assert(std::atomic_bool::is_always_lock_free);
    AAudioStreamBuilder_setErrorCallback(builder,[](AAudioStream*,void* user,aaudio_result_t){
        static_cast<std::atomic_bool*>(user)->store(true,std::memory_order_release);
    },&failed);
    source=&mixer;
    bool started=false;
    // Prefer the original 48 kHz stereo output. Some devices expose only
    // the native route clock or a mono endpoint. Negotiate before starting.
    struct Route { int rate,channels; };
    constexpr Route routes[]={{Mixer::rate,2},{AAUDIO_UNSPECIFIED,2},{AAUDIO_UNSPECIFIED,1}};
    for(auto route:routes){
        AAudioStreamBuilder_setSampleRate(builder,route.rate);
        AAudioStreamBuilder_setChannelCount(builder,route.channels);
        for(auto format:{AAUDIO_FORMAT_PCM_FLOAT,AAUDIO_FORMAT_PCM_I16}){
            failed.store(false,std::memory_order_release);
            AAudioStreamBuilder_setFormat(builder,format);
            AAudioStream* candidate=nullptr;
            if(AAudioStreamBuilder_openStream(builder,&candidate)!=AAUDIO_OK)continue;
            stream=candidate;
            lastXruns=0;pollCount=0;
            source->hasXruns.store(false,std::memory_order_relaxed);
            floating=format==AAUDIO_FORMAT_PCM_FLOAT;
            previousCallback=0;
            mixer.outputRate.store(AAudioStream_getSampleRate(stream));
            channels=AAudioStream_getChannelCount(stream);
            if(AAudioStream_getFormat(stream)==format && (channels==1 || channels==2) &&
               conversion.prepare(AAudioStream_getSampleRate(stream)) &&
               AAudioStream_requestStart(stream)==AAUDIO_OK){
                started=true;
                break;
            }
            close();
        }
        if(started)break;
    }
    AAudioStreamBuilder_delete(builder);
    if(!started)return false;
#endif
    return true;
}
bool AudioStream::pause([[maybe_unused]] bool paused) {
#ifdef __ANDROID__
    if(stream)return (paused?AAudioStream_requestPause(stream):AAudioStream_requestStart(stream))==AAUDIO_OK;
#endif
    return true;
}
bool AudioStream::disconnected()const{
#ifdef __ANDROID__
    if(!stream)return true;
    switch(AAudioStream_getState(stream)){
    case AAUDIO_STREAM_STATE_DISCONNECTED:
    case AAUDIO_STREAM_STATE_STOPPED:
    case AAUDIO_STREAM_STATE_CLOSED:return true;
    default:break; // starting, pausing and resuming are asynchronous
    }
#endif
    return false;
}
void AudioStream::close(){
#ifdef __ANDROID__
    if(stream){
        AAudioStream_requestStop(stream);
        AAudioStream_close(stream);
        stream=nullptr;
    }
#endif
}
bool Platform::openAudio() {
    reason="audio initialization failed";
    return audio.open();
}
}

namespace saria::port {
namespace {
// US Rev 1 stores sixteen nature handles at 0x5afb2c. Keep their owner
// identities distinct from the transient lightning track.
constexpr U natureHandle(U ch){return 0x5afb2c+4*ch;}
constexpr U lightning=0xfffe0001;
}
bool Platform::updateGroups(U mixer){
    if(!ram.at(mixer,40) || ram.get(mixer+0x20)!=10)return false;
    U base=ram.get(mixer+0x24);
    if(!ram.at(base,720))return false;
    for(U i=0;i<10;++i)audio.mixer.setGain(i,std::bit_cast<float>(ram.get(base+i*72+44)));
    return true;
}
// US Rev 1 0x465774. Each player has two deferred operations per
// destination. A chest can replace its opening sound with a second cue
// on the same player. Wait for the last release, including pending starts.
void Platform::finishMusic(U player){
    if(musicPlaying(player))return;
    for(U dest=0;dest<4;++dest)for(U slot=0;slot<2;++slot){
        const U at=0x5af350+64*player+16*dest+8*slot;
        auto* op=ram.at(at,8);
        if(!op[0])continue;
        op[0]=0;
        if(op[1]==1){
            // The native mixer has no SDK track masks. Retire both
            // pending mask timers as the game does after applying them.
            ram.put(0x5af6a4+8*dest,0);
            ram.put(0x5af6c4+8*dest,0);
        }else if(!op[1] && op[2]<5){
            const U gain=0x5af460+80*dest+16*op[2];
            const U frames=ram.get(at+4)&65535;
            const float amount=op[6]*(1.f/127.f);
            const float target=amount*amount;
            if(!frames)ram.put(gain,std::bit_cast<U>(target));
            const float delta=(target-std::bit_cast<float>(ram.get(gain)))/std::max(1u,frames);
            ram.put(gain+4,std::bit_cast<U>(target));
            ram.put(gain+8,std::bit_cast<U>(delta));
            ram.put(gain+12,std::max(1u,frames));
            *ram.at(0x54ab94+dest,1)=1;
        }
    }
}
bool Platform::advanceMusic(Context& c){
    // Retain the statically compiled game decisions for song transitions,
    // ambient ducking and scene fades. No SDK mixer objects are required.
    U ignored{};
    return callback(c,0x44f288,0,ignored) && advanceMusicLevels();
}
bool Platform::advanceMusicLevels(){
    auto value=[&](U at){return std::bit_cast<float>(ram.get(at));};
    auto advance=[&](U at){
        U left=ram.get(at+12);
        if(!left)return false;
        ram.put(at+12,--left);
        ram.put(at,left?std::bit_cast<U>(value(at)+value(at+8)):ram.get(at+4));
        return true;
    };
    // 0x465514 advances five independent gains, then pitch and tempo.
    // The original loop skips channel 2, reserved for nature playback.
    for(U i:{0u,1u,3u}){
        const auto previous=musicLevels[i];
        auto& current=musicLevels[i];
        auto* dirty=ram.at(0x54ab94+i,1);
        if(*dirty){
            bool running=false;
            float product=1.f;
            for(U j=0;j<5;++j){
                const U at=0x5af460+80*i+16*j;
                advance(at);
                running|=ram.get(at+12)!=0;
                product*=value(at);
            }
            *dirty=uint8_t(running);
            if(std::isfinite(product))current.volume=std::clamp(product,0.f,8.f);
        }
        auto ratio=[&](U base,float& target,float limit){
            const U at=base+16*i;
            if(advance(at) && std::isfinite(value(at)))target=std::clamp(value(at),.0625f,limit);
        };
        ratio(0x5af620,current.pitch,8.f);
        ratio(0x5af660,current.tempo,4.f);
        if(current!=previous && musicPlaying(i) && pendingMusic[i]<0 &&
           !audio.mixer.musicLevels(i,current.volume,current.pitch,current.tempo))return false;
        finishMusic(i);
    }
    return true;
}
bool Platform::musicPlaying(U player){
    if(player>=musicIds.size() || !musicIds[player])return false;
    if(pendingMusic[player]>=0 || audio.mixer.musicActive(player,musicTicket[player]))return true;
    musicIds[player]=fieldModes[player]=0;
    return false;
}
bool Platform::startMusic(U player){
    const U owner=musicBase+4*player;
    const int preset=pendingMusic[player];
    pendingMusic[player]=-1;
    if(!playCue(musicIds[player],owner,preset,1,1,0,0,musicFade[player])){
        musicIds[player]=0;
        ++missingCues;
        return false;
    }
    ++played;
    musicTicket[player]=audio.mixer.issued();
    const auto& levels=musicLevels[player];
    if(levels!=MusicLevels{} && !audio.mixer.musicLevels(player,levels.volume,levels.pitch,levels.tempo))
        return false;
    if(musicIds[player]==fieldMusic && fieldModes[player] &&
       !audio.mixer.fieldMode(owner,fieldModes[player]))++missingCues;
    return true;
}
void Platform::updateMusic(){
    for(U i=0;i<pendingMusic.size();++i){
        if(pendingMusic[i]>=0)startMusic(i);
        else musicPlaying(i);
    }
}
bool Platform::stopNaturePlayer(U ch){
    auto& n=nature[ch];
    if(n.playing){
        // The four-byte aligned game handle identifies layer 0. Its
        // three unused low-bit combinations identify the other layers.
        for(U i=0;i<std::max(n.layers,1u);++i)
            if(!audio.mixer.stopOwner(natureHandle(ch)+i))return false;
    }
    n.layers=0;
    n.playing=false;
    return true;
}
bool Platform::updateBirds(U ch){
    auto& n=nature[ch];
    if(!stopNaturePlayer(ch))return false;
    if(!n.enabled)return true;
    const U count=std::min(1+n.extra,n.profile==12?3u:n.profile==17?2u:4u);
    const float volume=float(127-n.attenuation)/127;
    for(U layer=0;layer<count;++layer){
        auto* seq=resolveCue(birdCue,n.profile*4+layer);
        if(!seq){
            ++missingCues;
            return stopNaturePlayer(ch);
        }
        if(!audio.mixer.start(natureHandle(ch)+layer,*seq,1,volume,n.spacing,0,0,0,natureHandle(ch)))return false;
        ++n.layers;
        n.playing=true;
    }
    ++played;
    return true;
}
bool Platform::natureCommand(U request,U ch,U variable,U value){
    reason="native ambience controller";
    if(request==StopNature){
        for(U i=0;i<nature.size();++i)
            if(!stopNaturePlayer(i))return false;
        if(nature[15].armed && !audio.mixer.stopOwner(lightning))return false;
        nature={};
        *ram.at(0x54aba0,1)=0;
        return true;
    }
    if(ch>=nature.size())return false;
    auto& n=nature[ch];
    if(request==StartNature){
        if(ch==13)return true; // empty slot in the game's dispatch table
        if(!stopNaturePlayer(ch))return false;
        n={};
        n.armed=true;n.enabled=variable!=0;n.dirty=true;
        if(n.enabled)*ram.at(0x54aba0,1)=1;
        return true;
    }
    if(request!=SetNature)return false;
    if(!n.armed)return true;
    // Repeated writes of the current value must not reset a layer's clock.
    auto set=[&](auto& dst,auto next){
        if(dst!=next){dst=next;n.dirty=true;}
    };
    if(variable==1)set(n.enabled,value==1);
    else if(ch==0 && variable==2)set(n.profile,std::min(value,2u));
    else if(ch>=1 && ch<13){
        if(variable==2)set(n.profile,std::min(value,17u));
        else if(variable==3)set(n.spacing,value&127);
        else if(variable==4)set(n.extra,std::min(value,3u));
        else if(variable==5)set(n.attenuation,value&63);
    }else if(ch==14 && variable==4)set(n.bend,value&255);
    else if(ch==15 && variable==0 && value==0)set(n.trigger,true);
    return true;
}
bool Platform::updateNature(){
    // Several controller writes arrive together. Apply the final settings
    // once per game frame so a newly opened channel uses the right patch.
    for(U ch=0;ch<nature.size();++ch){
        auto& n=nature[ch];
        if(!n.dirty)continue;
        n.dirty=false;
        if(ch>=1 && ch<13){
            if(!updateBirds(ch))return false;
            continue;
        }
        const U owner=natureHandle(ch);
        if(!n.enabled){
            if(n.playing && !audio.mixer.stopOwner(owner))return false;
            if(ch==15 && !audio.mixer.stopOwner(lightning))return false;
            n.playing=n.trigger=false;
            continue;
        }
        U id=0x1000000u+(ch==0?1520:ch==14?1522:1523);
        const float rate=ch==14?std::exp2(float(int8_t(n.bend))/128.f):1.f;
        if(!n.playing || ch==0){
            n.playing=playCue(id,owner,int(n.profile),rate);
            if(n.playing){++played;++weatherStarts;}
            else ++missingCues;
        }else if(ch==14 && !audio.mixer.setPitch(owner,rate))return false;
        if(n.trigger){
            n.trigger=false;
            if(playCue(id,lightning,1)){++played;++weatherStrikes;}
            else ++missingCues;
        }
    }
    return true;
}
}
