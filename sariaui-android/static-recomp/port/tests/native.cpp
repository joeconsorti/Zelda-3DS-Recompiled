// SPDX-License-Identifier: GPL-2.0-or-later
#include "../platform.hpp"
#include "../plus_pointer.hpp"
#include "../pack_pages.hpp"
#include "../controls.hpp"
#include "oot3d/textbox_layout.h"
#include "oot3d/control_swap.h"
#include "../render/geometry.hpp"
#include "../render/images.hpp"
#include "../render/sampled.hpp"
#include "../textures.hpp"
#include <cassert>
#include <cmath>
#include <unistd.h>
#include <fcntl.h>
#include <sys/stat.h>
using namespace saria;
using namespace saria::port;
struct MockStream {
    static inline unsigned starts{},closes{};
    static inline bool available=true,active{},pauseOk=true,unplugged{};
    static inline std::atomic_bool* error{};
    bool start(Mixer&,std::atomic_bool& failed){
        assert(!active);
        ++starts;
        if(!available)return false;
        error=&failed;
        active=true;
        return true;
    }
    bool disconnected()const{assert(active);return unplugged;}
    bool pause(bool){assert(active);return pauseOk;}
    void close(){assert(active);++closes;active=false;error=nullptr;}
};
static void audioRecovery(){
    Playback<MockStream> audio;
    using Mock=MockStream;
    assert(audio.open() && audio.open() && Mock::starts==1);
    const int16_t pcm[]={0,1024,2048,3072,4096,5120,6144};
    assert(audio.mixer.play(1,{pcm,7,48000,1,0,true}));
    float out[2];
    audio.mixer.render(out,1);
    assert(out[0]==0);
    // Disconnect on the callback thread. No stream operation there.
    std::thread signal([]{Mock::error->store(true);});
    signal.join();
    assert(Mock::closes==0);
    Mock::available=false;
    for(unsigned i=0;i<15;++i){
        for(unsigned j=0;j<24;++j)assert(audio.mixer.stop(2));
        audio.service();
    }
    assert(Mock::starts==2 && Mock::closes==1 && !Mock::active);
    Mock::available=true;
    audio.service();
    assert(Mock::starts==3 && Mock::active);
    audio.mixer.render(out,1);
    assert(out[0]==pcm[(1+15*1600)%7]/32768.f);
    audio.pause(true);
    Mock::error->store(true);
    audio.service();
    assert(Mock::starts==3 && Mock::closes==1);
    audio.pause(false);
    assert(Mock::starts==4 && Mock::closes==2);
    audio.mixer.render(out,1);
    assert(out[0]==pcm[(2+15*1600)%7]/32768.f);
    Mock::pauseOk=false;
    audio.pause(true);
    assert(!Mock::active);
    audio.pause(false);
    assert(Mock::active && Mock::starts==5);
    // A route status change can be visible before the error callback.
    Mock::unplugged=true;
    audio.service();
    assert(Mock::starts==6 && Mock::closes==4 && Mock::active);
    Mock::unplugged=false;
    audio.mixer.render(out,1);
    assert(out[0]==pcm[(3+15*1600)%7]/32768.f);
    audio.close();
    audio.service();
    assert(!Mock::active && Mock::closes==5);
    std::puts("Output disconnect, retry, queue draining, music position and resume passed");
}
static void roomImpulse(){
    constexpr int16_t sample=16384;
    Sequence cue{{{0,1,{&sample,1,48000,1},1,1,1}},{},1};
    cue.notes[0].reverbSend=1;
    Mixer mixer;
    ReverbSettings room{60,4000,100,.5f,.4f,.6f,.4f};
    // The independent early tap is twelve source blocks at 48 kHz.
    constexpr int first=2815;
    std::vector<float> pcm(2*(first+2));
    assert(mixer.setReverb(room) && mixer.start(1,cue));
    mixer.render(pcm.data(),137);
    mixer.render(pcm.data()+274,first-137);
    assert(!pcm[0] && pcm[1]==.5f);
    assert(std::all_of(pcm.begin()+2,pcm.begin()+2*first,[](float x){return x==0;}));
    mixer.render(pcm.data()+2*first,2);
    // The installed early gain is truncated to 76/128. The left
    // channel stays quiet throughout the independent right return.
    assert(!pcm[2*first] && pcm[2*first+1]==.5f*76/128);
    // Clearing and reinstalling the effect must silence the old tail.
    assert(mixer.setReverb({}) && mixer.setReverb(room));
    mixer.render(pcm.data(),first+2);
    assert(std::all_of(pcm.begin(),pcm.end(),[](float x){return x==0;}));
}


static void delayBus(){
    constexpr int16_t impulse=16384;
    Sequence cue{{{0,1,{&impulse,1,48000,1},1,-1,1}},{},1};
    auto& note=cue.notes.front();
    note.delaySend=.5f;
    Mixer mixer;
    assert(!mixer.setDelay(1001,0,0) && !mixer.setDelay(0,-1,0));
    assert(!mixer.setDelay(2,NAN,0) && !mixer.setDelay(1,0,INFINITY));
    assert(mixer.setDelay(1,.5f,0) && mixer.start(1,cue));
    float output[1024];
    mixer.render(output,19);
    mixer.render(output+38,493);
    assert(output[0]==.5f && output[96]==.25f && output[192]==-.125f);
    for(int i=0;i<512;++i){
        assert(!output[2*i+1]);
        if(i%48)assert(!output[2*i]);
    }
    // At half volume only the delayed taps change. Muting the return
    // must advance the line, even across a change of callback size.
    mixer.setEchoLevel(.5f);
    assert(mixer.setDelay(0,0,0) && mixer.setDelay(1,.5f,0) && mixer.start(1,cue));
    mixer.render(output,97);
    assert(output[0]==.5f && output[96]==.125f && output[192]==-.0625f);
    mixer.setEchoLevel(0);
    mixer.render(output,48);
    assert(std::all_of(output,output+96,[](float x){return x==0;}));
    mixer.setEchoLevel(1);
    mixer.render(output,48);
    assert(output[94]==-.03125f);
    // Disabling the bus discards its old tail. An unsent voice stays dry.
    note.delaySend=0;
    assert(mixer.setDelay(0,0,0) && mixer.setDelay(1,.5f,0) && mixer.start(1,cue));
    mixer.render(output,512);
    assert(output[0]==.5f);
    for(int i=1;i<1024;++i)assert(!output[i]);
    // The application updates the same effect structure when changing rooms.
    Platform p;
    Context ctx{};
    constexpr U addr=0x905000;
    ctx.svc=InstallEffect;ctx.r[0]=1;ctx.r[1]=addr;
    assert(p.ram.put(addr,0x4ec3b0) && p.ram.put(addr+4,1));
    assert(p.ram.put(addr+8,0) && p.ram.put(addr+12,0x3f000000));
    assert(p.dispatch(ctx) && p.updateDelay());
    auto& m=p.audio.mixer;
    const auto issued=m.issued();
    assert(p.updateDelay() && m.issued()==issued);
    note.delaySend=1;
    assert(m.start(1,cue));
    m.render(output,512);
    // One and two title blocks round to 235 and 469 mixer frames.
    assert(!output[96] && output[470]==.25f && output[472]==.125f);
    assert(p.ram.put(addr+4,10) && p.updateDelay() && m.start(1,cue));
    m.render(output,512);
    assert(!output[470] && output[938]==.25f);
    ctx.svc=RemoveEffect;ctx.r[0]=1;
    assert(p.dispatch(ctx) && p.updateDelay() && m.start(1,cue));
    m.render(output,512);
    assert(output[0]==.5f && !output[938]);
    std::puts("Stereo delay, dry routes, damping, feedback, preset changes and removal passed");
}
static void audio() {
    Mixer m;
    alignas(4) unsigned char packed[34]={'S','A','R','P','C','M','0','1',1,0,0,0,0x80,0xbb,0,0,1};
    packed[33]=0x40;
    assert(!m.playPacked(1,packed,33));
    assert(m.playPacked(1,packed,34));
    float first[2];m.render(first,1);
    assert(first[0]==.5f && first[1]==.5f);
    const int16_t pcm[]={0,16384,-16384};
    float dst[16];
    Clip c{pcm,3,24000,1,1,true};
    assert(m.play(1,c));
    m.render(dst,8);
    const float expected[]={0,.25,.5,0,-.5,0,.5,0};
    for(int i=0;i<8;++i)assert(dst[2*i]==expected[i] && dst[2*i+1]==expected[i]);
    assert(m.stop(1));
    m.render(dst,8);
    for(auto sample:dst)assert(sample==0);
    assert(!m.play(1,c,NAN));
    assert(!m.play(2,{}));
    c.loopStart=3;
    assert(!m.play(1,c));
    const int16_t stereo[]={16384,-16384};
    assert(m.play(2,{stereo,1,48000,2},4));
    m.render(dst,8);
    assert(dst[0]==1 && dst[1]==-1 && dst[2]==0);
    for(unsigned i=1;i<=256;++i)assert(m.stop(i));
    assert(!m.stop(1));
    m.render(dst,1);
    assert(m.play(3,{pcm,3,48000,1},1,1));
    m.render(dst,2);
    assert(!dst[2] && dst[3]==.5);
}
static void sequences(){
    Mixer mixer;
    const int16_t sample=16384;
    Sequence cue{{{2,2,{&sample,1,48000,1,0,true},1.f,0,1}},{},3,1,5};
    assert(mixer.start(0x101,cue));
    float pcm[20]{};
    mixer.render(pcm,3);
    mixer.render(pcm+6,7);
    for(int i=0;i<10;++i){
        float expected=(i==2 || i==3 || i==6 || i==7)?.5f:0;
        assert(pcm[2*i]==expected && pcm[2*i+1]==expected);
    }
    assert(mixer.stopGroup(3));
    mixer.render(pcm,10);
    for(float f:pcm)assert(f==0);
    Sequence finite{{{0,2,{&sample,1,48000,1,0,true},1.f,0,1}},{},3};
    finite.scoreFrames=9;
    assert(mixer.start(Mixer::sourceBase,finite));
    const auto ticket=mixer.issued();
    mixer.render(pcm,8);
    assert(mixer.sourceActive(0,ticket) && pcm[0]==.5f && pcm[14]==0);
    mixer.render(pcm,1);
    assert(!mixer.sourceActive(0,ticket) && pcm[0]==0);
    finite.scoreFrames=1;
    assert(mixer.start(Mixer::sourceBase,finite));
    mixer.render(pcm,1);
    assert(mixer.sourceActive(0,mixer.issued()));
    mixer.render(pcm,1);
    assert(!mixer.sourceActive(0,mixer.issued()));
    Sequence fade{{{0,6,{&sample,1,48000,1,0,true},0.f,0,1,1.f,1.f,4,2}},{},3};
    assert(mixer.start(0x101,fade));
    mixer.render(pcm,2);mixer.render(pcm+4,4);
    assert(pcm[0]==0 && pcm[1]==0 && pcm[2]==.0625f && pcm[3]==.125f);
    assert(pcm[4]==0 && pcm[5]==.25f && pcm[10]==0 && pcm[11]==.5f);
}
extern "C" int convertTexture(const unsigned char*,U,U,U,U,char*,unsigned char*);
static void textures(){
    static_assert(samplerWrap(3,3)==0x500);
    static_assert(samplerWrap(0,2)==0x200);
    static_assert(samplerWrap(2,1)==0xc00);
    static_assert(samplerWrap(2,2)==0);
    unsigned char source[128]{},pixels[256]{};
    char name[64]{};
    source[0]=0x4f;source[1]=0x82;
    assert(!convertTexture(source,127,8,8,0x80336752,name,pixels));
    assert(convertTexture(source,128,8,8,0x80336752,name,pixels));
    assert(pixels[0]==136 && pixels[1]==34 && pixels[2]==68 && pixels[3]==255);
    assert(!std::strncmp(name,"@rgba/80336752/8x8/",19));
    assert(!textureBytes(0,8,0x675a) && !textureBytes(2048,8,0x675a));
    std::memset(source,0,sizeof(source));
    assert(convertTexture(source,32,8,8,0x675a,name,pixels));
    for(int i=0;i<64;++i)assert(pixels[4*i]==2 && pixels[4*i+3]==255);
    source[0]=0xf0;
    assert(convertTexture(source,64,8,8,0x675b,name,pixels));
    assert(!pixels[3] && pixels[35]==255);
}
static void channelControl(){
    Mixer m;
    constexpr int16_t samples[]={0,8192,16384,24576};
    Sequence layer{{{0,UINT32_MAX,{samples,4,48000,1,0,true},1.f,0,1}},{},9};
    assert(!m.stopOwner(0) && !m.setPitch(1,NAN) && !m.start(1,layer,0));
    assert(m.start(17,layer));
    float pcm[16];
    m.render(pcm,4);
    assert(pcm[0]==0 && pcm[2]==.25f && pcm[4]==.5f && pcm[6]==.75f);
    assert(m.setPitch(17,2));
    m.render(pcm,4);
    assert(pcm[0]==0 && pcm[2]==.5f && pcm[4]==0 && pcm[6]==.5f);
    assert(m.start(18,layer,.5f) && m.stopOwner(17));
    m.render(pcm,4);
    assert(pcm[0]==0 && pcm[2]==.125f && pcm[4]==.25f && pcm[6]==.375f);
    assert(m.stopOwner(18));
    m.render(pcm,8);
    for(float n:pcm)assert(n==0);
}

