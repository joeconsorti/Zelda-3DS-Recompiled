// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#define far
#include <mmsystem.h>
#undef far
#include <algorithm>
#include <atomic>
#include <cmath>
#include <chrono>
#include <thread>
namespace desktop {
class Sound {
    HWAVEOUT out{};
    HANDLE event{};
    std::thread worker;
    std::atomic_bool stop{},paused{};
#ifdef TERMINA_BOOT
    static constexpr int count=1600;
#else
    static constexpr int count=480; // 10 ms per buffer at 48 kHz
#endif
    struct Buffer { WAVEHDR header{}; short samples[count*2]{}; };
    Buffer buffers[4]{};
    unsigned cursor{};
public:
    std::atomic<unsigned> submitted{},lost{};
    bool available()const{return out!=nullptr;}
    void open(){
        event=CreateEventW(nullptr,FALSE,FALSE,nullptr);
        if(!event)return;
        WAVEFORMATEX format{WAVE_FORMAT_PCM,2,48000,192000,4,16,0};
        if(waveOutOpen(&out,WAVE_MAPPER,&format,(DWORD_PTR)event,0,CALLBACK_EVENT)!=MMSYSERR_NOERROR){
            out=nullptr;return;
        }
        for(auto& b:buffers){
            b.header.lpData=reinterpret_cast<char*>(b.samples);
            b.header.dwBufferLength=sizeof b.samples;
            if(waveOutPrepareHeader(out,&b.header,sizeof b.header)) {close();return;}
        }
    }
    // The mixer has one consumer. A full ring must never consume and throw
    // away another block of music just because the menu presents at 60 Hz.
    template<class Mixer> void start(Mixer& mixer){
        if(!out)return;
        worker=std::thread([this,&mixer]{
            using namespace std::chrono;
            constexpr auto block=microseconds(count*1000000LL/48000);
            auto next=steady_clock::now();
            float pcm[count*2];
            while(!stop){
                if(!paused){
                    // A driver returning buffers early must not accelerate music.
                    // Allow one ring of lead, with no catch-up burst after a pause.
                    auto now=steady_clock::now();
                    if(now>next+4*block)next=now;
                    for(unsigned i=0;i<std::size(buffers) && !stop && !paused;++i){
                        if(next>steady_clock::now()+3*block)break;
                        if(buffers[cursor].header.dwFlags&WHDR_INQUEUE)break;
                        mixer.render(pcm,count);
                        if(!push(pcm))break;
                        next+=block;
                    }
                }
                auto wait=ceil<milliseconds>(next-steady_clock::now()-3*block).count();
                WaitForSingleObject(event,paused?20:DWORD(std::clamp<long long>(wait,2,12)));
            }
        });
    }
    bool push(const float* samples){
        if(!out)return false;
        auto& b=buffers[cursor];
        if(b.header.dwFlags&WHDR_INQUEUE){++lost;return false;}
        for(unsigned i=0;i<count*2;++i){
            float v=samples[i];
            b.samples[i]=std::isfinite(v)?short(std::clamp(v,-1.f,1.f)*32767):0;
        }
        if(waveOutWrite(out,&b.header,sizeof b.header)){++lost;return false;}
        cursor=(cursor+1)%std::size(buffers);
        submitted+=count;
        return true;
    }
    void suspend(bool pause){
        if(!out || paused.exchange(pause)==pause)return;
        if(pause)waveOutPause(out);
        else{waveOutRestart(out);SetEvent(event);}
    }
    void close(){
        stop=true;
        if(event)SetEvent(event);
        if(worker.joinable())worker.join();
        if(out){
            waveOutReset(out);
            for(auto& b:buffers)if(b.header.dwFlags&WHDR_PREPARED)
                waveOutUnprepareHeader(out,&b.header,sizeof b.header);
            waveOutClose(out);out=nullptr;
        }
        if(event){CloseHandle(event);event=nullptr;}
    }
    ~Sound(){close();}
};
}
