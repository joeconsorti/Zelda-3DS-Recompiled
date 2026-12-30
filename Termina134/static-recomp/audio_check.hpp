// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include "cartridge_pack.hpp"
#include "port/platform.hpp"
#include "port/sound_archive.hpp"
#include <cmath>
#include <algorithm>
#include <memory>

namespace saria {
inline int verifyAudio(const char* path){
    port::CartridgePack pack;
    if(!pack.open(path))return 1;
    auto platform=std::make_unique<port::Platform>();
    auto& host=*platform;
    host.jokerSound=true;
    host.assets=pack.view();
    U found=0,rests=0,variants=0,missing=0;
    U sounded=0,quiet=0,alternateRests=0,muted=0;
    Wide bytes{};
    auto* archive=saria_asset(&host.assets,"sound/sequence/JokerSound.bcsar",&bytes);
    port::SoundBlocks blocks{};
    if(!port::validSoundArchive(archive,bytes,&blocks,0x02030200))return 1;
    auto read=[&](Wide pos){
        if(pos+4>blocks.files)throw std::runtime_error("Invalid sound directory");
        U word;
        std::memcpy(&word,archive+pos,4);
        return word;
    };
    Wide directory=Wide(blocks.info)+read(blocks.info+4);
    if(read(directory)!=host.cueCount())return 1;
    const auto* declined=saria_asset(&host.assets,"@audio/rejections",&bytes);
    if(!declined || bytes!=host.cueCount())return 1;
    // Native slot and instrument checks in check_banks.hpp confirm these
    // source omissions. Distinguish them from a newly lost note or layer.
    for(U id=0;id<bytes;++id){
        const unsigned expected=id==2485?2u:(id==0 || id==613 || id==753 || id==813);
        if(declined[id]!=expected){
            printf("Unexpected bank status: cue=%u reason=%u expected=%u\n",id,declined[id],expected);
            return 1;
        }
    }
    auto audition=std::make_unique<port::Mixer>();
    for(U index=0;index<host.cueCount();++index){
        U id=0x01000000|index;
        U voices=0;
        for(U n=0;n<(id==host.birdId()?72u:16u);n++){
            char name[40];
            if(n)std::snprintf(name,sizeof(name),"@cue/%04x/%u",index,n);
            else std::snprintf(name,sizeof(name),"@cue/%04x",index);
            Wide length{};
            if(!pack.find(name,length)){
                if(!n){printf("missing %s\n",name);++missing;}
                continue;
            }
            auto* cue=host.resolveCue(id,n);
            if(!cue){if(missing++<10)printf("unresolved %s\n",name);continue;}
            voices++;
            if(cue->restKind){
                if(n)++alternateRests;
            }else{
                if(cue->notes.empty() || !audition->start(7,*cue))return 2;
                std::array<float,512> output{};
                float level=0;
                // Include scheduled delays and randomized pauses in bird phrases.
                const U limit=std::min<Wide>(48000*30, Wide(cue->notes.front().time)
                    +24000+(id==host.birdId()?18*48000:0));
                for(U frames=0;frames<limit && level<1e-6f;frames+=256){
                    output.fill(0);
                    audition->render(output.data(),256);
                    for(auto f:output){
                        if(!std::isfinite(f))return 4;
                        level=std::max(level,std::abs(f));
                    }
                }
                if(level<1e-6f && !(read(directory+read(directory+8+8*index)+8)&255)){
                    ++muted;
                }else if(level<1e-6f){
                    if(quiet<12 || getenv("AUDIO_DETAIL")){
                        const auto& note=cue->notes.front();
                        printf("Quiet %s notes=%zu gain=%.5f pitch=%.4f time=%u duration=%u group=%u clip=%u\n",name,cue->notes.size(),note.gain,note.pitch,note.time,note.duration,cue->group,note.clip.frames);
                    }
                    ++quiet;
                }else ++sounded;
            }
            if(n)++variants;
            else if(cue->restKind)++rests;
            else ++found;
        }
        if((index==2021 && voices!=16) || (index==2615 && voices!=65))++missing;
    }
    printf("ARM64 mixer: %u base cues, %u rest records, %u alternate records, %u referenced PCM waves, %u failures\n",
        found,rests,variants,U(host.waves.size()),missing);
    printf("Auditions with finite onset %u, zero-volume quiet %u, other quiet windows %u, alternate rests %u\n",sounded,muted,quiet,alternateRests);
    if(missing || rests!=119 || found+rests!=host.cueCount() || variants!=959 || host.waves.size()!=769)return 1;
    struct Probe{U id,notes;};
    for(Probe item:std::array<Probe,9>{{{0,0},{612,2},{613,1},{753,4},{754,5},
                                        {813,5},{2485,5},{2504,4},{2505,4}}}){
        auto* seq=host.resolveCue(0x01000000|item.id,0);
        if(!seq || seq->notes.size()!=item.notes || (item.id==0 && seq->restKind!=4))return 2;
        if(item.id==813 && std::any_of(seq->notes.begin(),seq->notes.end(),
                                      [](const auto& note){return note.gain!=0;}))return 2;
    }
    puts("Bank decisions, dummy, muted sound, and adjacent CSEQ note counts verified");
    // Compare each restart with the very first samples. A previous tail
    // producing a nonzero peak cannot pass this comparison.
    for(U id:{1,426,568,613,625,753,890,891,1046,1047,2021,2485,2504,2505}){
        auto mixer=std::make_unique<port::Mixer>();
        auto* seq=host.resolveCue(0x01000000|id,0);
        if(!seq || seq->notes.empty())return 2;
        std::array<float,512> samples{};
        float peak=0;
        if(!mixer->start(7,*seq))return 3;
        for(int i=0;i<96;i++){
            samples.fill(0);
            mixer->render(samples.data(),256);
            for(float sample:samples){
                if(!std::isfinite(sample))return 4;
                peak=std::max(peak,std::abs(sample));
            }
        }
        if(id==426){
            std::array<float,4096> first{},repeated{};
            auto isolated=std::make_unique<port::Mixer>();
            if(!isolated->start(7,*seq))return 6;
            isolated->render(first.data(),2048);
            if(std::none_of(first.begin(),first.end(),[](float v){return std::abs(v)>1e-6f;}))return 7;
            for(int k=0;k<8;k++){
                if(!isolated->start(7,*seq))return 8;
                repeated.fill(0);
                isolated->render(repeated.data(),2048);
                if(first!=repeated)return 9;
            }
            puts("Eight same-owner restarts matched the first 2048 stereo frames");
        }
        printf("cue %u peak %.6f\n",id,peak);
        if(peak<1e-6f)return 5;
    }
#ifdef TERMINA_BOOT
    // Replay the overlapping one-shots from a Snowhead collision. Check
    // each voice separately so a loud hit cannot conceal a silent layer.
    constexpr U hit[]={64,117,2079,1192,1013};
    for(U focus=0;focus<std::size(hit);++focus){
        auto mix=std::make_unique<port::Mixer>();
        for(U i=0;i<std::size(hit);++i){
            auto* seq=host.resolveCue(0x01000000|hit[i],0);
            // The approaching emitter was at 3% gain when the collision began.
            float gain=hit[i]==1013?.0308769f:1.f;
            if(!seq || !mix->start(port::Mixer::sourceBase+1+i,*seq,1.f,gain))return 10;
        }
        mix->measuredOwner=port::Mixer::sourceBase+1+focus;
        int last=-1;
        for(int tick=0;tick<20;++tick){
            float out[3200]{};
            mix->measuredEnergy=0;
            mix->render(out,1600);
            if(!std::isfinite(mix->measuredEnergy))return 11;
            if(mix->measuredEnergy>1e-8)last=tick;
        }
        if(last<0 || (hit[focus]==1192 && last<16)){
            printf("Truncated Snowhead cue %u last audio tick %d\n",hit[focus],last);
            return 12;
        }
    }
    puts("Four Snowhead impact cues and quiet positional effect verified");
#endif
    return 0;
}
}