static void birdRest(){
    constexpr int16_t sample=16384;
    Sequence bird{{{500,1,{&sample,1,48000,1},1,0,1}},{},9,0,1000,{0}};
    Sequence pulse{{{100,1,{&sample,1,48000,1},1,0,1}},{},8};
    auto firstCall=[&](U spacing,U chunk){
        Mixer m;
        assert(m.start(10,bird,1,.5f,spacing));
        assert(m.start(11,pulse));
        float pcm[2*512];
        for(U time=0;time<130000;time+=chunk){
            m.render(pcm,chunk);
            for(U i=0;i<chunk;++i){
                if(time+i==100){assert(pcm[2*i]==.5f);continue;}
                if(pcm[2*i]){
                    assert(pcm[2*i]==.25f && pcm[2*i+1]==.25f);
                    return time+i;
                }
            }
        }
        std::abort();
    };
    const U base=firstCall(0,192);
    assert(base>=90*500 && base<=127*500 && base%500==0);
    assert(firstCall(0,511)==base && firstCall(48,73)==base+48*500);
}
static void sourceFeedback(){
    Mixer m;
    constexpr U owner=Mixer::sourceBase+31;
    constexpr int16_t samples[]={16384,16384,16384,16384};
    Sequence once{{{0,UINT32_MAX,{samples,4,48000,1},1,0,1}},{},2};
    assert(m.start(owner,once));
    U ticket=m.issued();
    assert(m.sourceActive(31,ticket));
    float out[32];
    m.render(out,1);
    // The note list is finished but its one-shot voice is still playing.
    assert(m.sourceActive(31,ticket) && out[0]==.5f);
    assert(m.sourceLevels(owner,1,.5f,-1));
    m.render(out,1);
    assert(out[0]==.25f && !out[1]);
    assert(m.sourceLevels(owner,1,1,1));
    m.render(out,2);
    assert(out[1]==.5f && !out[0] && !m.sourceActive(31,ticket));
    assert(m.start(owner,once));
    ticket=m.issued();
    assert(m.sourceActive(31,ticket));
    assert(m.stopGroup(2));
    m.render(out,4);
    assert(!m.sourceActive(31,ticket));
    for(U i=0;i<8;++i)assert(!out[i]);
    assert(!m.sourceLevels(owner,NAN,1,0) && !m.sourceLevels(owner,1,1,INFINITY));
}
static void fieldTransitions(){
    // One identifying sample, then three silent frames per part. A mode
    // change during a rest must wait for the same boundary in any buffer size.
    FieldScore score{};
    Sequence seq[22];
    int16_t pcm[22];
    Mixer m;
    assert(!m.startField(1,score,true,1));
    for(U i=0;i<22;++i){
        pcm[i]=int16_t((i+1)*1024);
        seq[i].group=8;
        seq[i].notes.push_back({0,1,{&pcm[i],1,48000,1},1,0,1});
        score.parts[i]={&seq[i],4};
    }
    float block[64];
    assert(m.startField(1,score,true,1));
    m.render(block,2);
    assert(block[0]==1.f/32 && !block[2]);
    assert(!m.fieldMode(1,3) && m.fieldMode(1,1));
    m.render(block,11);
    assert(!block[0] && !block[2] && block[4]==14.f/32);
    assert(block[12]>=15.f/32 && block[12]<=18.f/32);
    assert(block[20]>=15.f/32 && block[20]<=18.f/32 && block[20]!=block[12]);
    assert(m.fieldMode(1,2));
    m.render(block,8);
    assert(block[6]==19.f/32 && block[14]>=20.f/32 && block[14]<=22.f/32);
    assert(m.fieldMode(1,0));
    m.render(block,4);
    assert(block[6]>=3.f/32 && block[6]<=13.f/32);
    assert(m.startField(1,score,false,2));
    m.render(block,2);
    assert(block[0]==2.f/32);
    assert(m.stopGroup(8));
    m.render(block,32);
    for(float sample:block)assert(!sample);
}
static void preparedAudio(const char* path){
    int fd=open(path,O_RDONLY);
    struct stat st{};
    assert(fd>=0 && !fstat(fd,&st) && st.st_size>0);
    auto* data=mmap(nullptr,st.st_size,PROT_READ,MAP_PRIVATE,fd,0);
    close(fd);
    assert(data!=MAP_FAILED);
    {
        Platform p;
        assert(saria_open_assets(&p.assets,data,st.st_size));
        auto mix=[&](U blocks){
            float peak=0,pcm[3200];
            for(U i=0;i<blocks;++i){
                p.audio.mixer.render(pcm,1600);
                for(float x:pcm){
                    assert(std::isfinite(x));
                    peak=std::max(peak,std::abs(x));
                }
            }
            return peak;
        };
        for(U ch:{0u,14u,15u}){
            assert(p.natureCommand(StartNature,ch,0,0) && p.updateNature());
            assert(mix(1)==0);
            if(ch==14)assert(p.natureCommand(SetNature,ch,4,63));
            assert(p.natureCommand(SetNature,ch,1,1) && p.updateNature());
            float peak=mix(90);
            assert(peak>0 && mix(20)>0);
            if(ch==0)for(U profile:{1u,2u}){
                assert(p.natureCommand(SetNature,ch,2,profile) && p.updateNature());
                assert(mix(25)>0);
            }
            if(ch==15){
                assert(p.natureCommand(SetNature,ch,0,0) && p.updateNature());
                assert(p.weatherStrikes==1 && mix(20)>0);
            }
            assert(p.natureCommand(StopNature,0,0,0) && mix(2)==0);
            std::printf("Weather channel %u peak %.4f, stop passed\n",ch,peak);
        }
        assert(!p.missingCues && p.weatherStarts==5);
        auto request=[&](U svc,U a,U b,U d){
            Context c{};
            c.svc=svc;c.r[0]=a;c.r[1]=b;c.r[2]=d;
            assert(p.dispatch(c));
            if(svc==PlayCue)assert(!c.r[0]);
            return c.r[0];
        };
        for(U species=0;species<18;++species){
            const U ch=species%12+1;
            request(StartNature,ch,0,0);
            request(SetNature,ch,2,species);
            request(SetNature,ch,3,48);
            request(SetNature,ch,4,3);
            request(SetNature,ch,5,32);
            assert(p.updateNature() && !mix(1));
            request(SetNature,ch,1,1);
            assert(p.updateNature() && p.nature[ch].playing);
            request(SetNature,ch,1,1);
            assert(!p.nature[ch].dirty);
            assert(p.nature[ch].layers==(species==12?3u:species==17?2u:4u));
            assert(mix(600)>0);
            request(SetNature,ch,1,0);
            assert(p.updateNature() && !mix(2));
        }
        request(StartNature,1,1,0);
        request(StartNature,2,1,0);
        request(SetNature,2,2,11);
        request(SetNature,2,4,1);
        assert(p.updateNature() && p.nature[2].layers==2 && mix(600)>0);
        request(SetNature,1,1,0);
        assert(p.updateNature() && mix(600)>0);
        request(StopNature,0,0,0);
        assert(!mix(1) && !p.missingCues);
        std::puts("18 bird profiles, independent clocks and simultaneous channels passed");

        // Match the sequence of player calls used by the US game. The same
        // channel can be reopened at tick zero. Check for doubled tracks.
        constexpr U counts[]={597,526,872,735};
        constexpr U starts[]={397241,0,1430069,635586};
        for(U i=0;i<4;++i){
            const U player=i%2,handle=p.musicBase+4*player;
            request(PlayCue,0,handle,p.kokiri);
            request(SetMusicVariable,player,7,i==0?UINT32_MAX:i);
            request(SetMusicVariable,player,6,48);
            p.updateMusic();
            const auto& seq=p.cues.at(p.kokiri|(i<<28));
            assert(seq.group==8 && seq.notes.size()==counts[i] && seq.repeat==starts[i]);
            assert(seq.end>seq.repeat && seq.notes.back().time<seq.end);
            assert(mix(60)>0);
            mix(seq.end/1600-59);
            assert(mix(60)>0);
            assert(p.audio.mixer.stopOwner(handle) && mix(1)==0);
            std::printf("Kokiri entry %u, %zu notes, loop and stop passed\n",i,seq.notes.size());
        }
        request(PlayCue,0,p.musicBase,p.kokiri);
        request(SetMusicVariable,0,7,127);
        assert(p.pendingMusic[0]==3);
        request(StopAudioGroup,0x4000008,0,0);
        p.updateMusic();
        assert(mix(10)==0 && !p.missingCues);

        for(U index:{1415u,1429u,1469u,1484u}){
            const U id=0x01000000|index,entries=p.selector(id)&15;
            assert(entries==(index==1469?4:index==1484?5:6));
            for(U i=0;i<entries;++i){
                request(PlayCue,0,p.musicBase,id);
                request(SetMusicVariable,0,7,i);
                p.updateMusic();
                auto& seq=p.cues.at(id|(i<<28));
                assert(seq.end>seq.repeat && seq.notes.back().time<seq.end);
                assert(mix(90)>0);
                assert(p.audio.mixer.stopOwner(p.musicBase) && !mix(1));
            }
            std::printf("Region %u, %u entry points passed\n",index,entries);
        }
        request(PlayCue,0,p.musicBase,p.fieldMusic);
        request(SetMusicVariable,0,0,1);
        p.updateMusic();
        assert(p.fieldScore.parts[0].frames==1411200);
        assert(p.fieldScore.parts[1].frames==636800);
        assert(p.fieldScore.parts[18].frames==667230);
        assert(mix(60)>0);
        request(SetMusicVariable,0,2,1);
        mix(822);
        assert(mix(60)>0);
        request(SetMusicVariable,0,2,2);
        mix(324);
        assert(mix(60)>0);
        request(StopAudioGroup,0x4000008,0,0);
        assert(!mix(2) && !p.missingCues);
        std::puts("Field introduction and two mode changes passed");
        for(U index:{1259u,1262u,1264u,1265u,1272u,1279u,1291u,1294u,1296u,1297u,1311u,1326u,1388u}){
            const U id=0x01000000|index;
            assert((p.selector(id)&15)>=2);
            U prior=0;
            for(U i=0;i<6;++i){
                p.slots=i*31;
                assert(p.playCue(id,123));
                assert(p.lastVoice[index] && p.lastVoice[index]!=prior);
                prior=p.lastVoice[index];
                assert(mix(30)>0);
            }
            assert(p.audio.mixer.stopOwner(123) && !mix(1));
        }
        std::puts("13 voice cues passed repeated play and stop");

        // Both item jingles end a percussion track with velocity 1 on a
        // key above its instrument range. Retain all preceding notes.
        for(U index:{1424u,1446u}){
            const U id=0x01000000|index;
            assert(p.playCue(id,p.musicBase,0));
            const auto& jingle=p.cues.at(id);
            assert(!jingle.end && jingle.notes.size()==(index==1424?48u:58u));
            assert(mix(90)>0);
            assert(p.audio.mixer.stopOwner(p.musicBase) && !mix(1));
        }
        std::puts("Both item fanfares passed");

        // The sword chest replaces the long opening cue with the pickup
        // jingle on player 1. Both background players should recover only
        // after the second cue drains, even if a menu is open.
        for(U dest:{0u,3u}){
            for(U j=0;j<5;++j)
                p.ram.put(0x5af460+80*dest+16*j,std::bit_cast<U>(j==1?0.f:1.f));
            *p.ram.at(0x54ab94+dest,1)=1;
        }
        request(PlayCue,0,p.musicBase,p.kokiri);
        p.updateMusic();
        request(PlayCue,0,p.musicBase+4,0x01000599);
        constexpr U deferred=0x5af350+64;
        for(U dest:{0u,3u}){
            p.ram.put(deferred+16*dest,0x10001);
            p.ram.put(deferred+16*dest+4,(127u<<16)|15);
            p.ram.put(deferred+16*dest+8,0x101);
        }
        assert(p.advanceMusicLevels() && !p.musicLevels[0].volume && mix(230)>0);
        request(PlayCue,0,p.musicBase+4,0x01000590);
        assert(p.advanceMusicLevels() && !p.musicLevels[0].volume && mix(45)>0);
        assert(p.advanceMusicLevels() && !p.musicLevels[0].volume);
        mix(180);
        assert(!p.musicPlaying(1) && !mix(1));
        assert(p.advanceMusicLevels() && !p.musicLevels[0].volume);
        assert(!*p.ram.at(deferred,1) && !*p.ram.at(deferred+8,1));
        for(U tick=1;tick<=15;++tick){
            assert(p.advanceMusicLevels());
            assert(std::abs(p.musicLevels[0].volume-tick/15.f)<.0001f);
            mix(1);
        }
        assert(p.musicLevels[3].volume==1 && mix(30)>0);
        for(U block=0;block<100;++block)assert(mix(30)>0);
        request(StopMusic,0,0,0);
        assert(!mix(2) && !p.musicPlaying(0));
        std::puts("Chest replacement, fanfare release, 15-tick fade and 100 seconds of forest music passed");

        // Repeated requests with the same source must keep the original
        // voice alive. Pending commands count even before a callback runs.
        const U slot=p.sourceTable+31*p.sourceStride,water=0x0100017f;
        const U pos=0x800000;
        p.ram.put(slot+0x84,pos);
        p.ram.put(slot+0x94,std::bit_cast<U>(1.f));
        p.ram.put(p.sourceMask,1u<<31);
        request(RefreshSound,slot,water,0);
        assert(request(FindSoundSource,pos,water,0)==slot);
        assert(request(SoundIdPlaying,water,0,0)==1);
        assert(p.updateSources() && p.updateSources() && p.sourceStarts==1);
        for(U i=0;i<100;++i){
            ++p.submitted;
            request(RefreshSound,slot,water,0);
            assert(p.updateSources());
            mix(1);
        }
        assert(p.sourceRefreshes==100 && p.sourceStarts==1);
        p.submitted+=2;
        assert(p.updateSources() && !mix(1) && !p.ram.get(p.sourceMask));
        assert(!request(SoundIdPlaying,water,0,0));
        assert(!p.ram.get(slot+0x84) && p.sourceReleases==1);
        p.ram.put(slot+0x84,pos);
        p.ram.put(p.sourceMask,1u<<31);
        request(StartSound,slot,0x010004be,0);
        assert(p.updateSources() && mix(60)>0 && p.updateSources() && !p.ram.get(p.sourceMask));
        std::puts("Effect slots, continuous sources and natural release passed");

        const U control=p.instrumentOwner, bend=0x801000, gain=0x801004;
        p.ram.put(bend,std::bit_cast<U>(1.f));
        p.ram.put(gain,std::bit_cast<U>(.5f));
        for(U program=0;program<6;++program){
            request(SetInstrument,control,program,0);
            request(BeginInstrument,control,bend,gain);
            request(SetNote,control,0,0);
            request(SetVibrato,control,0,0);
            assert(p.updateInstrument() && mix(40)>0 && p.instrument.pitch==1.f);
            const U before=p.played;
            request(SetNote,control,12,0);
            request(SetVibrato,control,15,0);
            assert(p.updateInstrument() && p.instrument.pitch==2 && p.played==before);
            assert(p.instrument.modulation>0 && mix(5)>0);
            p.ram.put(gain,0);
            assert(p.updateInstrument() && !mix(5));
            p.ram.put(gain,std::bit_cast<U>(.5f));
            assert(p.updateInstrument() && mix(5)>0);
            request(StopSoundId,p.ocarinaCue,0,0);
            assert(!mix(1) && !request(SoundIdPlaying,p.ocarinaCue,0,0));
        }
        std::puts("Ocarina programs, octave ratios, vibrato, gain and release passed");
        for(U intro=0;intro<2;++intro){
            const U song=0x01000000|1437;
            request(PlayCue,0,p.musicBase,song);
            request(SetMusicVariable,0,0,intro);
            p.updateMusic();
            auto& seq=p.cues.at(song|(intro<<28));
            assert(seq.end>seq.repeat && seq.notes.size()<1000 && mix(120)>0);
            request(StopAudioGroup,0x4000008,0,0);
            assert(!mix(1));
        }
        constexpr U timerPeriods[]={72000,36000,18000};
        for(U setting=0;setting<3;++setting){
            assert(p.playCue(p.timerCue,123,setting));
            const auto& seq=p.cues.at(p.timerCue|(setting<<28));
            assert(seq.end-seq.repeat==timerPeriods[setting] && mix(45)>0);
            assert(p.audio.mixer.stopOwner(123) && !mix(1));
        }
        std::puts("Ranch introductions and all timer rates passed");
        Wide length{};
        auto rejected=saria_asset(&p.assets,"@audio/rejections",&length);
        assert(rejected && length==1524 && !rejected[82] && rejected[1323]==1 && !rejected[1326]);
        assert(rejected[1185]==1 && rejected[195]==2 && rejected[1409]==2);
        assert(std::count(rejected,rejected+length,1)==22);
        assert(std::count(rejected,rejected+length,2)==2);

        // Check all prepared cue records against the runtime decoder, including
        // PCM references that are not exercised by the opening route.
        U cues=0,variants=0,oneShots=0,delayNotes=0;
        for(U id=0;id<1524;++id)for(U variant=0;variant<(id==1521?72u:16u);++variant){
            char key[32];
            if(variant)std::snprintf(key,sizeof(key),"@cue/%04x/%u",id,variant);
            else std::snprintf(key,sizeof(key),"@cue/%04x",id);
            Wide size{};
            if(!saria_asset(&p.assets,key,&size))continue;
            if(!p.playCue(0x01000000|id,p.musicBase,int(variant))){
                std::fprintf(stderr,"Could not start %s\n",key);
                std::abort();
            }
            if((0x01000000|id)==p.fieldMusic){++cues;mix(1);continue;}
            const auto& seq=p.cues.at(0x01000000|id|(variant<<(id==1521?16:28)));
            for(auto& note:seq.notes){
                if(note.duration==UINT32_MAX && !note.clip.loop)++oneShots;
                if(note.delaySend>0)++delayNotes;
            }
            if(variant)++variants;
            else ++cues;
            mix(1);
        }
        if(delayNotes){
            const auto* steps=p.resolveCue(0x01000003,0);
            assert(steps && std::any_of(steps->notes.begin(),steps->notes.end(),
                   [](auto& note){return note.delaySend==20/127.f;}));
            std::printf("Decoded %u notes routed to delay bus B\n",delayNotes);
        }
        assert(cues>=1518 && variants>=375 && oneShots);
        std::printf("Decoded %u cues and %u variants, %u natural one-shot notes\n",
                    cues,variants,oneShots);
    }
    munmap(data,st.st_size);
}
static void sparkStrip(){
    Platform app;
    auto& ram=app.ram;
    Context c{};
    constexpr U node=0x900000,mat=0x901000,desc=mat+4,instance=0x902000;
    constexpr U base=0x903000,index=0x904000;
    c.svc=DrawUi;c.r[0]=node;c.r[13]=0x908000;
    ram.put(node+0x350,mat);ram.put(node+0x354,instance);ram.put(node+0x358,0x905000);
    ram.put(mat,desc);ram.put(desc+12,64);ram.put(desc+28,0x1cc);ram.put(desc+32,0x10002);
    ram.put(mat+0x1a0,base);ram.put(mat+0x1a8,index);ram.put(instance+0x174,96);
    // Six indices per spark, with the connector to the next quad.
    uint16_t indices[96];
    for(U i=0;i<16;i++){
        constexpr U quad[]={0,2,1,3,3,4};
        for(U j=0;j<6;j++)indices[6*i+j]=uint16_t(i*4+quad[j]);
    }
    std::memcpy(ram.at(index,sizeof(indices)),indices,sizeof(indices));
    assert(app.draw(c));
    assert(app.frame.vertices.size()==95 && app.frame.draws.back().count==95);
    // A valid final vertex stays intact, and all nondegenerate invalid
    // references are still rejected, including at the end of the strip.
    ram.put(index+184,61u|(63u<<16));
    ram.put(index+188,63u|(62u<<16));
    assert(app.draw(c) && app.frame.draws.back().count==96);
    ram.put(index+188,62u|(64u<<16));
    assert(!app.draw(c));
    ram.put(index+8,3u|(64u<<16));
    ram.put(index+188,63u|(64u<<16));
    assert(app.draw(c) && app.frame.draws.back().count==95 && app.repairedConnectors==1);
    ram.put(desc+28,0xcc);
    assert(!app.draw(c));
    ram.put(desc+28,0x1cc);
    ram.put(index+12,4u|(7u<<16));
    assert(!app.draw(c) && app.repairedConnectors==1);
}
static void spriteSampler(){
    Platform app;
    Context c{};
    constexpr U obj=0x900000,stack=0x900400,mat=0x900500,base=0x901000;
    c.r[0]=obj;c.r[1]=5;c.r[2]=4;c.r[3]=0x1403;
    c.r[13]=stack;c.r[14]=0x3fb998;
    auto& ram=app.ram;
    ram.put(obj+56,base);ram.put(obj+60,base+48);
    ram.put(obj+0x44,1);ram.put(obj+0x54,12);ram.put(obj+0x58,11);
    ram.put(obj+0x338,mat);
    const uint16_t corners[]={0,1,2,3};
    std::memcpy(ram.at(base+48,sizeof(corners)),corners,sizeof(corners));
    // Mirrored particle with additive blending. The old field was not
    // a sampler and changed between instances of the same effect.
    ram.put(mat+0x24,2);ram.put(mat+0x120,0x4d94dc);
    ram.put(mat+0x144,3);ram.put(mat+0x148,3);
    assert(app.draw(c));
    // UI constants follow the low three flag bits as a one-based word offset.
    const U words=sizeof(UiData)/4;
    assert(app.frame.draws.back().sampling==0x500 && app.frame.draws.back().params.flags==(4|(1u<<3)));
    assert(app.frame.pixels.size()==words);
    ram.put(mat+0x120,2);ram.put(mat+0x144,2);ram.put(mat+0x148,0);
    assert(app.draw(c));
    assert(app.frame.draws.back().sampling==0x800 &&
           app.frame.draws.back().params.flags==(4|((1+words)<<3)));
    assert(app.frame.pixels.size()==2*words);
}
static void modelDirectory(){
    Platform app;
    constexpr U base=0x901000,offset=32,size=768,tex=0x80,shape=0x100;
    std::vector<unsigned char> file(offset+size);
    auto* header=file.data()+offset;
    auto put=[](unsigned char* dest,U value){std::memcpy(dest,&value,4);};
    std::memcpy(header,"cmb ",4);put(header+4,size);put(header+8,6);
    put(header+44,tex);put(header+48,shape);put(header+56,0x240);
    std::memcpy(header+tex,"tex ",4);put(header+tex+8,1);
    unsigned char index[96]{};
    std::memcpy(index,"SARCMB01",8);put(index+8,1);put(index+12,1);
    put(index+16,offset);put(index+20,size);put(index+28,1);
    std::memcpy(index+32,"@rgba/sample",12);
    Platform::Slice archive{file.data(),file.size()};
    auto& models=archive.models;
    assert(models.open(file.data(),file.size(),index,sizeof(index)));
    ModelIndex::Entry entry;
    assert(!models.find(offset-1,entry) && !models.find(offset+size,entry));
    assert(models.find(offset+shape,entry) && entry.offset==offset);
    assert(!std::strcmp(models.texture(entry,0),"@rgba/sample"));
    assert(!models.texture(entry,1));
    app.archives[base]=archive;
    auto* live=app.ram.at(base,file.size());
    std::memcpy(live,file.data(),file.size());
    // A released transfer can overwrite the payload and its instance
    // table. The shape still belongs to the packed model.
    std::memset(live+offset+0x240,0xff,size-0x240);
    auto model=app.modelAt(base+offset+shape);
    assert(model.source==header && model.address==base+offset);
    assert(!app.modelAt(base+offset+tex).source);
    live[offset+16]^=1;
    assert(!app.modelAt(base+offset+shape).source);
    assert(!models.open(file.data(),file.size()-1,index,sizeof(index)));
    assert(!models.open(file.data(),file.size(),index,sizeof(index)-1));
    index[95]=1;
    assert(!models.open(file.data(),file.size(),index,sizeof(index)));
    index[95]=0;put(index+24,1);
    assert(!models.open(file.data(),file.size(),index,sizeof(index)));
    assert(!models.find(offset,entry));
}
static void imageReuse(){
    UiImages images;
    ImageCache gpu;
    Frame frame;
    constexpr U source=0x910000,format=0x14016756;
    unsigned char raw[64]{};
    Draw::Constants p{};
    p.width=p.height=8;
    p.texel=preparedTexture|0x1000;
    images.remember(frame,source,raw,sizeof(raw),format,p);
    p.texel=0;
    assert(images.restore(frame,source,raw,sizeof(raw),format,p));
    assert(p.texel==(preparedTexture|0x1000) && frame.pixels.empty());
    assert(!images.restore(frame,source,raw,sizeof(raw),0x14016757,p));
    assert(!images.restore(frame,source+4,raw,sizeof(raw),format,p));
    raw[63]=1;
    assert(!images.restore(frame,source,raw,sizeof(raw),format,p));
    // Reuse a generated glyph across frames even if the transient
    // palette changes size. Replacing the glyph leaves the old frame valid.
    assert(!frame.attach(std::make_shared<Atlas>(63),p));
    assert(frame.attach(std::make_shared<Atlas>(64,0x55667788),p));
    images.remember(frame,source,raw,sizeof(raw),format,p);
    unsigned writes=0;
    auto upload=[&](const Atlas& data,U word){
        assert(!data.empty() && word+data.size()<=ImageCache::capacity);
        ++writes;
    };
    assert(gpu.place(frame,upload) && writes==1);
    const U slot=gpu[0];
    frame.clear();
    frame.pixels.push_back(123);
    assert(images.restore(frame,source,raw,sizeof(raw),format,p));
    assert(p.texel==atlasTexture && frame.pixels.size()==1 && frame.pixels.front()==123);
    assert(gpu.place(frame,upload) && gpu[0]==slot && writes==1);
    auto previous=frame;
    frame.clear();
    raw[0]=7;
    assert(frame.attach(std::make_shared<Atlas>(64,9),p));
    images.remember(frame,source,raw,sizeof(raw),format,p);
    frame.clear();
    assert(images.restore(frame,source,raw,sizeof(raw),format,p));
    assert(frame.atlases.front()->front()==9 && previous.atlases.front()->front()==0x55667788);
    assert(gpu.place(frame,upload) && writes==2 && gpu[0]!=slot);
    const U reused=gpu[0];
    assert(frame.attach(frame.atlases.front(),p));
    assert(frame.atlases.size()==1 && p.texel==atlasTexture);
    assert(gpu.place(frame,upload) && writes==2 && gpu[0]==reused);
    for(unsigned i=1;i<=UiImages::maxEntries;++i)
        images.remember(frame,source+i,raw,sizeof(raw),format,p);
    assert(images.size()==UiImages::maxEntries && !images.restore(frame,source,raw,sizeof(raw),format,p));
    frame.clear();
    p.width=p.height=1024;
    assert(frame.attach(std::make_shared<Atlas>(1024*1024,1),p));
    std::vector<unsigned char> large(4*1024*1024,9);
    images.remember(frame,source,large.data(),large.size(),0x14016752,p);
    assert(images.size()==1 && images.bytes()==UiImages::capacity);
    frame.pixels.resize(ImageCache::capacity-1024*1024);
    assert(gpu.place(frame,upload) && writes==3 && gpu[0]==frame.pixels.size());
    // A duplicate fits at capacity because it reuses the same slot.
    assert(images.restore(frame,source,large.data(),large.size(),0x14016752,p));
    assert(p.texel==atlasTexture && frame.atlases.size()==1);
    U extra{};
    assert(!frame.attach(std::make_shared<Atlas>(1,7),1,1,extra));
    frame.pixels.push_back(123);
    assert(!gpu.place(frame,upload) && writes==3);
    gpu.clear();
    assert(gpu.place(previous,upload) && writes==4);
    // Simulate a sampled-only frame reaching the old storage copy.
    assert(gpu.reservePixels(gpu[0]));
    assert(gpu.place(previous,upload) && writes==4);
    assert(gpu.reservePixels(gpu[0]+1));
    assert(gpu.place(previous,upload) && writes==5);
    assert(!gpu.reservePixels(ImageCache::capacity+1));
    std::puts("UI image reuse, mutable glyphs, address recycling and GPU eviction passed");
}
static void displayPasses(){
    Platform app;
    auto& ram=app.ram;
    constexpr U at=Memory::base+0x800;
    assert(!app.finishView(0x402));
    assert(!app.copyBuffer(0,at,4) && !app.copyBuffer(at,at-0x801,1));
    assert(!app.copyBuffer(at,Memory::base+Memory::bytes-1,2));
    assert(app.copyBuffer(at+1,at,4) && app.copyBuffer(at+8,at+1,4));
    app.frame.draws.resize(2);
    assert(!app.presentFrame());
    assert(app.finishView(0x400) && !app.finishView(0x400));
    app.frame.draws.emplace_back();
    assert(app.finishView(0x410));
    app.frame.draws.emplace_back();
    assert(!app.presentFrame());
    assert(app.finishView(0x401));
    // Writes between queueing and submission must be visible. The
    // first copy overlaps itself and the second reads its destination.
    ram.put(at,0x04030201);
    assert(!ram.get(at+8));
    app.present=[](Platform& p,const Frame& frame){
        assert(p.ram.get(at+1)==0x04030201 && p.ram.get(at+8)==0x04030201);
        assert(frame.draws.size()==4);
        assert(!frame.draws[0].screen && !frame.draws[1].screen);
        assert(frame.draws[2].screen==2 && frame.draws[3].screen==1);
        return true;
    };
    assert(app.presentFrame() && app.drawCount==4 && app.submitted==1);
    assert(!app.routed && !app.views && app.frame.draws.empty() && app.copies.empty());
    assert(app.finishView(0x400) && app.finishView(0x401) && app.presentFrame());
    assert(app.submitted==1);
    assert(app.copyBuffer(at+12,at+8,4) && app.presentFrame());
    assert(app.submitted==1 && ram.get(at+12)==0x04030201);
    std::puts("Native dual-screen passes, second eye and deferred overlapping uploads passed");
}
static void controlHistory(){
    Platform app;
    app.inputReady=true;
    auto& input=app.controls;
    Context c{};
    constexpr U out=0x901000,length=out-4;
    auto read=[&](U service){
        c.svc=service;
        c.r[1]=out;c.r[2]=1;c.r[3]=length;
        assert(app.dispatch(c) && app.ram.get(length)==1);
        return app.ram.get(out);
    };
    auto pad=[&](U held,U down,U up){
        assert(read(ReadPad)==held && app.ram.get(out+4)==down && app.ram.get(out+8)==up);
    };
    // Two sub-frame taps, one while touching the lower screen. Touch
    // and button reads consume their own transitions independently.
    input.publish(1,touchSample(41,78,true));
    input.publish(0,0);
    input.publish(1,0);
    input.publish(0,0);
    pad(1,1,0);pad(0,0,1);pad(1,1,0);pad(0,0,1);pad(0,0,0);
    assert(read(ReadTouch)==(41|(78<<16)) && app.ram.get(out+4)==1);
    assert(!read(ReadTouch) && !app.ram.get(out+4));
    for(int i=0;i<=100;++i)input.publish(padSample(8,i*.01f,0),touchSample(i,0,true));
    constexpr U right=1u<<28;
    pad(8|right,8|right,0);
    assert(app.ram.get(out+12)==156 && read(ReadTouch)==100);
    input.publish(8,0);
    pad(8,0,right);pad(8,0,0);
    // A pause clears outstanding presses and the previous button mask.
    input.publish(9,touchSample(3,4,true));
    input.reset();
    input.publish(8,0);
    pad(8,8,0);
    assert(read(ReadTouch)==0 && !app.ram.get(out+4));
    for(int i=0;i<50;++i)input.publish(i%2,0);
    input.publish(0,0);
    for(int i=0;i<4;++i)read(ReadPad);
    pad(0,0,0);
    // The two enhancement triggers are queued separately from stock
    // controls and never reach the game in the unused HID bits.
    input.publish(4096,0);input.publish(8192,0);input.publish(0,0);
    pad(0,0,0);pad(0,0,0);pad(0,0,0);
    std::puts("Short taps, touch and stick coalescing, backlog and input reset passed");
}
static void sensorHistory(){
    Platform app;
    auto& m=app.motion;
    auto& mem=app.ram;
    Context c{};
    c.svc=OpenInput;c.r[0]=0x5aec58;
    assert(app.dispatch(c));
    U ready=mem.get(0x5aec68),selected=99;
    for(int i=0;i<2;i++){
        c.svc=EnableAcceleration;
        assert(app.dispatch(c));
        assert(ready && !app.events.wait(&ready,1,false,0,selected) && selected==0);
    }
    c.svc=DisableAcceleration;
    assert(app.dispatch(c) && app.accelerationEnabled==1);
    c.svc=EnableMotion;
    assert(app.dispatch(c));
    constexpr U output=0x901000,length=output-4,stack=0x900100,stamp=0x900200,cursor=stamp+8;
    c.r[13]=stack;
    auto samples=[&](U dest,U capacity){
        c.svc=ReadMotionHistory;
        c.r[1]=dest;c.r[2]=length;c.r[3]=capacity;
        return app.dispatch(c);
    };
    assert(samples(output,32) && !mem.get(length));
    assert(!m.rotate(0,0,0,0,1000000) && !m.rotate(NAN,0,0,1,1000000));
    assert(m.rotate(0,0,0,1,1000000));
    assert(!m.rotate(0,0,0,1,1000000));
    const float half=.05f;
    assert(m.rotate(0,0,std::sin(half),std::cos(half),101000000));
    assert(m.rotate(0,0,-std::sin(half),-std::cos(half),201000000));
    assert(!samples(0,3) && m.pending==3);
    assert(samples(output,32) && mem.get(length)==3 && !m.pending);
    auto sample=[&](U i,U k){return std::bit_cast<float>(mem.get(output+60*i+4*k));};
    assert(std::abs(sample(0,2))<.0001f && std::abs(sample(0,5)-.1f)<.0001f);
    assert(std::abs(sample(1,2)-1.f)<.0001f && std::abs(sample(1,7)+std::sin(.1f))<.0001f);
    assert(sample(2,6)==1 && sample(2,5)==0);
    assert(samples(output,32) && mem.get(length)==0);
    c.svc=ReadOrientation;c.r[1]=output;
    assert(app.dispatch(c) && c.r[0] && std::abs(sample(0,5)-.1f)<.0001f);
    assert(!m.gyroscope(NAN,1,1,400000000));
    m.recenter();
    for(int64_t i=1;i<=41;++i)assert(m.gyroscope(2,0,0,i*10000000));
    assert(samples(output,100) && mem.get(length)==32 && std::abs(sample(0,3)-.8f)<.0001f);
    assert(std::abs(sample(31,3)-.18f)<.0001f);
    assert(m.gyroscope(2,0,0,4000000000ll) && samples(output,1) && sample(0,0)==0.f);
    auto acceleration=[&](U ptr,U size){
        c.svc=ReadAcceleration;
        c.r[1]=output;c.r[2]=size;c.r[3]=length;
        mem.put(stack,ptr);mem.put(stack+4,ptr+8);
        return app.dispatch(c);
    };
    mem.put(stamp,~0u);mem.put(stamp+4,~0u);mem.put(cursor,~0u);
    m.accelerate(0,0,9.80665f);
    assert(acceleration(stamp,1) && mem.get(length)==1 && mem.get(output+4)==512);
    assert(acceleration(stamp,1) && !mem.get(length));
    // The orientation filter and game have distinct acceleration readers.
    assert(acceleration(stamp+16,8) && mem.get(length)==1);
    for(int i=1;i<=11;++i)m.accelerate(i*9.80665f,0,0);
    assert(acceleration(stamp,8) && mem.get(length)==7);
    assert(mem.get(output)==11*512 && mem.get(output+36)==5*512);
    assert(acceleration(stamp,8) && !mem.get(length));
    m.reset();
    assert(!m.ready && acceleration(stamp,8) && !mem.get(length));
    m.accelerate(-1e10f,1e10f,0);
    assert(acceleration(stamp,8) && mem.get(length)==1 && mem.get(output)==0x7fff8000);
    std::puts("Motion history, angular rate, gyro fallback, recenter and independent acceleration readers passed");
}
static void systemServices(){
    Platform app;
    Context c{};
    auto invoke=[&](U op,U arg=0){
        c.svc=op;c.r[0]=arg;
        return app.dispatch(c);
    };
    assert(!app.notifyDisplay(c,0) && !app.notifyDisplay(c,2));
    app.displayCallbacks[2]=Platform::displayEntries[0];
    app.displayCallbacks[3]=Platform::displayEntries[1];
    const U tick=Platform::displayOwner+0x154;
    app.ram.put(tick,INT32_MAX-1);
    assert(invoke(WaitDisplay,0x400) && app.displayTicks==1);
    assert(app.ram.get(tick)==0 && app.ram.get(tick+4)==1);
    assert(invoke(HeapCapacity) && c.r[0]==0x4000000);
    assert(invoke(HeapUsage) && c.r[0]==app.imageBytes);
    assert(!invoke(ResizeHeap,4095));
    assert(invoke(ResizeLinear,0x1b00000) && app.ram.get(0x54ab28)==0x14000000);
    assert(invoke(ResizeHeap,0x2035000));
    assert(invoke(HeapUsage) && c.r[0]==app.heapLimit);
    assert(!invoke(ResizeLinear,0x1b01000) && app.linear==0x1b00000);
    assert(app.ram.put(0x8000ffc,123) && app.ram.put(0x8001000,456) && app.ram.put(0x8006000,789));
    assert(invoke(ResizeHeap,4096) && invoke(ResizeHeap,0x2035000));
    assert(app.ram.get(0x8000ffc)==123 && !app.ram.get(0x8001000) && !app.ram.get(0x8006000));
    assert(invoke(ResizeLinear,0) && !app.ram.get(0x54ab28) && !app.ram.get(0x54ab2c));
    const U event=0x8008000;
    assert(!invoke(SignalEvent,event));
    assert(invoke(InitEvents) && !invoke(SignalEvent,event+1));
    for(U value:{U(-1),U(-2),0u,1u}){
        app.ram.put(event,value);
        assert(invoke(SignalEvent,event) && app.ram.get(event)==(value==1 || value==U(-2)));
    }
    c.r[1]=0xffff8000;
    assert(invoke(ThreadIdentity,event) && !c.r[0]);
    const U lifetime=app.ram.get(event);
    c.r[1]=lifetime;
    assert(invoke(ThreadIdentity,event) && !c.r[0] && app.ram.get(event)!=lifetime);
    assert(invoke(CloseEvent,lifetime) && !c.r[0]);
    assert(invoke(ThreadIdentity,event) && c.r[0]==Events::invalid);
    assert(invoke(CloseEvent,app.ram.get(event)) && !c.r[0]);
    assert(invoke(ClockTicks));
    const Wide before=c.r[0]+(Wide(c.r[1])<<32);
    assert(invoke(ClockTicks) && before<=c.r[0]+(Wide(c.r[1])<<32));
    // Include the former intermediate overflow, fractional seconds, long
    // sessions and the largest interval expressible in nanoseconds.
    using Ns=std::chrono::nanoseconds;
    constexpr int64_t wrap=UINT64_MAX/16756991+1;
    for(int64_t ns:std::array<int64_t,11>{0,1,999999999,1000000000,wrap-1,wrap,wrap+1,
            1101000000000ll,7200123456789ll,86400000000000ll,INT64_MAX}){
        const Wide exact=Wide(__uint128_t(ns)*268111856/1000000000);
        assert(app.clockTicks(Ns(ns))==exact);
    }
    assert(app.clockTicks(Ns(-1))==0);
    app.epoch=Platform::Clock::now()-std::chrono::hours(2);
    assert(invoke(ClockTicks) && (c.r[0]+(Wide(c.r[1])<<32))>=7200ull*268111856);
    constexpr int64_t start=3155673600000ll,end=6311433600000ll;
    assert(app.calendarTime(start-1)==end-1 && app.calendarTime(end)==start);
    assert(app.calendarTime(start+123)==start+123);
    assert(invoke(LocalCalendar));
    const Wide local=c.r[0]+(Wide(c.r[1])<<32);
    assert(local>=start && local<end);
    c.r[1]=0;
    assert(invoke(Sleep) && app.sleeps==1 && !app.sleepNanos);
    assert(!invoke(0x22,event) && !invoke(0x28));
    std::puts("Native heap resize, thread, signals, calendar and long-session clocks passed");
}
static void archivePages(){
    Memory memory;
    const U page=memory.pageBytes(),start=Memory::heapStart[0],size=page*8;
    assert(page && memory.resize(false,size));
    auto* bytes=memory.at(start,size);
    assert(bytes);
    std::memset(bytes,0x44,size);
    memory.clearAllocation(start+31,size-63);
    assert(bytes[30]==0x44 && bytes[size-32]==0x44);
    assert(std::all_of(bytes+31,bytes+size-32,[](auto x){return !x;}));

    std::vector<unsigned char> source(size,0x7a);
    auto* file=std::tmpfile();
    assert(file && std::fwrite(source.data(),1,size,file)==size && !std::fflush(file));
    assert(memory.loadArchive(start+31,source.data()+31,size-63,fileno(file),31));
    assert(!std::memcmp(bytes+31,source.data()+31,size-63));
    assert(bytes[30]==0x44 && bytes[size-32]==0x44);
    // An inner allocator must never reveal the original file on trim.
    memory.clearAllocation(start+page,page*2);
    memory.reclaim(start+page,page*2);
    assert(std::all_of(bytes+page,bytes+3*page,[](auto x){return !x;}));
    bytes[4*page+3]=0x25;
    // Retire part of a private page. Keep modified neighbors and
    // ensure remapping elsewhere still sees the original archive.
    assert(memory.retirePages(start+4*page+4,page-8));
    assert(bytes[4*page+3]==0x25 && bytes[5*page-4]==0x7a);
    assert(!bytes[4*page+4] && !bytes[5*page-5]);
    assert(memory.retirePages(start,size));
    assert(memory.loadArchive(start,source.data(),size,fileno(file),0));
    assert(!std::memcmp(bytes,source.data(),size));
    assert(!std::fclose(file));
    assert(memory.resize(false,page*2) && memory.resize(false,size));
    assert(bytes[2*page-1]==0x7a && !bytes[2*page] && !bytes[size-1]);
}

