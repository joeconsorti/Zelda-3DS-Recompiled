// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include "port/platform.hpp"
#include "joker_score.hpp"
namespace saria {
struct JokerAudio {
    // 109f14 also drives the game-side instrument sequencer at 10a068.
    // It owns input edges, song recognition, playback and the staff state.
    static constexpr U instrument=0x7cb2d0, noteCue=0x010007e5;
    U replyOwner{};
    static bool releaseNote(port::Platform& host){
        auto& note=host.instrument;
        if(note.held && !host.audio.mixer.releaseOwner(instrument))return false;
        note.held=note.pending=false;
        return true;
    }
    bool tickInstrument(port::Platform& host,Context& caller,const phone::Executable& exe,U frame,bool trace){
        if(!(host.ram.get(0x6b0a30)&1))return true;
        auto child=caller;
        constexpr U done=0xfffffff0;
        const U stack=caller.r[13]&~7u;
        child.r[13]=stack;
        child.r[14]=done;
        child.r[0]=instrument;
        const auto status=exe.run(&child,0x1117d0);
        caller.remaining=child.remaining;
        if(status!=bad_target || child.missing_target!=done || child.r[13]!=stack){
            printf("Instrument update failed frame=%u pc=%x status=%u svc=%x target=%x\n",
                   frame,child.fault_pc,status,child.svc,child.missing_target);
            return false;
        }
        const auto at=[&](U off){return host.ram.get(instrument+off);};
        const auto byte=[&](U off){return U(*host.ram.at(instrument+off,1));};
        if(trace && byte(0x23))
            printf("Instrument reply frame=%u step=%u note=%u\n",frame,byte(0x2a),byte(0x28));
        auto& note=host.instrument;
        if(!note.held)return true;
        if(!byte(0x18) || byte(0x18)==0xf0)return releaseNote(host);
        const bool echo=byte(0x23)!=0;
        const bool starting=note.pending;
        if(starting){
            // 12bc54 (live) and 11fb30 (playback) start the same tied
            // sequence. Variables 7 and 5 are supplied *after* the start.
            note.program=(byte(0x18)-1)&15;
            note.note=byte(echo?0x28:0x21)&63;
        }
        note.depth=byte(0x8a);
        if(!host.updateInstrument(instrument,noteCue,std::bit_cast<float>(at(4)),
                                  std::bit_cast<float>(at(8))))return false;
        if(trace && starting)
            printf("Instrument start frame=%u playback=%u program=%u note=%u pitch=%g gain=%g\n",
                   frame,echo,note.program,note.note,note.pitch,note.gain);
        return true;
    }
    // The two archives use the same 0x01xxxxxx IDs. Dispatch on the actual
    // archive player, never on the number alone. Preserve game-side selection
    // (day, scene, priority and script overrides) before this SDK boundary.
    static constexpr U streamPlayer=0x7cb49c, streamEngine=streamPlayer+0x3b4;
    struct Song { U player, volume; char name[120]; };
    static_assert(sizeof(Song)==128);
    std::array<Song,140> songs{};
    std::array<JokerScore,140> scores{};
    Wide streamBytes{};
    std::array<U,5> playing{},tickets{};
    std::array<float,5> gains{};
    std::array<bool,5> paused{};
    U sequenceStarts{},streamStarts{},streamStops{},serial{};
    bool bindStreams(port::Platform& host){
        Wide bytes{};
        const auto* table=saria_asset(&host.assets,"@audio/streams",&bytes);
        if(!table || bytes!=8+sizeof(songs) || memcmp(table,"JOKSTR01",8))return false;
        std::memcpy(songs.data(),table+8,sizeof(songs));
        for(const auto& s:songs)
            if(s.player>=5 || s.volume>127 || s.name[119] || strncmp(s.name,"stream/",7))return false;
        return true;
    }
    bool prepareScore(port::Platform& host,U index){
        if(index>=scores.size())return false;
        auto& score=scores[index];
        if(!score.music.notes.empty())return true;
        const auto& song=songs[index];
        char key[132];
        std::snprintf(key,sizeof(key),"@stream/%s",song.name);
        Wide size{};
        const auto* pcm=saria_asset(&host.assets,key,&size);
        if(score.load(pcm,size,song.volume,streaming,streamBytes,index))return true;
        printf("Invalid stream asset %s (%llu)\n",key,(unsigned long long)size);
        return false;
    }
    // Play_Init (1387b8) can request a stream before the cutscene starts.
    // The DSP handle at +4cc is absent with the native mixer. Keep the guest
    // pending ID, and use the decoded score for the 138878 readiness poll.
    // Only the later script cue starts playback. A rejected prepare leaves
    // the original no-pending sentinel, so silence cannot stall the scene.
    static constexpr U pendingScore=streamPlayer+0x968;
    bool preload(port::Platform& host,U id){
        if(host.ram.get(pendingScore)!=~0u)return false;
        if((id>>24)!=1 || !prepareScore(host,id&0xffffff)){
            host.lastAudioId=id;
            ++host.rejectedAudio;
            return false;
        }
        return host.ram.put(pendingScore,id);
    }
    bool prepared(port::Platform& host)const{
        const U id=host.ram.get(pendingScore), index=id&0xffffff;
        return id==~0u || ((id>>24)==1 && index<scores.size() && !scores[index].music.notes.empty());
    }
    bool playPreload(port::Platform& host,U frame){
        const U id=host.ram.get(pendingScore);
        if(id==~0u)return false;
        const bool ready=prepared(host);
        host.ram.put(pendingScore,~0u);
        if(!ready || !startStream(host,0,id,frame,0)){
            host.lastAudioId=id;
            ++host.rejectedAudio;
            return false;
        }
        // Mirror 1b39a0..1b3a04: active primary channel, unity gain,
        // no outstanding ramp. The regular stream tick owns it from here.
        auto& ram=host.ram;
        constexpr U row=streamPlayer+0x4fc, one=std::bit_cast<U>(1.f);
        ram.put(row,2);ram.put(row+4,2);ram.put(row+8,id);
        ram.put(row+12,one);ram.put(row+16,one);ram.put(row+20,one);
        ram.put(row+28,0);ram.put(row+36,one);ram.put(row+40,one);
        return true;
    }
    bool startStream(port::Platform& host,U slot,U id,U frame,U fade){
        const U index=id&0xffffff;
        if(slot>=playing.size() || !prepareScore(host,index))return false;
        auto& mixer=host.audio.mixer;
        if(!mixer.start(port::Mixer::musicBase+slot*4,scores[index].music))return false;
        gains[slot]=1;paused[slot]=false;
        playing[slot]=id;
        tickets[slot]=mixer.issued();
        ++streamStarts;
        printf("Music start frame=%u slot=%u id=%u fade=%u file=%s\n",frame,slot,index,fade,songs[index].name);
        return true;
    }
    bool start(port::Platform& host,Context& c,U frame){
        auto& r=c.r;
        const U handle=r[1],id=r[2],index=id&0xffffff;
        if(!sequence || !host.ram.at(handle,4))return false;
        auto decline=[&](){
#ifdef TERMINA_SESSION
            host.lastAudioId=id;
            ++host.rejectedAudio;
            r[0]=3; // existing SDK StartResult for unavailable cue
            return true;
#else
            return false;
#endif
        };
        // 0x198de0 requires type 1 and a valid row. 0x5d2294 and
        // 0x5d27d0 return StartResult 2 (sentinel) or 3 (absent row).
        // A rejected request is not a host failure. During the dream the
        // music player submits zero after stopping a track. Keep the fade
        // intact and never alias this request to archive ID 0x01000000.
        if(r[0]!=engine && r[0]!=streamEngine)return false;
        if(r[0]==streamEngine){
            const U offset=handle-(streamPlayer+0x4cc);
            if(offset%4 || offset/4>=playing.size())return false;
        }
        const U count=r[0]==engine?host.cueCount():U(songs.size());
        if(id>>24!=1 || index>=count){
            r[0]=id==~0u?2u:3u;
            printf("Archive declined frame=%u id=%x caller=%x result=%u\n",frame,id,r[14],r[0]);
            return true;
        }
        if(r[0]==engine){
            if(id==noteCue && handle==instrument){
                // Let the controller finish writing pitch, gain and program
                // before starting the shared native instrument voice.
                if(host.instrument.held && !host.instrument.pending && !releaseNote(host))return false;
                host.instrument.pending=host.instrument.held=true;
                r[0]=0;
                return true;
            }
            if(host.fairyStarts.repeated(id,host.submitted)){
                ++host.mergedFairyStarts;
                r[0]=0;
                return true;
            }
            // The SDK handle can be reused while the previous one-shot
            // finishes. A separate owner keeps repeated cues independent.
            U owner=0xf9000000u|(++serial&0xffffff);
            // 60548c selects the form arrangement. 5a98b8 saves it in
            // r5, then 5a9924 writes it to sequence variable 7. This
            // branch mutes live keys during the arranged song reply.
            const bool arrangement=r[14]==0x5a9914 && index>=2618 && index<=2630;
            const int preset=arrangement ? int(r[5]) : -1;
            if(arrangement && r[5]>=5)return false;
            if(!host.playCue(id,owner,preset))return decline();
            if(arrangement){
                replyOwner=owner;
                printf("Instrument arrangement frame=%u id=%u preset=%d\n",frame,index,preset);
            }
            ++sequenceStarts;
            printf("Archive cue frame=%u id=%u handle=%x caller=%x\n",frame,index,handle,r[14]);
        }else if(r[0]==streamEngine){
            const U offset=handle-(streamPlayer+0x4cc), slot=offset/4;
            const U fade=r[14]==0x1dc74c && r[11]<=3600?r[11]:0;
            if(!startStream(host,slot,id,frame,fade))return decline();
        }else return false;
        r[0]=0; // SoundStartable::StartResult success
        return true;
    }
    bool stop(port::Platform& host,Context& c,U frame){
        auto& r=c.r;
        U slot=r[4];
        if(r[8]!=streamPlayer || slot>=playing.size() || r[5]!=streamPlayer+48*slot || r[9]!=0)return false;
        // Reproduce the replaced STR r9,[r5,#0x4fc]! exactly.
        r[5]+=0x4fc;
        if(!host.ram.put(r[5],r[9]))return false;
        if(playing[slot]){
            const U ticks=std::clamp(std::bit_cast<int32_t>(r[2]),0,3600);
            if(!host.audio.mixer.musicControl(slot,true,false,ticks))return false;
            printf("Music stop frame=%u slot=%u id=%u ticks=%u\n",frame,slot,playing[slot]&0xffffff,ticks);
            playing[slot]=0;
            ++streamStops;
        }
        return true;
    }
    // The normal StreamMgr tick at 112468 requires a DSP player. When
    // native playback ends, run the original retirement and queued start
    // functions on the game thread. The guest resolves day and scene.
    bool finishStream(port::Platform& host,Context& caller,const phone::Executable& exe,U i){
        auto& ram=host.ram;
        auto invoke=[&](U entry,U slot,U value,U mode,U fade){
            Context child=caller;
            constexpr U done=0xfffffff0;
            if(child.r[13]<8)return false;
            const U stack=(child.r[13]-8)&~7u;
            if(!ram.at(stack,8))return false;
            child.r[13]=stack;child.r[14]=done;
            child.r[0]=streamPlayer;child.r[1]=slot;child.r[2]=value;child.r[3]=mode;
            ram.put(stack,fade);ram.put(stack+4,0);
            const auto status=exe.run(&child,entry);
            caller.remaining=child.remaining;
            return status==bad_target && child.missing_target==done && child.r[13]==stack;
        };
        const U row=streamPlayer+0x4fc+i*48;
        if(!invoke(0x1dc0e0,i,0,1,0))return false;
        // 112674..1126ec passes the pending request through the normal
        // day selector when the auxiliary channel has ended.
        constexpr U queue=0x7ce45c;
        if(i!=3 || ram.get(row+8)!=~0u || *ram.at(queue+0x1c,1)!=1)return true;
        const U request=ram.get(queue+0x20);
        if(request>>24!=1)return true;
        if(!invoke(0x1dc1c0,0,request,0,15))return false;
        if(*ram.at(streamPlayer+0x978,1)==1){
            // Preserve the reduced-volume branch at 112800 as well.
            ram.put(streamPlayer+0x510,std::bit_cast<U>(1.f));
            ram.put(streamPlayer+0x50c,std::bit_cast<U>(.2f));
            ram.put(streamPlayer+0x518,0);
        }
        *ram.at(queue+0x1c,1)=0;
        return true;
    }
    // MM's music update at 112510 walks five 48-byte records. Like
    // OoT's updateMusic, advance the game's counters on the producer and
    // publish changed levels to the same mixer. Never advance a ramp on
    // interpolated frames or apply a second fade in the callback.
    bool updateStreams(port::Platform& host,Context* caller=nullptr,const phone::Executable* exe=nullptr){
        auto& mixer=host.audio.mixer;
        auto& ram=host.ram;
        for(U i=0;i<playing.size();++i){
            if(!playing[i])continue;
            const U row=streamPlayer+0x4fc+48*i;
            if(!ram.at(row,48))return false;
            if(!mixer.musicActive(i,tickets[i])){
                if(ram.get(row+8)==playing[i]){
                    if(caller && exe && !ram.get(streamPlayer+0x4cc+i*4)){
                        if(!finishStream(host,*caller,*exe,i))return false;
                        continue;
                    }
                    ram.put(row,0);ram.put(row+8,~0u);
                }
                playing[i]=0;
                continue;
            }
            if(ram.get(row+8)!=playing[i])continue;
            U state=ram.get(row);
            float level=std::bit_cast<float>(ram.get(row+16));
            if(!std::isfinite(level))return false;
            auto* changing=ram.at(row+44,1);
            if(state==1 || state==3 || *changing==1){
                const U count=ram.get(row+28);
                const float delta=std::bit_cast<float>(ram.get(row+12));
                if(!std::isfinite(delta))return false;
                level+=delta;
                if(level>1 || level<0 || count<=1){
                    level=std::clamp(level,.00001f,1.f);
                    state=ram.get(row+4);
                    ram.put(row,state);
                    ram.put(row+28,0);
                    *changing=0;
                }else ram.put(row+28,count-1);
                ram.put(row+16,std::bit_cast<U>(level));
            }
            if(!state){
                if(!mixer.musicControl(i,true,false,0))return false;
                playing[i]=0;++streamStops;ram.put(row+8,~0u);
                continue;
            }
            const bool suspend=state==4 || level==0;
            if(paused[i]!=suspend){
                if(!mixer.musicControl(i,false,suspend,0))return false;
                paused[i]=suspend;
            }
            if(gains[i]!=level){
                if(!mixer.musicLevels(i,level,1,1))return false;
                gains[i]=level;
            }
        }
        return true;
    }
    bool current(port::Platform& host,Context& c){
        const U slot=c.r[1];
        if(c.r[0]!=streamPlayer || slot>=playing.size())return false;
        // A query may precede the producer tick. Leave the ticket intact
        // until finishStream has retired the matching guest record.
        c.r[0]=playing[slot] && host.audio.mixer.musicActive(slot,tickets[slot])
            ?playing[slot]:~0u;
        return true;
    }
    static constexpr U player=0x7cdd68;
    const unsigned char* sequence{};
    const unsigned char* streaming{};
    U infoBuffer{},infoSize{},infoOffset{};
    static constexpr U archive=player+0x39c,reader=archive+0x13c,engine=player+0x530;
    // Keep the compiled archive reader for variable-length CSAR options.
    // The guest keeps INFO only. Sample payloads remain in the native pack.
    bool attachInfo(port::Platform& host,Context& c,const phone::Executable& exe){
        if(!sequence || !infoSize || infoBuffer)return false;
        auto& ram=host.ram;
        bool failed=false;
        auto invoke=[&](U entry,U a,U b,U align,U arg3=0){
            auto child=c;
            child.r[13]-=16;
            ram.put(child.r[13],0);ram.put(child.r[13]+4,0);
            child.r[0]=a;child.r[1]=b;child.r[2]=align;child.r[3]=arg3;
            child.r[14]=0xfffffff0;
            auto result=exe.run(&child,entry);
            c.remaining=child.remaining;
            if(result!=bad_target || child.missing_target!=0xfffffff0 || child.r[13]!=c.r[13]-16){
                failed=true;
                printf("Archive function %x failed pc=%x rc=%u svc=%x\n",entry,child.fault_pc,result,child.svc);
                return U(0);
            }
            return child.r[0];
        };
        // Same allocator, alignment, buffer and reader used at 135bcc,
        // 135bd4 and 15574c. No virtual file or DSP thread is created.
        infoBuffer=invoke(0x13cb60,ram.get(player),infoSize,4);
        if(failed || !infoBuffer || !ram.at(infoBuffer,infoSize))return false;
        std::memcpy(ram.at(infoBuffer,infoSize),sequence+infoOffset,infoSize);
        ram.put(player+0x69c,infoBuffer);
        std::memcpy(ram.at(reader,64),sequence,64);
        invoke(0x1667e4,reader,infoBuffer,0);
        if(ram.get(reader+0x3c)!=infoBuffer+8)return false;
        ram.put(archive+4,reader);
        ram.put(engine+4,archive);
        // Reuse the title's archive player constructor from 16548c.
        // A sound ID selects a player, whose lists are inspected before
        // the high-level sound request even reaches the mixer.
        U required=invoke(0x15a7bc,engine,archive,0);
        if(failed || !required || required>0x1000000)return false;
        U capacity=(required+31)&~31u;
        U pool=invoke(0x13cb60,ram.get(player),capacity,32);
        if(!pool || pool%32 || !ram.at(pool,capacity))return false;
        ram.put(player+0x6a4,pool);
        U cursor=c.r[13]-8;
        ram.put(cursor,pool);
        if(invoke(0x17c1b0,engine,archive,cursor,pool+capacity)!=1 ||
           ram.get(cursor)>pool+capacity || ram.get(engine+0x18)!=10 ||
           ram.get(engine+0x1c)!=pool)return false;
        for(U k=0;k<10;++k){
            U head=pool+92*k+4;
            if(ram.get(head)!=head || ram.get(head+4)!=head)return false;
        }
        constexpr U owner=0x7cbe1c;
        U storage=invoke(0x13cb60,ram.get(player),0x2000,32);
        if(!storage || !ram.at(storage,0x2000))return false;
        invoke(0x140600,player+0x66c,storage,0x2000);
        if(!(ram.get(0x6b0a40)&1)){
            invoke(0x1e1108,owner,0,0);
            *ram.at(0x6b0a40,1)=1;
        }
        invoke(0x13b664,owner,engine,archive,player+0x66c);
        if(failed || ram.get(owner+0xa8)!=engine)return false;
        printf("Bound 10 player lists and 24 sound sources, pool %u bytes\n",capacity);
        printf("Bound %u INFO bytes to the compiled sound reader\n",infoSize);
        return true;
    }
    const unsigned char* groups{};
    U changes{};
    // 1458c4 checks the current group and launches 15a330 for an async
    // request. Sample conversion and file resolution already ran offline.
    // Resolve explicit cue dependencies before publishing a completed load.
    bool select(port::Platform& host,U owner,U group,U async){
        auto& ram=host.ram;
        if(!groups || owner!=player || async>1 || !ram.at(player,0x6ee))return false;
        if(group==~0u || ram.get(player+0x6ac)==group ||
           (group==0x06000016 && !*ram.at(player+0x6ed,1)))return true;
        if(group<0x06000000 || group>=0x06000019)return false;
        U entry[34];
        std::memcpy(entry,groups+8+(group&255)*sizeof(entry),sizeof(entry));
        if(!entry[0] || entry[0]>64 || entry[1]>32)return false;
        for(U i=0;i<entry[1];++i){
            U cue=entry[2+i];
            if(cue<0x01000000 || cue-0x01000000>=host.cueCount() || !host.resolveCue(cue,0))return false;
        }
        ram.put(player+0x6ac,group);
        *ram.at(player+0x6d4,1)=0;
        *ram.at(player+0x6d5,1)=0;
        ++changes;
        printf("Sound group %x ready (%u files, %u direct cues)\n",group,entry[0],entry[1]);
        return true;
    }
    bool open(port::Platform& host, Context& c){
        auto& ram=host.ram;
        const auto& r=c.r;
        if(r[0]!=player || r[1]!=0x72f8c4 || r[14]!=0x11eeec ||
           !host.mounted || !host.jokerSound || sequence || !ram.at(player,0x6ee))return false;
        auto archive=[&](const char* name,U count){
            Wide size{};
            auto* raw=saria_asset(&host.assets,name,&size);
            port::SoundBlocks blocks{};
            if(!port::validSoundArchive(raw,size,&blocks,0x02030200) ||
               blocks.info+8>blocks.files)return (const unsigned char*)nullptr;
            U offset{},entries{};
            std::memcpy(&offset,raw+blocks.info+4,4);
            if(offset>blocks.files-blocks.info-4)return (const unsigned char*)nullptr;
            std::memcpy(&entries,raw+blocks.info+offset,4);
            return entries==count?raw:nullptr;
        };
        auto* sounds=archive("sound/sequence/JokerSound.bcsar",host.cueCount());
        if(!sounds)return false;
        std::memcpy(&infoOffset,sounds+36,4);
        std::memcpy(&infoSize,sounds+40,4);
        if(infoOffset!=0x31180 || infoSize!=0x48080 || memcmp(sounds+infoOffset,"INFO",4))return false;
        auto* streams=archive("sound/streaming/JokerStreaming.bcsar",140);
        Wide size{};
        auto* policies=saria_asset(&host.assets,"@audio/sources",&size);
        if(!sounds || !streams || !bindStreams(host) || !policies || size!=host.cueCount()*sizeof(port::Platform::SourcePolicy))return false;
        auto* selectors=saria_asset(&host.assets,"@audio/selectors",&size);
        if(!selectors || size!=host.cueCount() || !host.openAudio())return false;
        groups=saria_asset(&host.assets,"@audio/groups",&size);
        if(!groups || size!=8+25*34*4 || std::memcmp(groups,"JOKGRP01",8))return false;
        host.sourcePolicies=policies;
        host.selectors=selectors;
        sequence=sounds;streaming=streams;
        std::memcpy(&streamBytes,streams+12,sizeof(U));
        // Preserve the MM owner and initial gains, gates and invalid IDs
        // at 135a78, 135d9c and 135e7c. No emulated DSP object addresses.
        ram.put(player,r[1]);
        ram.put(player+0x6ac,~0u);
        ram.put(player+0x6d8,0x3f800000);
        ram.put(player+0x6dc,0);
        ram.put(player+0x6e4,0x3f800000);
        ram.put(player+0x6e8,~0u);
        for(U offset:{0x6d4,0x6d5,0x6ec,0x6ed})*ram.at(player+offset,1)=0;
        if(!select(host,player,0x06000001,0))return false;
        printf("Opened JokerSound and JokerStreaming, %u sequences and 140 stream entries\n",host.cueCount());
        return true;
    }
};
}
