// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include "performance.hpp"
#include "output_rate.hpp"
#include <atomic>
#ifdef __ANDROID__
#include <aaudio/AAudio.h>
#endif

namespace saria::port {
// Only the game thread owns the output stream. The platform error
// callback sets one flag, since AAudio forbids closing from that callback.
template<class Source>
struct GameStream {
#ifdef __ANDROID__
    AAudioStream* stream{};
    Source* source{};
    OutputRate conversion;
    unsigned channels{};
    bool floating{};
    uint64_t previousCallback{};
    int32_t lastXruns{};
    unsigned pollCount{};
    void pollUnderruns(){
        if(!stream || ++pollCount<10)return;
        pollCount=0;
        const int32_t count=AAudioStream_getXRunCount(stream);
        if(count<0)return;
        source->hasXruns=true;
        if(count>lastXruns){
            source->underruns+=count-lastXruns;
            source->totalXruns+=count-lastXruns;
        }
        lastXruns=count;
    }
    void write(void* buffer,int frames);
#endif
    bool start(Source& mixer,std::atomic_bool& failed);
    bool pause(bool paused);
    bool disconnected()const;
    void close();
};
template<class Output,class Source,class Storage=Source>
class GamePlayback {
    bool opened{},attached{},paused{};
    unsigned retry{};
    std::atomic_bool failed{};
    Output output;
    void detach(){
        if(attached)output.close();
        attached=false;
        retry=0;
        failed.store(false,std::memory_order_release);
    }
    void recover(){
        // The route can already be disconnected before AAudio dispatches
        // its error callback. Only this game thread may close the stream.
        if(failed.load(std::memory_order_acquire) || (attached && output.disconnected()))detach();
        if(!attached && !retry){
            attached=output.start(mixer,failed);
            if(!attached)retry=15;
        }
    }
public:
    Storage mixer;
    GamePlayback()=default;
    explicit GamePlayback(Source& source):mixer(source){}
    GamePlayback(const GamePlayback&)=delete;
    GamePlayback& operator=(const GamePlayback&)=delete;
    bool open(){
        // The route can be unavailable at launch, e.g. during a headset
        // switch. Use the same retry and silent clock as a later disconnect.
        if(!opened){
            opened=true;
            recover();
        }
        return true;
    }
    void pause(bool suspend){
        if(!opened || paused==suspend)return;
        paused=suspend;
        if(attached && (failed.load(std::memory_order_acquire) || !output.pause(suspend)))detach();
        if(!paused){
            retry=0;
            recover();
        }
    }
    void service(){
        if(!opened || paused)return;
        recover();
        if(attached){
#ifdef __ANDROID__
            if constexpr(requires{output.pollUnderruns();})output.pollUnderruns();
#endif
            return;
        }
        // No callback can consume commands while the route is unavailable.
        // Advance one game frame silently to preserve cue timing and avoid
        // filling the mixer queue. No mixer state is reset when reconnecting.
        if(retry)--retry;
        float scratch[512];
        for(unsigned left=Source::rate/30;left;){
            const unsigned n=left<256?left:256;
            mixer.render(scratch,n);
            left-=n;
        }
    }
    void close(){detach();opened=paused=false;}
    ~GamePlayback(){close();}
};
#ifdef __ANDROID__
template<class Source>
void GameStream<Source>::write(void* buffer,int frames){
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
template<class Source>
bool GameStream<Source>::start([[maybe_unused]] Source& mixer,[[maybe_unused]] std::atomic_bool& failed) {
#ifdef __ANDROID__
    AAudioStreamBuilder* builder{};
    if(AAudio_createStreamBuilder(&builder)!=AAUDIO_OK)return false;
    AAudioStreamBuilder_setDirection(builder,AAUDIO_DIRECTION_OUTPUT);
    AAudioStreamBuilder_setUsage(builder,AAUDIO_USAGE_GAME);
    AAudioStreamBuilder_setPerformanceMode(builder,AAUDIO_PERFORMANCE_MODE_LOW_LATENCY);
    AAudioStreamBuilder_setDataCallback(builder,
        [](AAudioStream*,void* user,void* ptr,int32_t frames)->aaudio_data_callback_result_t{
            auto& self=*static_cast<GameStream*>(user);
            const auto now=perfMicros(CLOCK_MONOTONIC);
            if(self.previousCallback)self.source->callbackGap.add(now-self.previousCallback);
            self.previousCallback=now;
            self.write(ptr,frames);
            const auto duration=perfMicros(CLOCK_MONOTONIC)-now;
            self.source->callbackTime.add(duration);
            self.source->callbackPeak.add(duration);
            self.source->bufferFrames=frames;
            ++self.source->callbacks;
            return AAUDIO_CALLBACK_RESULT_CONTINUE;
        },this);
    static_assert(std::atomic_bool::is_always_lock_free);
    AAudioStreamBuilder_setErrorCallback(builder,[](AAudioStream*,void* user,aaudio_result_t){
        static_cast<std::atomic_bool*>(user)->store(true,std::memory_order_release);
    },&failed);
    source=&mixer;previousCallback=0;lastXruns=0;
    bool started=false;
    // Prefer the original 48 kHz stereo output. Some devices expose only
    // the native route clock or a mono endpoint. Negotiate before starting.
    struct Route { int rate,channels; };
    constexpr Route routes[]={{Source::rate,2},{AAUDIO_UNSPECIFIED,2},{AAUDIO_UNSPECIFIED,1}};
    for(auto route:routes){
        AAudioStreamBuilder_setSampleRate(builder,route.rate);
        AAudioStreamBuilder_setChannelCount(builder,route.channels);
        for(auto format:{AAUDIO_FORMAT_PCM_FLOAT,AAUDIO_FORMAT_PCM_I16}){
            failed.store(false,std::memory_order_release);
            AAudioStreamBuilder_setFormat(builder,format);
            AAudioStream* candidate=nullptr;
            if(AAudioStreamBuilder_openStream(builder,&candidate)!=AAUDIO_OK)continue;
            stream=candidate;
            floating=format==AAUDIO_FORMAT_PCM_FLOAT;
            channels=AAudioStream_getChannelCount(stream);
            if(AAudioStream_getFormat(stream)==format && (channels==1 || channels==2) &&
               conversion.prepare(AAudioStream_getSampleRate(stream)) &&
               AAudioStream_requestStart(stream)==AAUDIO_OK){
                source->outputRate=AAudioStream_getSampleRate(stream);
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
template<class Source>
bool GameStream<Source>::pause([[maybe_unused]] bool paused) {
#ifdef __ANDROID__
    if(stream)return (paused?AAudioStream_requestPause(stream):AAudioStream_requestStart(stream))==AAUDIO_OK;
#endif
    return true;
}
template<class Source>
bool GameStream<Source>::disconnected()const{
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
template<class Source>
void GameStream<Source>::close(){
#ifdef __ANDROID__
    if(stream){
        AAudioStream_requestStop(stream);
        AAudioStream_close(stream);
        stream=nullptr;
    }
#endif
}
}