static void largePageOwnership(){
    constexpr U page=16384,start=Memory::heapStart[0],size=12*page;
    Memory memory(page);
    assert(memory.pageBytes()==page && memory.resize(false,size));
    auto* bytes=memory.at(start,size);
    assert(bytes);
    std::memset(bytes,0x77,size);
    auto* file=std::tmpfile();
    std::vector<unsigned char> data(4*page,0x53);
    assert(file && std::fwrite(data.data(),1,data.size(),file)==data.size() && !std::fflush(file));
    for(U i:{2u,6u})assert(memory.loadArchive(start+i*page,data.data(),2*page,fileno(file),0));
    assert(!std::fclose(file));
    bytes[2*page]=0x41;
    bytes[7*page]=0x42;
    memory.reclaim(start+1,size-2);
    // The partial ends and both private spans survive a mixed-range trim.
    for(U i:{1u,4u,5u,8u,9u,10u})assert(!bytes[i*page] && !bytes[(i+1)*page-1]);
    assert(bytes[page-1]==0x77 && bytes[11*page]==0x77);
    assert(bytes[2*page]==0x41 && bytes[3*page]==0x53 && bytes[7*page]==0x42);
    const U cut=7*page+4096;
    assert(memory.resize(false,cut) && !memory.at(start+cut,1));
    assert(memory.resize(false,size));
    assert(bytes[cut-1]==0x53 && !bytes[cut] && bytes[7*page]==0x42);
    assert(memory.retirePages(start,size));
    assert(!bytes[2*page] && bytes[7*page]==0x42);

    AssetPool pool;
    constexpr U owner=0x901000,lock=0x902000;
    assert(pool.open(memory,owner,start,size,lock));
    for(bool rear:{false,true}){
        const U p=pool.allocate(memory,6*page,rear,page,0);
        assert(p && p%page==0);
        std::memset(memory.at(p,6*page),0x65,6*page);
        assert(pool.release(memory,p)==6*page);
        assert(!memory.get(p) && !memory.get(p+6*page-4));
        assert(memory.get(start+4)==size-16);
    }
    assert(pool.discard(memory,owner+12,owner+16,false)==lock);
    assert(!pool.allocate(memory,16,false));
}

