// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include "render_journal.hpp"
#include "../offline/api.hpp"
#include "../offline/assets.hpp"
#include "oot3d/mod_pack.h"
#include "bindings.hpp"
#include "emergency.hpp"
#include "flight_trace.hpp"
#include "pool.hpp"
#include "rom_cache.hpp"
#include "heaps.hpp"
#include "ranges.hpp"
#include "events.hpp"
#include "audio.hpp"
#include "saves.hpp"
#include "aim_input.hpp"
#include "motion.hpp"
#include "controls.hpp"
#include "frame.hpp"
#include "geometry_store.hpp"
#include "ui_images.hpp"
#include "models.hpp"
#include <unordered_map>
#include <map>
#include <atomic>
#include <chrono>
#include <cstdio>
#include <string>
#include <algorithm>
#include <thread>
#include <sys/mman.h>
namespace saria::port {
struct Platform {
    using Clock=std::chrono::steady_clock;
    Memory ram;
    RenderJournal renderLog;
    // Consult the live play and player objects on the game thread only on a miss.
    void renderEvent(RenderJournal::Kind kind,const char* why,U pc,U resource,U detail=0,int status=0){
        U scene=~0u,room=~0u;
        U play=ram.get(0x5043e0);
        if(play && play<0x40000000 && ram.get(play+0x438)==play){
            scene=ram.get(play+0x104)&65535;
            U actor=ram.get(play+0x20ac);
            if(actor && actor<0x40000000 && ram.get(play+0x43c)==actor &&
               (ram.get(actor)&0xffffff)==0x020000)room=U(int8_t(ram.get(actor)>>24));
        }
        renderLog.add(kind,why,submitted,scene,room,pc,resource,detail,status);
    }
    GameHeaps heaps;
    Reservations reservations;
    RomCache romCache;
    AssetPool assetPools[2];
    AssetPool* pool(U owner){
        return owner==0x565500?assetPools:owner==0x5a2e3c?assetPools+1:nullptr;
    }
    Context main{};
    Clock::time_point epoch=Clock::now();
    static constexpr U heapLimit=Memory::heapLimit, imageBytes=0x4cb000;
    U allocated=imageBytes;
    Events events;
    bool eventsReady{};
    bool startArenas(Context& c);
    bool closePool(AssetPool& target,U tls);
    bool closeHeap(U id);
    bool defaultStorage(U tls,bool allocate,U argument,U& result);
    bool releaseReservation(U region,U owner);
    bool resizeHeap(bool contiguous,U size);
    static constexpr Wide clockTicks(std::chrono::nanoseconds elapsed) {
        // Scaling the entire nanosecond count in one duration_cast overflows
        // its intermediate multiplication about 18 minutes into a session.
        constexpr Wide rate=268111856,second=1000000000;
        if(elapsed.count()<=0)return 0;
        const Wide ns=elapsed.count();
        return (ns/second)*rate+(ns%second)*rate/second;
    }
    static constexpr Wide calendarTime(int64_t localMs) {
        constexpr int64_t first=3155673600000ll,span=3155760000000ll;
        return first+((localMs%span-first)%span+span)%span;
    }
    U language=1,settingsReaders{};
    bool inputReady{},motionEnabled{};
    bool offline{};
    bool started{},mounted{},active{},ready{};
    U accelerationEnabled{};
    U normal{},linear{};
    Assets assets{};
    ModPack mods;
    int packFd=-1; // borrowed from the session's longer-lived asset mapping
    Wide packOffset{};
    // The audio thread holds pointers into immutable, node-stable sequences.
    std::unordered_map<U,Sequence> cues;
    std::unordered_map<U,Clip> waves;
    EnvelopeBank envelopes;
    ModulationBank modulationBank;
    FieldScore fieldScore;
    const unsigned char* selectors{};
    struct SourcePolicy {
        uint8_t player,flags,curve,padding;
        float decay;
    };
    static_assert(sizeof(SourcePolicy)==8);
    const unsigned char* sourcePolicies{};
    SourcePolicy policy(U index) const {
        SourcePolicy p{};
        std::memcpy(&p,sourcePolicies+sizeof(p)*index,sizeof(p));
        return p;
    }
    void setListener(U matrix,bool initial);
    const unsigned char* ratios{};
    std::array<unsigned char,1524> lastVoice{};
    U selector(U id);
    const Sequence* resolveCue(U id,U variation);
    void requestCueTrim();
    void collectIdleCues();
    bool playField(U owner,bool intro,U fade=0);
    Audio audio;
    bool playCue(U id,U owner,int preset=-1,float rate=1.f,float volume=1.f,float pan=0,float echo=0,U fade=0,U penalty=0,bool lowPass=false);
    static constexpr U instrumentOwner=0x5b12e8,ocarinaCue=0x010004e0,timerCue=0x01000178;
    struct Instrument {
        U program{},note{},depth{};
        bool held{},pending{};
        float pitch{},gain{},modulation{};
    } instrument;
    bool instrumentRequest(Context& c);
    bool updateInstrument();
    static constexpr U musicBase=Mixer::musicBase, kokiri=0x010005a9;
    static constexpr U fieldMusic=0x01000585;
    std::array<U,4> musicIds{},fieldModes{},musicTicket{},musicFade{};
    struct MusicLevels {
        float volume{1},pitch{1},tempo{1};
        bool operator==(const MusicLevels&)const=default;
    };
    std::array<MusicLevels,4> musicLevels{};
    bool musicPlaying(U player);
    bool advanceMusic(Context& c);
    bool advanceMusicLevels();
    void finishMusic(U player);
    bool updateGroups(U mixer);
    bool startMusic(U player);
    // -1 means no pending start. Preset 0 includes the full introduction.
    std::array<int,4> pendingMusic{-1,-1,-1,-1};
    void updateMusic();
    static constexpr U birdCue=0x010005f1;
    struct NatureChannel {
        bool armed{},enabled{},playing{},dirty{},trigger{};
        U profile{},bend{},spacing{},extra{},attenuation{},layers{};
    };
    std::array<NatureChannel,16> nature{};
    bool stopNaturePlayer(U channel);
    bool updateBirds(U channel);
    bool natureCommand(U request,U channel,U variable,U value);
    bool updateNature();
    U weatherStarts{},weatherStrikes{};
    U played{},missingCues{};
    // Keep SDK player pointers out of the mapped game data. The title
    // still selects sound priority, source addresses and slot allocation.
    struct SoundSource {
        U id{},source{},group{},last{},ticket{};
        bool held{},pending{};
        U variation{};
        float pitch{1},volume{1},pan{},echo{};
        U penalty{};
        bool lowPass{};
    };
    std::array<SoundSource,32> soundSources{};
    static constexpr U sourceTable=0x5afe08,sourceStride=0xa0,sourceMask=0x54abc8;
    static constexpr U centeredSource=0x5b12b0;
    U sourceStarts{},sourceRefreshes{},sourceReleases{};
    bool soundRequest(Context& c);
    bool releaseSource(U slot,bool stop);
    bool updateSources();
    struct Effect {U settings,notify,arg;};
    Effect effects[2]{};
    std::array<U,4> delayState{};
    std::array<U,11> roomState{};
    bool updateDelay();
    Saves saves;
    GyroAim gyro;
    Motion motion;
    Controls controls;
    void* owner{};
    bool (*pump)(Platform& app){};
    std::string assetName;
    unsigned loadedAssets{};
    Clock::time_point nextDisplay{};
    bool (*waitDisplay)(Platform&){};
    Wide displayTicks{};
    bool skipInventoryWait();
    bool callback(Context& caller,U function,U arg,U& value);
    U invoke(Context& caller,U function,U arg);
    // The game can release model payloads after transfer, leaving their
    // headers resident. Keep the original immutable file slices available.
    struct Slice {const unsigned char* source; Wide bytes; ModelIndex models{}; U first{};};
    bool mapArchive(Slice& archive,const unsigned char* data,Wide size);
    void rememberFileSlice(U dest,Wide offset,U bytes,const Slice& source);
    void writeFileData(U dest,const unsigned char* data,Wide offset,U bytes,const Slice& source);
    struct File {
        Slice archive{};
        const unsigned char* data{};
        Wide length{};
        std::vector<unsigned char> buffer;
        std::string output;
        U handle{};
        bool dirty{};
        bool open()const{return data || !output.empty();}
    };
    bool flush(File& file);
    bool flushSaves();
    bool streamRequest(Context& c);
    std::array<File,64> files{};
    U fileSerial{};
    File* lookupFile(U handle){
        if(!handle || (handle&3))return nullptr;
        auto& file=files[(handle>>2)&63];
        return file.handle==handle && file.open()?&file:nullptr;
    }
    bool fileRequest(Context& c);
    bool readAsset(Context& caller,U request);
    struct Model {
        U address{};
        const unsigned char* source{};
        const ModelIndex* index{};
        ModelIndex::Entry entry{};
    };
    Model modelRecord(U at,U bytes) const;
    Model modelAt(U shape) const;
    std::map<U,Slice> archives;
    void forgetArchives(U address,Wide bytes);
    const unsigned char* originalModel(U address,U length) const;
    Frame frame,building;
    GeometryStore geometryStore;
    UiImages uiImages;
    U meshGeneration{};
    std::unordered_map<U,Frame> models;
    bool meshRequest(Context& c);
    U sceneMesh{},sceneMaterial{};
    std::array<U,fogWords> fog{};
    U fogOffset{},animatedMaterial{},colorMask{},liveColors[6]{};
    bool setLights(U state);
    bool selectFog(U state);
    U captureFog();
    bool stageColor(const Context& c);
    bool updateImage(Frame& model,Draw& draw,MaterialData& data,U slot,U address);
    bool updateMaterial(const Context& c);
    struct SceneBinding { U shape,base,indices,offsets[8]{}; };
    bool uvTransform(U source,void* rows)const;
    bool drawObject(U renderer,U pass);
    bool buildShape(U renderer,U mesh);
    bool animateMesh(Frame& mesh,U material,U track,U state);
    bool storeMesh(U handle,U payload);
    bool submitScene(U renderer);
    bool submitMesh(Frame& model,U instance,U state);
    bool poseScene(U renderer);
    bool scenePrimitive(const SceneBinding& inputs,U group,U marker,U start,U count,U indexBytes);
    bool drawScene(Context& c);
    U submitted{},drawCount{},repairedConnectors{};
    bool (*present)(Platform&,const Frame&){};
    bool draw(Context& c);
    void snapshotPauseLayers();
    void stylePause();
    bool prepareUiModel(U stack,U node,U instance,float* view,float* color);
    struct Copy {U destination,source,bytes;};
    std::vector<Copy> copies;
    size_t copied{};
    bool trimPending{},trimFramePending{};
    void recycleFrame();
    void trimMemory();
    bool drainCopies(size_t end);
    bool retireStorage(U address,U bytes,bool shrinking=false);
    size_t routed{};
    U views{};
    bool finishView(U target);
    bool copyBuffer(U destination,U source,U bytes);
    bool presentFrame();
#ifdef SARIA_VERIFY_VIEWS
    bool compareViews(U items,U first,U count)const;
#endif
    float uniforms[96][4]{};
    // Display ownership is independent of Android window availability.
    // The activity can replace its surface while the title is suspended.
    enum class Display { Initial, Owned, Released, Closed };
    Display display{Display::Initial};
    void (*releaseSurface)(Platform&){};
    void relinquishDisplay(bool close);
    U displayCallbacks[7]{};
    static constexpr U displayOwner=0x5a6f30;
    static constexpr U displayEntries[]={0x415b24,0x415b68};
    bool notifyDisplay(Context& caller,U screen);
    Emergency emergency;
#ifdef __ANDROID__
    diag::Trace flight;
    std::atomic<U> rejectedMeshes{},rejectedUi{},rejectedAudio{},lastDrawPc{},lastAudioId{};
#endif
    Wide uniformCopies{};
    Wide slots{},requests{},entries{},rawRequests{},sleeps{},sleepNanos{},tickReads{};
    bool exitRequested{}; // written and consumed on the game thread
    std::atomic_bool cancelled{};
    const char* reason="unknown platform request";
    bool initialize() {
        // Apply defaults before Android supplies its session preferences.
        extern void loadPlusLayout();
        loadPlusLayout();
        // Until the first camera bind, preserve model space. The game's
        // camera and inverse-view uploads subsequently replace these rows.
        for(U i=0;i<4;++i)uniforms[4+i][i]=uniforms[76+i][i]=1.f;
        return ram.attach(main) && saria_initialize(main.ram,main.size);
    }
    bool openAudio();
    bool dispatch(Context& c);
    static Status nativeCall(Context& c,U request,U pc);
    Status run(Context& c,U pc,Wide budget) {
        c.opaque=this;
        c.native_call=nativeCall;
        static_assert(sizeof(uniforms)==96*16);
        c.uniform_rows=uniforms;
        while(budget && !cancelled.load(std::memory_order_relaxed)) {
            if(pump && !pump(*this))return host_failure;
            c.remaining=std::min<Wide>(budget,2000000);
            ++entries;
#ifndef __ANDROID__
            c.uniform_copies=0;
#endif
            const Status rc=saria_start(&c,pc);
#ifndef __ANDROID__
            uniformCopies+=c.uniform_copies;
#endif
            slots+=c.dispatched;
            budget-=std::min(budget,c.dispatched);
            if(rc==timeslice){pc=c.fault_pc;continue;}
#ifdef SARIA_EMERGENCY_JIT
            // A normal callback returns to a sentinel outside game text.
            // Never retry a timeout, native service or memory failure.
            if(rc==unsupported || (rc==bad_target && c.missing_target!=0xfffffff0u)){
                if(U recovered=emergency.resume(c,rc,slots,budget)){
                    slots+=recovered;
                    budget-=recovered;
                    pc=c.fault_pc;
                    continue;
                }
            }
#endif
            if(rc==kernel_call){
                ++rawRequests;
                reason="unbound system call";
                return host_failure;
            }
            return rc;
        }
        return limit;
    }
};
}
