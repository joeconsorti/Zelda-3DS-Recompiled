// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include "audio_effects.hpp"
#include "modulation.hpp"
#include <array>
#include <atomic>
#include <cstdint>
#include <vector>
#ifdef __ANDROID__
#include <aaudio/AAudio.h>
#include "performance.hpp"
#include "output_rate.hpp"
#endif

namespace saria::port {
// PCM belongs to the immutable asset mapping, which must outlive the mixer.
struct Clip {
    const int16_t* pcm{};
    uint32_t frames{}, rate{}, channels{}, loopStart{};
    bool loop{};
};
// Immutable after decoding. The audio callback only advances indices and
// gains. Original bank and track control bytes never enter the callback.
struct Envelope {
    const float* attack{};
    uint32_t steps{},hold{};
    float decay{},sustain{},release{};
};
class EnvelopeBank {
    struct Curve { uint32_t first,count,hold;float sustain,fall; };
    static_assert(sizeof(Curve)==20);
    std::array<Curve,128> curves{};
    std::vector<float> points;
    std::array<float,257> stereo{};
    bool hasStereo{};
public:
    const float* panCurve()const{return hasStereo?stereo.data():nullptr;}
    bool loaded()const{return !points.empty();}
    bool open(const unsigned char* data,uint64_t size);
    bool select(const unsigned char* controls,Envelope& result)const;
};
struct NoteShape {
    uint32_t target{},delay{};
    float depth{},frequency{},extent{1};
    uint32_t glideFrames{};
    double initial{1},factor{1};
};
static_assert(sizeof(NoteShape)==40);
struct NoteChange {
    uint32_t sample,gainFrames,panFrames;
    float gain,pan,targetGain,targetPan,rate;
    uint32_t target{~0u};
    float depth{},frequency{},extent{},room{},echo{};
};
static_assert(sizeof(NoteChange)==56);
struct Sequence {
    struct Note {
        uint32_t time, duration;
        Clip clip;
        float gain, pan, pitch;
        float targetGain{}, targetPan{};
        uint32_t gainFrames{}, panFrames{};
        float delaySend{};
        Envelope envelope{};
        float reverbSend{};
        NoteShape shape{};
        uint32_t firstChange{},changeCount{};
        uint16_t previous{}; // one-based preceding note in the same tie
    };
    std::vector<Note> notes;
    std::vector<NoteChange> changes;
    uint32_t group{}, repeat{}, end{};
    std::vector<uint32_t> pauses{};
    uint32_t restFrames{},restKind{},scoreFrames{};
    uint32_t playerLimit{},playerPriority{64},channelPriority{64};
    bool squaredGain{};
    const ModulationBank* controlTable{};
    const float* panCurve{};
    // Producer-only metadata. The mixer never reads or writes this field.
    bool trimCandidate{};
    bool policy(uint32_t packed,bool ranked){
        group=packed&255;
        if(!ranked)return packed<10;
        playerLimit=(packed>>8)&255;
        playerPriority=(packed>>16)&255;
        channelPriority=packed>>24;
        return group<10 && playerLimit && playerLimit<=64 && playerPriority<=127 && channelPriority<=127;
    }
};
// Each part ends at the conductor's return, including any trailing rest.
// The game thread resolves every sequence before publishing the score.
struct FieldScore {
    struct Part {const Sequence* sequence{};uint32_t frames{};};
    std::array<Part,22> parts{};
};
struct FieldCursor {
    const FieldScore* score{};
    uint32_t section{},mode{},random{};
    void advance();
};
class Mixer {
    enum class Control {Normal, Release, StopGroup, Pitch, FieldMode, SourceLevels, Delay, Reverb,
                        PauseMusic, ResumeMusic, StopMusic, MusicLevels};
    // Channel transport runs entirely on the callback thread. A suspended
    // channel retains the score cursor, samples, envelopes and effects sends.
    struct Transport {
        float gain{1},target{1},delta{};
        uint32_t remaining{};
        bool suspended{},stopping{};
        float volume{1},pitch{1};
        // Keep fractional score time across callbacks and tempo changes.
        uint32_t tempo{65536},fraction{};
        uint32_t ticks(uint32_t samples)const{
            return uint32_t((fraction+uint64_t(samples)*tempo)>>16);
        }
        uint32_t until(uint32_t ticks)const{
            if(!ticks)return 0;
            auto span=((uint64_t(ticks)<<16)-fraction+tempo-1)/tempo;
            return span>UINT32_MAX?UINT32_MAX:uint32_t(span);
        }
        void ramp(float to,uint32_t frames);
    };
    std::array<Transport,5> transport{};
    Transport* lane(uint32_t owner){
        const uint32_t offset=owner-musicBase;
        return offset<4*transport.size() && !(offset&3)?&transport[offset/4]:nullptr;
    }
    struct Voice;
    void moveMusic(const Voice& command,Transport& track);
    struct Voice {
        Clip clip{};
        uint64_t cursor{}, step{};
        uint32_t id{};
        float left{}, right{};
        const Sequence* sequence{};
        uint32_t remaining{};
        uint32_t owner{};
        float gain{},pan{},gainStep{},panStep{};
        uint32_t gainFrames{},panFrames{};
        float rateScale{1};
        uint64_t unscaledStep{};
        Control control{};
        FieldCursor field{};
        float volume{1};
        uint32_t spacing{};
        float bias{},modulation{},echo{};
        ModulationClock oscillator{};
        float delaySend{};
        Envelope envelope{};
        float reverbSend{};
        RoomMix reverb{};
        NoteShape shape{};
        double oscSin{},oscCos{1};
        const NoteChange* changes{};
        uint32_t changeCount{},elapsed{},noteSlot{};
        float bend{1};
        void automate();
        uint32_t age{};
        float amplitude{1};
        bool releasing{},squaredGain{},lowPass{};
        float history[2]{};
        uint32_t player{},priority{64},fadeIn{},penalty{},reportCue{};
        uint64_t order{};
        void advanceEnvelope();
        const float* panCurve{};
        float fromRight{},fromLeft{};
        void balance(float offset=0);
    };
    struct Track {
        const Sequence* sequence{};
        uint32_t owner{}, position{}, frame{};
        float rateScale{1};
        FieldCursor field{};
        float volume{1};
        uint32_t spacing{};
        uint32_t pauseIndex{},rest{};
        float bias{},modulation{},echo{};
        uint32_t player{};
        uint64_t order{};
        bool draining{};
        uint32_t penalty{};
        bool lowPass{};
        uint32_t reportCue{};
        uint64_t played{};
        int priority() const {return int(sequence->playerPriority)-int(penalty);}
    };
    // Twelve nature players can each have four simultaneous layers.
    std::array<Track,64> tracks{};
    uint32_t restRandom=0xbad5eed;
    std::array<Voice,64> voices{};
    // The mixer owns all filter and history state. Changes arrive through
    // the same single-producer queue as voice events, never through RAM.
    struct Delay : DelayEffect {
        static constexpr unsigned block=256;
        float sends[2*block]{};
        void process(float* stereo,unsigned count);
    } delay;
    struct Room : RoomEffect {
        float sends[Delay::block*2]{};
        void process(float* stereo,unsigned count);
    } room;
    uint32_t serial{};
    void activate(const Voice& v);
    bool continueNote(Voice& next,uint16_t previous);
    void mix(float* stereo,int frames);
    void silence(uint32_t owner);
    std::array<Voice,256> queue{};
    // A pressure request requires a point after every earlier play command.
    // The consumer then publishes only pointers, never destroys a score or
    // allocates memory. A voice may keep its automation after its track ends.
    enum : uint32_t { Idle, Requested, Published };
    std::atomic<uint32_t> capture{Idle};
    std::array<const Sequence*,std::tuple_size_v<decltype(tracks)>+
                               std::tuple_size_v<decltype(voices)>> liveCues{};
    static_assert(std::atomic<uint32_t>::is_always_lock_free);
    alignas(64) std::atomic<uint32_t> head{};
    alignas(64) std::atomic<uint32_t> tail{};
    // Publish the command cursor and live effect owners together. A game
    // thread query must distinguish "not started yet" from "finished".
    static_assert(std::atomic<uint64_t>::is_always_lock_free);
    std::atomic<uint64_t> sourceState{},musicState{};
    uint64_t order{};
    void startTrack(const Voice& command);
    std::array<std::atomic<float>,10> levels{};
    static_assert(std::atomic<float>::is_always_lock_free);
    std::atomic<float> outputLevel{1.f},gameLevel{1.f};
    bool enqueue(const Voice& v);
    bool queueDelay(unsigned frames,float gain,float smoothing,float input);
public:
#ifdef __ANDROID__
    PeakMicros callbackTime,callbackPeak,callbackGap;
    static_assert(std::atomic<uint64_t>::is_always_lock_free);
    std::array<std::atomic<uint64_t>,64> watch{};
    std::atomic<uint32_t> callbacks{},totalXruns{},bufferFrames{},outputRate{};
    uint32_t queuedCommands()const{return head.load()-tail.load();}
    std::atomic<uint32_t> underruns{};
    std::atomic_bool hasXruns{};
#endif
#ifdef TERMINA_BOOT
    // Offline only. Isolate one source in the actual callback so other
    // sounds cannot make a silent instrument pass the replay test.
    uint32_t measuredOwner{};
    double measuredEnergy{};
#endif
    Mixer(){for(auto& gain:levels)gain.store(1.f);}
    // Focus belongs to Android. Keep the ten in-game buses independent.
    // The title updates its master level every tick, independently of Android focus.
    void setGameLevel(float value){
        if(value>=0.f && value<=1.f)gameLevel.store(value,std::memory_order_relaxed);
    }
    void setOutputLevel(float value){
        if(value>=0.f && value<=1.f)outputLevel.store(value,std::memory_order_relaxed);
    }
    void setGain(unsigned group,float gain){if(group<levels.size() && gain>=0.f && gain<=8.f)levels[group].store(gain,std::memory_order_relaxed);}
    static constexpr unsigned rate=48000;
    // Single game thread producer. A repeated ID replaces the previous voice.
    static bool readPcm(Clip& clip,const unsigned char* data,uint64_t bytes);
    bool play(uint32_t id,Clip clip,float gain=1,float pan=0,float pitch=1);
    bool playPacked(uint32_t id,const unsigned char* data,uint64_t size,
                    float gain=1,float pan=0,float pitch=1);
    bool stop(uint32_t id);
    bool setReverb(ReverbSettings settings);
    bool setDelay(unsigned ms,float feedback,float damping){
        if(ms>1000 || !(feedback>=0 && feedback<=1 && damping>=0 && damping<=1))return false;
        if(damping>.95f)damping=.95f;
        return queueDelay(ms*(rate/1000),feedback,damping,1-damping);
    }
    bool setTitleDelay(unsigned ms,float feedback,float damping);
    bool releaseOwner(uint32_t owner){
        Voice v{};
        v.control=Control::Release;v.owner=owner;
        return owner && enqueue(v);
    }
    bool stopOwner(uint32_t owner){
        Voice v{};
        v.owner=owner;
        return owner && enqueue(v);
    }
    static constexpr uint32_t musicBase=0x5af450;
    bool musicActive(uint32_t slot,uint32_t ticket)const{
        auto state=musicState.load(std::memory_order_acquire);
        return slot<transport.size() && (int32_t(uint32_t(state>>32)-ticket)<0 || (state&(1u<<slot)));
    }
    bool musicLevels(uint32_t slot,float volume,float pitch,float tempo){
        Voice v{};
        v.control=Control::MusicLevels;
        v.owner=musicBase+4*slot;
        v.volume=volume;v.rateScale=pitch;v.gain=tempo;
        return slot<transport.size() && volume>=0 && volume<=8 && pitch>=.0625f && pitch<=8 &&
               tempo>=.0625f && tempo<=4 && enqueue(v);
    }
    bool musicControl(uint32_t slot,bool stop,bool pause,uint32_t frames){
        Voice v{};
        v.owner=musicBase+4*slot;
        v.control=stop?Control::StopMusic:pause?Control::PauseMusic:Control::ResumeMusic;
        v.remaining=frames;
        return slot<transport.size() && enqueue(v);
    }
    static constexpr uint32_t sourceBase=0xfa000000;
    uint32_t issued() const {return head.load(std::memory_order_relaxed);}
    bool sourceActive(uint32_t slot,uint32_t ticket) const {
        auto state=sourceState.load(std::memory_order_acquire);
        return slot<32 && (int32_t(uint32_t(state>>32)-ticket)<0 || (state&(1u<<slot)));
    }
    static bool validLevels(float pitch,float gain,float pan,float modulation){
        return pitch>=.0625f && pitch<=128 && gain>=0 && gain<=4 &&
               pan>=-1 && pan<=1 && modulation>=0 && modulation<=1.f;
    }
    bool sourceLevels(uint32_t owner,float pitch,float gain,float pan,float modulation=0,float echo=0,uint32_t penalty=0,bool lowPass=false){
        Voice v{};
        v.owner=owner;v.control=Control::SourceLevels;
        v.rateScale=pitch;v.volume=gain;v.bias=pan;
        v.modulation=modulation;v.echo=echo;v.penalty=penalty;v.lowPass=lowPass;
        return echo>=-1 && echo<=1 && owner && validLevels(pitch,gain,pan,modulation) && enqueue(v);
    }
    bool setPitch(uint32_t owner,float scale){
        Voice v{};
        v.owner=owner;v.rateScale=scale;v.control=Control::Pitch;
        return owner && scale>=.5f && scale<=2.f && enqueue(v);
    }
    bool start(uint32_t owner,const Sequence& music,float scale=1.f,float volume=1.f,
               uint32_t spacing=0,float pan=0,float modulation=0,float echo=0,uint32_t player=0,uint32_t fade=0,uint32_t penalty=0,bool lowPass=false,uint32_t reportCue=0){
        if(!validLevels(scale,volume,pan,modulation) || !(echo>=-1 && echo<=1) || spacing>127)return false;
        if(!owner || (music.notes.empty() && !music.restKind) || music.group>=levels.size())return false;
        Voice v{};
        v.reportCue=reportCue;v.sequence=&music;v.owner=owner;v.player=player;v.fadeIn=fade;v.rateScale=scale;v.volume=volume;v.spacing=spacing;
        v.bias=pan;v.modulation=modulation;v.echo=echo;v.penalty=penalty;v.lowPass=lowPass;
        return enqueue(v);
    }
    bool startField(uint32_t owner,const FieldScore& music,bool intro,uint32_t seed,uint32_t fade=0);
    bool fieldMode(uint32_t owner,uint32_t mode){
        Voice v{};
        v.owner=owner;v.control=Control::FieldMode;v.field.mode=mode;
        return owner && mode<=2 && enqueue(v);
    }
    bool stopGroup(uint32_t group){
        Voice v{};
        v.id=group;v.control=Control::StopGroup;
        return group<10 && enqueue(v);
    }
    // Called only by the producer, at most one outstanding snapshot.
    bool requestLiveCues(){
        if(capture.load(std::memory_order_relaxed)!=Idle)return false;
        capture.store(Requested,std::memory_order_release);
        return true;
    }
    template<class Collect> void collectCues(Collect collect){
        if(capture.load(std::memory_order_acquire)!=Published)return;
        collect(liveCues);
        capture.store(Idle,std::memory_order_release);
    }
    void render(float* stereo,int frames);
};
// Only the game thread owns the output stream. The platform error
// callback sets one flag, since AAudio forbids closing from that callback.
struct AudioStream {
#ifdef __ANDROID__
    AAudioStream* stream{};
    Mixer* source{};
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
        source->hasXruns.store(true,std::memory_order_relaxed);
        if(count>lastXruns){
            source->underruns.fetch_add(count-lastXruns,std::memory_order_relaxed);
            source->totalXruns.fetch_add(count-lastXruns,std::memory_order_relaxed);
        }
        lastXruns=count;
    }
    void write(void* buffer,int frames);
#endif
    bool start(Mixer& mixer,std::atomic_bool& failed);
    bool pause(bool paused);
    bool disconnected()const;
    void close();
};
template<class Output>
class Playback {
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
    Mixer mixer;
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
            if constexpr(requires { output.pollUnderruns(); })output.pollUnderruns();
#endif
            return;
        }
        // No callback can consume commands while the route is unavailable.
        // Advance one game frame silently to preserve cue timing and avoid
        // filling the mixer queue. No mixer state is reset when reconnecting.
        if(retry)--retry;
        float scratch[512];
        for(unsigned left=Mixer::rate/30;left;){
            const unsigned n=left<256?left:256;
            mixer.render(scratch,n);
            left-=n;
        }
    }
    void close(){detach();opened=paused=false;}
    ~Playback(){close();}
};
using Audio=Playback<AudioStream>;
}