static void materialImages(){
    SampledImages cache;
    Frame f;
    Draw d{};
    d.params.width=3;d.params.height=2;
    d.params.texel=preparedTexture|1;
    f.draws.push_back(d);
    const U source[]={0,1,2,3,4,5,6};
    for(U wrap=0;wrap<16;++wrap){
        d.sampling=linearFilter|(wrap<<8);
        f.draws.push_back(d);
        f.draws.push_back(d);
    }
    cache.plan(f);
    assert(!cache.origin(f.draws[0]) && cache.stagingBytes()==16*5*4*4);
    std::vector<U> staging(cache.stagingBytes()/4);
    U transfers=0;
    cache.stage(reinterpret_cast<const unsigned char*>(source),
                reinterpret_cast<unsigned char*>(staging.data()),[&](U at,U x,U y,U w,U h){
        const U wrap=transfers++;
        assert(w==5 && h==4 && x==wrap*5 && !y);
        assert(cache.origin(f.draws[2*wrap+1])==((x+1)|65536));
        for(U row=0;row<h;++row)for(U col=0;col<w;++col){
            const U i=(wrap&3)?std::clamp(col,1u,3u)-1:(col+2)%3;
            const U j=(wrap&12)?std::clamp(row,1u,2u)-1:(row+1)%2;
            assert(staging.at(at/4+row*w+col)==source[1+i+j*3]);
        }
    });
    assert(transfers==16);
    cache.plan(f);
    assert(!cache.stagingBytes());
    // An image larger than the remaining shelves must evict old placements
    // without keeping stale coordinates. An oversized set stays in buffers.
    d.params.width=d.params.height=1024;
    f.draws={d};
    cache.plan(f);
    assert(cache.origin(d));
    d.params.texel++;
    f.draws={d};
    cache.plan(f);
    assert(cache.origin(d)==65537 && cache.stagingBytes()==1026*1026*4);
    --d.params.texel;
    assert(!cache.origin(d));
    f.draws.push_back(d);
    cache.plan(f);
    assert(!cache.stagingBytes() && !cache.origin(d) && !cache.origin(f.draws[0]));
    // The next frame may put different pixels in the same snapshot slot.
    // An unchanged live snapshot can also move to another slot.
    cache.clear();
    d.params.width=d.params.height=2;
    d.params.texel=atlasTexture;
    d.sampling=0;
    auto first=std::make_shared<const Atlas>(4,0x12345678u);
    auto second=std::make_shared<const Atlas>(4,0x98765432u);
    f.atlases={first};
    f.draws={d};
    cache.plan(f);
    const U original=cache.origin(d);
    assert(original && cache.snapshotsPlaced() && cache.stagingBytes()==64);
    auto stage=[&](U expected){
        cache.stage(nullptr,reinterpret_cast<unsigned char*>(staging.data()),
                    [](U,U,U,U w,U h){assert(w==4 && h==4);});
        for(U i=0;i<16;++i)assert(staging[i]==expected);
    };
    stage(first->front());
    f.atlases={second,first};
    f.draws.push_back(d);
    f.draws.back().params.texel|=1;
    cache.plan(f);
    assert(cache.origin(d)!=original && cache.origin(f.draws.back())==original);
    assert(cache.stagingBytes()==64);
    stage(second->front());
    std::weak_ptr<const Atlas> old=first;
    f.clear();
    first.reset();
    assert(old.expired());
    f.atlases={std::make_shared<const Atlas>(4,7u)};
    f.draws={d};
    cache.plan(f);
    assert(cache.origin(d)==original && cache.stagingBytes()==64);
    stage(7);
    // A shorter image keeps the same row width, including gutters. An
    // overflowing row must invalidate the whole plan, even after clear().
    SampledImages small(4);
    assert(small.plan(f) && small.origin(d) && small.stagingBytes()==64);
    f.atlases.push_back(std::make_shared<const Atlas>(6,8u));
    f.draws.push_back(d);
    f.draws.back().params.texel|=1;
    f.draws.back().params.height=3;
    // An oversized texture on the hidden display must not evict the visible
    // page, even when that page has to be repacked in a small atlas.
    f.draws.back().screen=1;
    assert(small.plan(f,1) && small.origin(d) && !small.origin(f.draws.back()));
    assert(!small.plan(f,2));
    assert(!small.plan(f) && !small.origin(d) && !small.stagingBytes());
    assert(!small.snapshotsPlaced() && small.height()==4);
    f.atlases.pop_back();
    f.draws.pop_back();
    assert(small.plan(f) && small.origin(d)==65537 && small.stagingBytes()==64);
    // Two shorter rectangles must stack alongside the taller one.
    Frame mixed;
    Draw tile{};
    tile.sampling=linearFilter;
    tile.params.texel=preparedTexture|1;
    for(auto [width,height]:{std::pair{1024,778},std::pair{898,510},std::pair{898,254}}){
        tile.params.width=width;
        tile.params.height=height;
        mixed.draws.push_back(tile);
    }
    SampledImages compact(780);
    assert(compact.plan(mixed));
    assert(compact.origin(mixed.draws[0])==65537);
    assert(compact.origin(mixed.draws[1])==(1027|(1u<<16)));
    assert(compact.origin(mixed.draws[2])==(1027|(513u<<16)));
    SampledImages storageOnly(0);
    assert(!storageOnly.plan(f) && !storageOnly.snapshotsPlaced());
    assert(!storageOnly.origin(d) && !storageOnly.stagingBytes());
    std::puts("Material borders, snapshot ownership, duplicate placement and eviction passed");
}
static void primitiveDirectory(){
    GeometryIndex table;
    GeometryIndex::Entry e{};
    // Two draws on one shape with different offsets in the CMB index list.
    constexpr U stride=3*sizeof(Vertex)+8;
    unsigned char bytes[56+2*stride]{};
    std::memcpy(bytes,"SARGEO02",8);

    U records[]={2,2*stride,112,0,3,3,0,112,6,3,3,stride};
    std::memcpy(bytes+8,records,sizeof(records));
    assert(!table.open(bytes,sizeof(bytes)));
    bytes[7]='3';
    assert(table.open(bytes,sizeof(bytes)));
    assert(table.find(112,6,3,e) && e.offset==stride && e.vertices==3);
    assert(table.find(112,0,3,e) && !e.offset);
    uint16_t indices[3];
    assert(table.copyIndices(e,indices) && indices[0]==0);
    bytes[56+3*sizeof(Vertex)]=3;
    assert(!table.copyIndices(e,indices));
    assert(!table.find(111,0,3,e) && !table.find(112,6,6,e));
    assert(!table.open(bytes,sizeof(bytes)-1) && !table.find(112,0,3,e));
    bytes[40]=0;
    assert(!table.open(bytes,sizeof(bytes)));
    bytes[40]=6;bytes[48]=4;
    assert(!table.open(bytes,sizeof(bytes)));
    bytes[48]=3;bytes[52]+=4;
    assert(!table.open(bytes,sizeof(bytes)));
    bytes[52]-=4;bytes[24]=2;
    assert(!table.open(bytes,sizeof(bytes)));
}
static void meshPlacement(){
    auto triangle=[](){
        auto g=std::make_shared<Geometry>();
        g->vertices.resize(3);
        g->indices={2,1,0};
        return g;
    };
    GeometryCache cache;
    Frame frame;
    U writes=0;
    auto place=[&](){
        return cache.place(frame,[&](const Geometry& g,GeometryCache::Base base){
            assert(base.vertex>=frame.vertices.size() && base.index>=frame.indices.size());
            assert(base.vertex+g.vertices.size()<=GeometryCache::maxVertices);
            assert(base.index+g.indices.size()<=GeometryCache::maxIndices);
            ++writes;
        });
    };
    auto a=triangle(),b=triangle(),c=triangle();
    frame.meshes={a,b,b};
    assert(place() && writes==2);
    assert(!cache[0].vertex && !cache[0].index && cache[2].vertex==cache[3].vertex);
    assert(place() && writes==2);
    // Reserve room for exactly two meshes. Placing c forces a reset
    // after b was found, and must recompute b's offset as well.
    frame.indices.resize(GeometryCache::maxIndices-6);
    const U old=cache[2].index;
    frame.meshes={b,c};
    assert(place() && writes==4 && old!=cache[1].index);
    assert(cache[1].index==GeometryCache::maxIndices-3 && cache[2].index==frame.indices.size());
    frame.meshes.push_back(a);
    assert(!place() && writes==4);
    frame.meshes={c};
    assert(place() && writes==5);
    frame.vertices.resize(GeometryCache::maxVertices-2);
    assert(!place() && writes==5);
    frame.clear();
    frame.meshes={nullptr};
    assert(!place());
    frame.meshes={triangle()};
    std::weak_ptr<const Geometry> oldMesh=frame.meshes[0];
    assert(place() && writes==6);
    frame.clear();
    assert(oldMesh.expired());
    assert(place());
    std::puts("Geometry reuse, eviction, address bounds and release passed");
}
static void mesh(){
    Platform app;
    auto& ram=app.ram;
    Context ctx{};
    constexpr U object=0x900000,stack=0x900100,shape=0x900200,mesh=0x900400;
    constexpr U table=mesh+64,resources=table+64,cmb=0x901000;
    ctx.r[0]=object;ctx.r[1]=4;ctx.r[2]=3;ctx.r[3]=0x1403;
    ctx.svc=DrawIndexed;ctx.r[13]=stack;ctx.r[14]=0x45279c;
    ram.put(stack+12,shape);
    ram.put(shape,0x64706573);ram.put(shape+8,1u<<16);
    ram.put(shape+40,0x3f800000);ram.put(shape+44,0x1406);
    app.sceneMesh=mesh;
    ram.put(mesh+8,table);ram.put(table+16,resources);
    ram.put(resources+0x44,cmb+0x44);
    ram.put(cmb,0x20626d63);ram.put(cmb+4,0x200);ram.put(cmb+8,6);
    ram.put(cmb+56,0x100);ram.put(cmb+60,0x180);ram.put(cmb+0x100,0x72746176);
    const float triangle[]={1,2,3,4,5,6,7,8,9};
    const uint16_t order[]={2,1,0};
    std::memcpy(ram.at(cmb+0x14c,sizeof(triangle)),triangle,sizeof(triangle));
    std::memcpy(ram.at(cmb+0x180,sizeof(order)),order,sizeof(order));
    // Original buffer addresses deliberately refer to stale staging data.
    ram.put(0x1f000000,0xffffffff);
    assert(app.draw(ctx) && app.building.draws.size()==1 && app.building.vertices.size()==3);
    assert(app.building.vertices[0].position[0]==7 && app.building.vertices[2].position[2]==3);
    // Recycle the payload while the CMB descriptor is still live.
    std::vector<unsigned char> file(ram.at(cmb,512),ram.at(cmb,512)+512);
    app.archives[cmb]={file.data(),file.size()};
    ram.put(cmb+0x180,0xffff);
    ram.put(cmb+0x14c,0);
    app.sceneMaterial=0x904000;
    constexpr U material=0x905000;
    ram.put(app.sceneMaterial,material);
    ram.put(shape+8,9u<<16); // position and constant UV0
    ram.put(shape+36+28*3+8,0x11406);
    ram.put(material+8,1);ram.put(material+16,0xffff); // explicit empty image
    ram.put(material+24,0x812f8370);
    ram.put(material+0x130,0x02047f01);
    ram.put(material+0x134,0x02010001);
    ram.put(material+0x13c,0x00010302);
    assert(app.draw(ctx) && app.building.vertices[5].position[0]==1);
    assert(app.building.draws.back().mode==Additive);
    assert(app.building.draws.back().sampling==0x97f);
    ram.put(material+20,0x26012701);
    ram.put(material+0x13c,0x03030302);
    assert(app.draw(ctx) && app.building.draws.back().mode==Translucent);
    assert(app.building.draws.back().sampling==(0x97f|linearFilter));
    // Sharing is local to one draw, including its pose and material.
    ctx.r[2]=6;
    const uint16_t twice[]={2,1,0,0,1,2};
    std::memcpy(file.data()+0x180,twice,sizeof(twice));
    assert(app.draw(ctx));
    auto& repeated=app.building.draws.back();
    assert(repeated.count==6 && repeated.vertexCount==3 && repeated.firstIndex==9);
    assert(app.building.indices[9]==0 && app.building.indices[14]==0);
    ctx.svc=StoreMesh;
    assert(app.meshRequest(ctx));
    ctx.svc=EmitMesh;
    assert(app.meshRequest(ctx) && app.meshRequest(ctx));
    auto& frame=app.frame;
    assert(frame.vertices.empty() && frame.indices.empty() && frame.meshes.size()==1);
    assert(frame.draws.size()==8 && frame.sharedVertices==12 && frame.sharedIndices==15);
    assert(frame.draws.at(3).mesh==1 && frame.draws.at(7).mesh==1);
    assert(frame.draws[3].first==frame.draws[7].first && frame.draws[7].firstIndex==9);
    // A sky repaint must not change geometry retained by the last frame.
    constexpr U colors=stack+64;
    auto& model=app.models.at(ctx.r[0]);
    model.liveColors.push_back({0,colors,1.f/255});
    ram.put(colors,0xff800000);
    assert(app.meshRequest(ctx) && frame.meshes.size()==2);
    assert(frame.meshes[1]->vertices[0].color[2]>.5f);
    assert(app.meshRequest(ctx) && frame.meshes.size()==2);
    ram.put(colors,0xff0000ff);
    assert(app.meshRequest(ctx) && frame.meshes.size()==3);
    assert(frame.meshes[1]->vertices[0].color[2]>.5f);
    assert(frame.meshes[2]->vertices[0].color[2]==0);
    std::weak_ptr<const Geometry> old=frame.meshes[0];
    ctx.svc=StoreMesh;
    assert(app.meshRequest(ctx) && !old.expired() && frame.meshes[0]->vertices[0].position[0]==7);
    frame.clear();
    assert(old.expired() && !frame.sharedVertices && !frame.sharedIndices);
    ram.put(cmb+16,1); // new model at the same address
    ctx.svc=DrawIndexed;
    assert(!app.originalModel(cmb,512) && !app.draw(ctx));
    ctx.svc=LocalCalendar;
    assert(app.dispatch(ctx) && ctx.r[1]>0 && !ram.get(0x1ff81030));
}
static void pausedPackPages(){
    // Provide a deliberately unaligned APK payload with a PCM region
    // between two cold spans. Neither neighbor may expose its edge page.
    constexpr U page=16384,bytes=page*11;
    std::vector<unsigned char> mapping(bytes+page+16);
    auto* p=mapping.data()+(-uintptr_t(mapping.data())&(page-1))+16;
    std::memcpy(p,"SARPCK01",8);
    const U index[]={3,page,88,6,page,0,page*3,0,
                    94,6,page*4,0,page*2,0,100,7,page*6,0,page*5,0};
    std::memcpy(p+8,index,sizeof(index));
    std::memcpy(p+88,"@geo/a@pcm/b@rgba/c",19);
    Assets pack{};
    assert(saria_open_assets(&pack,p,bytes));
    assert(pack.lowerBoundOffset("@cue/")==page && pack.lowerBoundOffset("z")==bytes);
    Wide length{};
    assert(saria_asset(&pack,"@pcm/b",&length)==p+4*page && length==2*page);
    assert(!saria_asset(&pack,"@pcm/a",&length) && !length);
    for(U block:{4096u,16384u}){
        U count=0;
        coldPackPages(pack,block,[&](const unsigned char* at,Wide size){
            assert(!(uintptr_t(at)%block) && !(size%block));
            if(count++==0)assert(at==p+page+block-16 && size==3*page-block);
            else assert(at==p+6*page+block-16 && size==5*page-block);
        });
        assert(count==2);
    }
}
static void sceneArchiveProbes(){
    // A scene definition can be present without a companion archive.
    constexpr char name[]="scene/k_home_info.zsi";
    constexpr U payload=16384;
    std::vector<unsigned char> pack(payload+4);
    std::memcpy(pack.data(),"SARPCK01",8);
    const U directory[]={1,payload,40,sizeof(name)-1,payload,0,4,0};
    std::memcpy(pack.data()+8,directory,sizeof(directory));
    std::memcpy(pack.data()+40,name,sizeof(name)-1);
    Platform app;
    assert(saria_open_assets(&app.assets,pack.data(),pack.size()));
    constexpr U request=0x900000;
    auto* bytes=app.ram.at(request,0x118);
    auto probe=[&](const char16_t* path,U length=0){
        std::memset(bytes,0,0x118);
        std::memcpy(bytes+20,path,2*std::char_traits<char16_t>::length(path));
        app.ram.put(request+4,length);
        return app.readAsset(app.main,request);
    };
    assert(probe(u"rom:/scene/k_home.zar"));
    assert(bytes[8]==1 && app.ram.get(request)==0xc8804478);
    assert(!app.ram.get(request+16) && !app.loadedAssets);
    assert(!probe(u"rom:/scene/k_home.zar",64));
    assert(!probe(u"rom:/scene/k_home_0_info.zsi"));
    assert(!probe(u"rom:/scene/absent.zar"));
    assert(!probe(u"rom:/other/k_home.zar"));
    assert(probe(u"rom:/actor/optional.zar"));
}
static void io(const char* dir) {
    Platform app;
    assert(app.saves.openDirectory(dir));
    auto& mem=app.ram;
    constexpr U request=0x900000,buffer=0x910000;
    constexpr char16_t path[]=u"data:/save00.bin";
    auto* record=mem.at(request,0x118);
    assert(record);
    std::memcpy(record+20,path,sizeof(path));
    mem.put(request+12,4);
    mem.put(request+16,buffer);
    auto action=[&](U kind){
        mem.put(request,0xe7e3ffff);
        mem.put(request+4,4);
        record[9]=kind;record[8]=0;
        assert(app.readAsset(app.main,request) && record[8]==1);
        return mem.get(request);
    };
    assert(action(0)==0xc8804478);
    mem.put(buffer,0x12345678);
    assert(!action(1));
    assert(app.saves.write("data:/save00.bin",nullptr,4)==Saves::error);
    assert(app.saves.write("data:/../escape","a",1)==Saves::error);
    mem.put(buffer,0);
    assert(!action(0) && mem.get(buffer)==0x12345678);
    Context c{};
    c.svc=FileOpen;c.r[0]=request-4;c.r[1]=request+20;c.r[2]=1;
    assert(app.fileRequest(c) && c.r[0]==0);
    U h=mem.get(request-4);
    c.svc=FileLength;c.r[0]=request-12;c.r[1]=h;
    assert(app.fileRequest(c) && mem.get(request-12)==4);
    c.svc=FileRead;c.r[0]=request-12;c.r[2]=2;c.r[13]=request-32;
    mem.put(c.r[13],buffer);mem.put(c.r[13]+4,8);mem.put(buffer,0);
    assert(app.fileRequest(c) && mem.get(buffer)==0x1234 && mem.get(request-12)==2);
    c.svc=FileClose;c.r[0]=h;
    assert(app.fileRequest(c));c.r[0]=h;assert(!app.fileRequest(c));
    assert(!action(2) && action(0)==0xc8804478);
    record[21]=1;
    assert(!app.readAsset(app.main,request));
    assert(!mem.at(0,4) && !mem.at(0xfffffff0,8) && !mem.at(0x1fffffff,2));
}
namespace saria::port { void loadPlusLayout(); }
static void presentation(){
    namespace Pause=OOT3D::PauseMenu;
    namespace Pointer=OOT3D::AndroidPointer;
    loadPlusLayout();
    {
        namespace Text=OOT3D::Textboxes;
        const auto base=Text::GetLayout();
        assert(std::abs(base.scale-.843f)<1e-6f && std::abs(base.width-1.022f)<1e-6f);
        for(int percent:{80,80,110,100,10,150,100}){
            Text::SetSizePercent(percent);
            if(percent==110)loadPlusLayout();
            const auto box=Text::GetLayout();
            assert(std::abs(box.scale-base.scale*std::clamp(percent,80,110)/100.f)<1e-6f);
            assert(box.width==base.width && box.x==base.x && box.y==base.y);
        }
        assert(OOT3D::ControlSwap::enabled.load());
        OOT3D::ControlSwap::Input keys;
        auto press=[&](U value,bool gameplay,bool instrument=false){
            keys.Filter(value,gameplay,instrument);
            return value;
        };
        constexpr U start=Pause::MenuInput::Start,select=Pause::MenuInput::Select;
        assert(press(start,false)==start);
        assert(press(start,true)==0); // No inventory on a held title press.
        assert(!press(0,true));
        assert(press(start|1,true)==(select|1));
        assert(!press(0,true));
        assert(press(select,true)==start);
        assert(!press(0,true,true));
        assert(press(start,true,true)==start);
        assert(!press(start,true));
    }
    auto layout=Pause::GetLayout();
    // Nested groups must return to the root before reading the next pose.
    assert(std::abs(layout[Pause::Background].x+142.1f)<.01f);
    assert(std::abs(layout[Pause::Description].x-74.5f)<.01f);
    assert(std::abs(layout[Pause::DungeonFloors].x-39.f)<.01f);
    assert(!menuPointer(200,120));
    OOT3D::FileSelect::on_top=true;
    assert(currentMenu()==Pointer::Menu::FileSelect);
    assert(menuPointer(200,100,240.f*16/9));
    assert(!menuClaimsControl(200,100) && !menuClaimsControl(355,165));
    OOT3D::FileSelect::on_top=false;
    Pause::on_top=true;
    assert(currentMenu()==Pointer::Menu::Pause);
    {
        namespace Prompts=OOT3D::PausePrompts;
        using Page=Prompts::Page;
        auto assets=std::make_unique<Prompts::Assets>();
        assets->widths.fill(32);
        assets->lengths.fill(2);
        for(auto& row:assets->glyphs){row[0]={1,6,0};row[1]={9,6,0};}
        Prompts::TabTargets tabs;
        const U map=unsigned(Pointer::Menu::Pause);
        auto hit=[&](U page,const Prompts::TabTargets::Box& box){
            assert(std::isfinite(box.left));
            return menuShoulder(page,int((box.left+box.right)/2+40.f/3),int((box.top+box.bottom)/2));
        };
        constexpr U L=Pause::MenuInput::L,R=Pause::MenuInput::R;
        bool old=OOT3D::ControlSwap::shoulders.load();
        for(bool swapped:{false,true}){
            OOT3D::ControlSwap::shoulders=swapped;
            Prompts::MakeGeometry({},*assets,Page::Items,3,true,true,false,true,&tabs);
            Prompts::PublishTabs(tabs);
            assert(hit(itemsPage,tabs.left)==L && hit(itemsPage,tabs.right)==R);
            assert(hit(itemsPage,tabs.edge)==R && !hit(map,tabs.edge));
            assert(!hit(unsigned(Pointer::Menu::Save),tabs.left));
            Prompts::MakeGeometry({},*assets,Page::Map,-3,true,true,false,true,&tabs);
            Prompts::PublishTabs(tabs);
            assert(hit(map,tabs.edge)==L);
        }
        Prompts::PublishTabs({});
        pauseTabCount=3;
        assert(menuShoulder(itemsPage,330,14)==L && menuShoulder(itemsPage,347,14)==R);
        assert(!menuShoulder(map,347,14) && !menuShoulder(itemsPage,398,130));
        assert(menuTab(itemsPage,25,227)==100 && menuTab(itemsPage,126,227)==170);
        assert(menuTab(map,25,227)==100 && menuTab(map,76,227)==220);
        assert(menuTab(map|1024,76,227)==220 && menuTab(map|512,126,227)==170);
        assert(!menuTab(unsigned(Pointer::Menu::Save),76,227));
        pauseTabCount=2;
        assert(menuTab(itemsPage,126,227)==1 && !menuShoulder(itemsPage,347,14));
        pauseTabCount=1;
        assert(menuTab(itemsPage,25,227)==1 && !menuShoulder(itemsPage,330,14));
        pauseTabCount=0;
        OOT3D::ControlSwap::shoulders=old;
        Controls direct;
        U card{};
        direct.menuInput(0,itemsPage,0,true,0,170);
        direct.menuInput(0,itemsPage,0,false);
        direct.readPad(nullptr,nullptr,&card,true);
        assert(!card);
        direct.readPad(nullptr,nullptr,&card);
        assert(card==170);
        direct.readPad(nullptr,nullptr,&card);
        assert(!card && !direct.readTouch(itemsPage));
        direct.menuInput(0,itemsPage,touchSample(32,28,true),true);
        direct.menuInput(0,itemsPage,0,true,0,170);
        direct.readPad(nullptr,nullptr,&card);
        assert(!card && direct.readTouch(itemsPage)==touchSample(32,28,true));
        Controls tap;
        tap.menuInput(0,itemsPage,0,true,R);
        tap.menuInput(0,itemsPage,0,false);
        assert(tap.readPad()[1]==R && tap.readPad()[2]==R);
        assert(!tap.readTouch(itemsPage));
        tap.menuInput(0,map,0,true,L);
        assert(tap.readPad()[1]==L);
        tap.menuInput(0,itemsPage,0,true,R);
        assert(!tap.readPad()[0]);
        tap.menuInput(0,itemsPage,0,false);
        const U drag=touchSample(120,60,true);
        tap.menuInput(0,itemsPage,drag,true);
        tap.menuInput(0,itemsPage,0,true,L);
        assert(!tap.readPad()[0] && tap.readTouch(itemsPage)==drag);
    }
    assert(Pointer::HideMovePads(currentMenu(),true,false));
    assert(Pointer::HideMovePads(currentMenu(),false,true));
    assert(!Pointer::HideMovePads(currentMenu(),false,false));
    OOT3D::SaveMenu::on_top=true;
    assert(currentMenu()==Pointer::Menu::Save);
    assert(!menuPointer(400,120) && !menuPointer(200,-1));
    OOT3D::SaveMenu::on_top=false;
    Pause::on_top=false;
    Controls control;
    const U start=touchSample(71,150,true),end=touchSample(236,83,true);
    control.menuInput(0,1,start,true);
    control.menuInput(0,1,0,true);
    control.menuInput(0,1,end,true);
    control.menuInput(0,1,0,false);
    control.menuInput(0,1,end,true);
    control.menuInput(0,1,0,false);
    for(U expected:{start,end,0u,end,0u})assert(control.readTouch(1)==expected);
    control.menuInput(0,1,start,true);
    assert(control.readTouch(2)==0);
    assert(control.readTouch(1)==0);
    for(bool outside:{false,true}){
        const U origin=touchSample(140,28,true),slot=touchSample(274,147,true);
        control.menuInput(0,itemsPage,origin,true);
        control.menuInput(0,itemsPage,slot,true);
        if(outside)control.menuInput(0,itemsPage,0,true);
        control.menuInput(0,itemsPage,0,false);
        for(U expected:{origin,slot,0u})assert(control.readTouch(itemsPage,true)==expected);
        U drop{};
        control.readPad(nullptr,&drop);
        assert(drop==(outside?0:0x80931c8cu));
        control.readPad(nullptr,&drop);
        assert(!drop);
    }
    std::puts("SariaUI+ authored positions and single-screen menu routing passed");
}
int main(int argc,char** argv){
    presentation();
    assert(argc==2 || argc==3);
    roomImpulse();delayBus();channelControl();sourceFeedback();fieldTransitions();birdRest();
    if(argc==3)preparedAudio(argv[2]);
    Motion motion;
    float orientation[15]{};
    auto* sample=reinterpret_cast<unsigned char*>(orientation);
    assert(!motion.orientation(sample));
    assert(motion.rotate(0,0,0,1) && motion.orientation(sample));
    assert(orientation[6]==1 && orientation[10]==1 && orientation[14]==1);
    assert(motion.rotate(0,0,1,0) && motion.orientation(sample));
    assert(orientation[6]==-1 && orientation[10]==-1 && orientation[14]==1);
    motion.reset();
    assert(!motion.orientation(sample));
    assert(padSample(0,.05,0)==0);
    assert((padSample(1,-1,0)&0xffffffff)==(1u|(1u<<29)));
    assert(touchSample(319,239,true)==0x80ef013f && !touchSample(320,239,true));
    assert(!touchSample(-1,0,true) && !touchSample(0,0,false));
    archivePages();largePageOwnership();materialImages();pausedPackPages();sceneArchiveProbes();spriteSampler();sparkStrip();modelDirectory();imageReuse();displayPasses();controlHistory();sensorHistory();systemServices();primitiveDirectory();meshPlacement();mesh();sequences();textures();audio();audioRecovery();io(argv[1]);
    std::puts("Input, textures, timed notes, mixer, file streams, save request round trip and memory bounds passed");
}
