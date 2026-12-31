// SPDX-License-Identifier: GPL-2.0-or-later
#include "../platform.hpp"
#include "../reveal_clock.hpp"
#include "../render/item_rings.hpp"
#include "../../mm_overlay.hpp"
#ifdef TERMINA_SESSION
#include "../../mm_session.hpp"
#include "oot3d/name_host.h"
#include "../../mm_atlas.hpp"
#include "../../mm_map_owl.hpp"
#include "../../mm_inventory_skin.hpp"
#include "../../mm_hud.hpp"
#include "../../mm_hd.hpp"
#include "../../mm_dialogue_options.hpp"
#include "../../mm_dek_sites.hpp"
#include "mm3d/camera_response.h"
#include "../../mm_roll_run.hpp"
#include "../../mm_pause.hpp"
#include "mm3d/classic_saving.h"
#include "mm3d/fast_time.h"
#include "mm3d/prices.h"
#include "mm3d/first_person_aim.h"
#include "mm3d/stick_controls.h"
#include "mm3d/rumble.h"
#include "mm3d/owl_sword.h"
#include "mm3d/death_penalties.h"
#include "mm3d/classic_double_time.h"
#include "mm3d/camera_distance.h"
#endif
#include "../plus_pointer.hpp"
#include "oot3d/hd_font.h"
#include "oot3d/hud_layout.h"
#include "../textures.hpp"
#include "oot3d/dpad_assets.h"
#include "oot3d/android_touch_items.h"
#include <optional>
#include "../pack_pages.hpp"
#include <sys/mman.h>
#include "display_clock.hpp"
#include "../controls.hpp"
#include "../render/device.hpp"
#include "../render/window_copy.hpp"
#include "../presentation.hpp"
#include <android/native_window_jni.h>
#include <android/asset_manager_jni.h>
#include <android/keycodes.h>
#include <android/asset_manager.h>
#include <android/configuration.h>
#include <android/looper.h>
#include <android/sensor.h>
#include <android/log.h>
#include <condition_variable>
#include <mutex>
#include <memory>
#include <unistd.h>
#include <time.h>
#include <new>
namespace saria::port {
namespace {
#ifdef TERMINA_SESSION
struct InputVerifier {
    JNIEnv* env;
    jclass type;
    jmethodID digest;
    static bool verify(void* owner,const char* name,const void* bytes,size_t length){
        struct Pin {const char* name;size_t bytes;const char* hex;};
        static constexpr Pin pins[]={
#include "mm_pins.inc"
        };
        auto& v=*static_cast<InputVerifier*>(owner);
        auto* env=v.env;
        for(const auto& pin:pins){
            if(strcmp(pin.name,name) || pin.bytes!=length)continue;
            jobject input=env->NewDirectByteBuffer(const_cast<void*>(bytes),jlong(length));
            if(!input)return false;
            jstring expected=env->NewStringUTF(pin.hex);
            bool ok=expected && env->CallStaticBooleanMethod(v.type,v.digest,input,expected);
            if(expected)env->DeleteLocalRef(expected);
            env->DeleteLocalRef(input);
            return ok && !env->ExceptionCheck();
        }
        return false;
    }
};
#else
struct Mapping {
    void* base=MAP_FAILED;
    size_t length{};
    int fd=-1;
    off64_t offset{};
    ~Mapping(){
        if(base!=MAP_FAILED)munmap(base,length);
        if(fd>=0)close(fd);
    }
    void trim(const Assets& pack)const{
        if(base==MAP_FAILED)return;
        const long page=sysconf(_SC_PAGESIZE);
        if(page<=0)return;
        // Only the read-only APK mapping can be faulted in unchanged.
        // Private heap copies used by the game have their own lifetime.
        coldPackPages(pack,Wide(page),[](const unsigned char* start,Wide bytes){
            madvise(const_cast<unsigned char*>(start),bytes,MADV_DONTNEED);
        });
    }
    bool open(AAssetManager* assets, Assets& pack) {
        AAsset* file=AAssetManager_open(assets,"assets.pack",AASSET_MODE_RANDOM);
        if(!file)return false;
        off64_t size{};
        fd=AAsset_openFileDescriptor64(file,&offset,&size);
        AAsset_close(file);
        if(fd<0)return false;
        const long page=sysconf(_SC_PAGESIZE);
        if(page>0 && offset>=0 && size>0 && size<=0x100000000ll){
            const auto extra=offset%page;
            length=size+extra;
            base=mmap(nullptr,length,PROT_READ,MAP_PRIVATE,fd,offset-extra);
        }
        return base!=MAP_FAILED && saria_open_assets(&pack,
            static_cast<unsigned char*>(base)+length-size,size);
    }
};
#endif
struct Sensors {
    ASensorManager* manager{};
    ASensorEventQueue* queue{};
    const ASensor* devices[2]{};
    int axes=-1;
    int64_t since{};
    void boundary(){
        // Android sensor timestamps share the elapsed realtime clock.
        timespec t{};
        if(!clock_gettime(CLOCK_BOOTTIME,&t))since=int64_t(t.tv_sec)*1000000000+t.tv_nsec;
    }
    void start(const char* package){
        manager=ASensorManager_getInstanceForPackage(package);
        auto* loop=ALooper_prepare(ALOOPER_PREPARE_ALLOW_NON_CALLBACKS);
        if(!manager || !loop)return;
        queue=ASensorManager_createEventQueue(manager,loop,1,nullptr,nullptr);
        if(!queue)return;
        enable(true);
    }
    const ASensor* activate(int type){
        auto* s=ASensorManager_getDefaultSensor(manager,type);
        if(!s || ASensorEventQueue_enableSensor(queue,s)!=0)return nullptr;
        ASensorEventQueue_setEventRate(queue,s,std::max(8333,ASensor_getMinDelay(s)));
        return s;
    }
    void enable(bool enabled) {
        if(!queue)return;
        if(!enabled){
            for(auto& s:devices){
                if(s)ASensorEventQueue_disableSensor(queue,s);
                s=nullptr;
            }
            return;
        }
        boundary();
        devices[0]=activate(ASENSOR_TYPE_GYROSCOPE);
        if(!devices[0])devices[0]=activate(ASENSOR_TYPE_GAME_ROTATION_VECTOR);
        if(!devices[0])devices[0]=activate(ASENSOR_TYPE_ROTATION_VECTOR);
        devices[1]=activate(ASENSOR_TYPE_ACCELEROMETER);
    }
    void drain(Motion& motion,GyroAim& aim,int rotation) {
        if(!queue)return;
        if(axes!=rotation){
            if(axes!=-1)boundary();
            motion.reset();aim={};
            axes=rotation;
        }
        ASensorEvent events[32];
        // Drain an accumulated burst after loading, without integrating stale movement.
        timespec now{};clock_gettime(CLOCK_BOOTTIME,&now);
        const auto cutoff=int64_t(now.tv_sec)*1000000000+now.tv_nsec-100000000;
        for(int batch=0;batch<8;++batch){
        auto count=ASensorEventQueue_getEvents(queue,events,32);
        if(count<=0)break;
        for(int i=0;i<count;++i){
            const auto& e=events[i];
            if(e.timestamp<since || e.timestamp<cutoff)continue;
            float x=e.data[0],y=e.data[1];
            GyroAim::screen(x,y,rotation);
            const float z=e.data[2];
            if(e.type==ASENSOR_TYPE_ACCELEROMETER){
                aim.gravity(x,y,z);motion.accelerate(x,y,z);
                continue;
            }
            const bool raw=e.type==ASENSOR_TYPE_GYROSCOPE;
            if(!raw && e.type!=ASENSOR_TYPE_GAME_ROTATION_VECTOR && e.type!=ASENSOR_TYPE_ROTATION_VECTOR)continue;
            if(GyroAim::gain.load()>=0){
                if(raw)aim.rate(x,y,z,e.timestamp);
                else aim.rotation(x,y,z,e.data[3],e.timestamp);
                // Preserve sample cadence but prevent the guest from adding
                // the same rotation again through its own aim reference.
                motion.rotate(0,0,0,1,e.timestamp);
            }else if(raw)motion.gyroscope(x,y,z,e.timestamp);
            else motion.rotate(x,y,z,e.data[3],e.timestamp);
        }
        }
    }
    ~Sensors(){if(queue)ASensorManager_destroyEventQueue(manager,queue);}
};
}
// A native session never keeps a destroyed Activity alive. Only a title
// exit requests finish(). Ordinary surface loss and destruction do not.
struct ActivityExit {
    JavaVM* vm{};
    jweak activity{};
    jmethodID ended{};
#ifdef TERMINA_SESSION
    jmethodID askName{};
    bool prompt(jlong handle){
        JNIEnv* env{};
        const bool attach=vm->GetEnv(reinterpret_cast<void**>(&env),JNI_VERSION_1_6)==JNI_EDETACHED;
        if(attach && vm->AttachCurrentThread(&env,nullptr)!=JNI_OK)return false;
        if(!env)return false;
        auto owner=env->NewLocalRef(activity);
        if(owner){
            env->CallVoidMethod(owner,askName,handle);
            env->DeleteLocalRef(owner);
        }
        bool ok=owner && !env->ExceptionCheck();
        if(env->ExceptionCheck())env->ExceptionClear();
        if(attach)vm->DetachCurrentThread();
        return ok;
    }
#endif
    bool bind(JNIEnv* env,jobject owner){
        if(!owner)return true;
        if(env->GetJavaVM(&vm)!=JNI_OK)return false;
        auto type=env->GetObjectClass(owner);
        if(!type)return false;
        ended=env->GetMethodID(type,"onGameExit","(JIIIJ)V");
#ifdef TERMINA_SESSION
        if(ended)askName=env->GetMethodID(type,"onNameRequested","(J)V");
        if(!askName){env->DeleteLocalRef(type);return false;}
#endif
        env->DeleteLocalRef(type);
        if(!ended)return false;
        activity=env->NewWeakGlobalRef(owner);
        return activity!=nullptr;
    }
    void release(jlong handle,jint status=0,jint pc=0,jint svc=0,jlong frames=0){
        if(!activity)return;
        JNIEnv* env{};
        const bool attach=vm->GetEnv(reinterpret_cast<void**>(&env),JNI_VERSION_1_6)==JNI_EDETACHED;
        if(attach && vm->AttachCurrentThread(&env,nullptr)!=JNI_OK)return;
        if(!env)return;
        if(handle){
            if(auto current=env->NewLocalRef(activity)){
                env->CallVoidMethod(current,ended,handle,status,pc,svc,frames);
                env->DeleteLocalRef(current);
            }
            if(env->ExceptionCheck()){
                __android_log_print(ANDROID_LOG_ERROR,"Saria","Activity exit notification failed");
                env->ExceptionClear();
            }
        }
        env->DeleteWeakGlobalRef(activity);
        activity=nullptr;
        if(attach)vm->DetachCurrentThread();
    }
    ~ActivityExit(){release(0);}
};
#ifdef TERMINA_SESSION
std::atomic<int> languageChoice{};
#endif
struct Session {
    uint32_t reportedRevision{}; // Android main thread only
    ActivityExit completion;
#ifdef TERMINA_SESSION
    DekText text;
    InventorySkin inventory{DekText::mapTitle};
    bool gearLinksChecked{};
    MmAtlas::State atlas{};
    LiveSession runtime;
    Platform& app;
    explicit Session(LiveSession p):runtime(std::move(p)),app(*runtime){}
#else
    Mapping mapping;
    Platform app;
#endif
    DisplayClock clock;
    std::unique_ptr<Device> gpu;
    using Step=Device::Step;
    std::atomic<Step> step{Step::Waiting};
    std::atomic<U> stopTarget{},stopLr{},stopR1{};
    std::atomic<int> failedStep{-1};
    std::atomic_bool copyOutput{};
    bool recoveringDevice{},configured{};
    int misses{};
    GameReadback bufferSize{0,0};
    std::mutex display;
    std::mutex layoutMutex;
    MmOverlay::Layout hud;
    ANativeWindow* window{};
    std::mutex mutex;
    std::condition_variable wake;
#ifdef TERMINA_SESSION
    std::string submittedName;
    bool awaitingName{};
    static bool requestName(Platform& app,std::string& out){
        auto& s=*static_cast<Session*>(app.owner);
        {
            std::lock_guard lock(s.mutex);
            if(app.cancelled || s.awaitingName)return false;
            s.awaitingName=true;
            s.submittedName.clear();
        }
        const auto at=Platform::Clock::now();
        s.presentation.invalidate(); // Never replay a file-selection pair after the applet.
        if(!s.completion.prompt(reinterpret_cast<jlong>(&s)))return false;
        std::unique_lock lock(s.mutex);
        s.wake.wait(lock,[&]{return app.cancelled || !s.awaitingName;});
        app.epoch+=Platform::Clock::now()-at;
        if(app.cancelled)return false;
        out=std::move(s.submittedName);
        lock.unlock();
        return pump(app);
    }
#endif
    std::thread thread,presenter;
    Presentation presentation;
    std::atomic_bool mistEnabled{};
    std::array<U,197> fogRow{};
#include "../mist_capture.inc"
    std::atomic_bool interpolate{true};
    std::atomic<U> interfaceFlags{};
    U effects{};
    bool expand{};
    U resolution{2},shadowSize{1024};
    Device::Picture picture;
    void updateHUD(){
        OOT3D::HUD::nativeSpan=window && expand ?
            Device::gameSpan(ANativeWindow_getWidth(window),ANativeWindow_getHeight(window),true) : 400.f;
    }
    bool filterFailed{};
    std::atomic<Wide> originals{},output{},generated{};
    ThreadBudget gameBudget;
    PeakMicros renderCPU,gpuTime;
    std::atomic<uint32_t> suppressedStarts{};
    std::string cachePath;
    std::atomic<int> warming{0};
    std::atomic<U> warmed{},cacheLoaded{};
    std::atomic_bool paused{},trimRequested{};
    std::atomic<int> rotation{};
    std::string package;
    Sensors* sensors{};
    Platform::Clock::time_point next{};
    void trimMemory(){
        if(!trimRequested.exchange(false))return;
#ifdef TERMINA_SESSION
        trimSession(app);
#else
        app.trimMemory();
#endif
        presentation.invalidate();
        // Keep foreground presentation alive. On pause presentation can
        // reconstruct the device and texture pack from the retained surface.
        std::lock_guard lock(display);
        if(paused){
            gpu.reset();
#ifndef TERMINA_SESSION
            mapping.trim(app.assets);
#endif
        }else if(gpu)gpu->requestTrim();
    }
    static bool pump(Platform& app){
        auto& session=*static_cast<Session*>(app.owner);
        if(session.paused.load(std::memory_order_relaxed)){
            auto at=Platform::Clock::now();
            app.audio.pause(true);
            session.sensors->enable(false);
            std::unique_lock lock(session.mutex);
            while(session.paused && !app.cancelled){
                session.wake.wait(lock,[&]{
                    return !session.paused || session.trimRequested || app.cancelled;
                });
                if(app.cancelled)return false;
                lock.unlock();
                session.trimMemory();
                lock.lock();
            }
            if(app.cancelled)return false;
            lock.unlock();
            session.sensors->enable(true);
            app.motion.reset();app.gyro={};
            app.audio.pause(false);
            app.epoch+=Platform::Clock::now()-at;
        }
#ifdef TERMINA_SESSION
        namespace orbit=OOT3D::OrbitCamera;
        // Scale velocity inside the native half-step, once, after the stick filter.
        constexpr float gain=1.f;
        sessionOrbit(app,orbit::enabled.load(),
            orbit::stick_x.load()*(orbit::invert_x?-gain:gain),
            orbit::stick_y.load()*(orbit::invert_y?gain:-gain));
        const auto fov=OOT3D::Camera::desired_fov.load(std::memory_order_relaxed);
        if(!sessionFov(app,unsigned(std::clamp(fov,45.f,70.f))))return false;
#endif
        if(session.trimRequested)session.trimMemory();
        if(app.inputReady){
            const auto now=Platform::Clock::now();
            if(now>=session.next){
                session.sensors->drain(app.motion,app.gyro,session.rotation);
                session.next=now+std::chrono::milliseconds(4);
            }
        }
        return !app.cancelled;
    }
    // Run with display held. A replacement window gets a new chance at
    // direct Vulkan. Never reconnect a CPU-locked producer to a swapchain.
    void retrySurface(){
        if(++misses<3)return;
        __android_log_print(ANDROID_LOG_WARN,"Saria","Switching to Vulkan readback at step %d",int(step.load()));
        step=Step::Rebuild;
        gpu.reset();
        copyOutput=true;
        configured=false;
    }
    bool postPixels(){
        step=Step::Copy;
        if(!configured){
            if(!bufferSize.width || ANativeWindow_setBuffersGeometry(window,bufferSize.width,
                    bufferSize.height,WINDOW_FORMAT_RGBX_8888)!=0)return false;
            configured=true;
        }
        ANativeWindow_Buffer out{};
        if(ANativeWindow_lock(window,&out,nullptr)!=0)return false;
        const bool ok=out.format==WINDOW_FORMAT_RGBX_8888 &&
            bufferSize.copy(out.bits,out.width,out.height,out.stride,gpu->pixels());
        return ANativeWindow_unlockAndPost(window)==0 && ok;
    }
    // Caller owns display. Surface recovery and first boot must use the
    // same device, render passes, formats and optional effect settings.
    bool ensureDevice(bool copy){
        if(!copy && gpu && !gpu->hasSurface()){
            step=Step::Window;
            if(!gpu->attachSurface(window)){
                const bool stale=gpu->needsSurface();
                gpu.reset();
                if(stale){retrySurface();return true;}
            }
        }
        if(!gpu){
            step=Step::DeviceSetup;
            gpu=std::make_unique<Device>();
            gpu->renderLog=&app.renderLog;
            gpu->progress=&step;
            gpu->pipelineStore.path=cachePath;
#ifdef TERMINA_SESSION
            static_assert(Device::view==Device::View::Game);
#else
            gpu->view=Device::View::Game;
#endif
            if(copy){
                if(!configured)bufferSize=GameReadback(ANativeWindow_getWidth(window),ANativeWindow_getHeight(window));
                if(!gpu->readbackSize(bufferSize.width,bufferSize.height)){gpu.reset();return false;}
            }
            gpu->expand=expand;
            gpu->shadowSize=shadowSize;
            gpu->picture=picture;
            gpu->resolution=copy||filterFailed?0:resolution;
            gpu->features=filterFailed?0:(copy?effects&Device::Grass:effects);
            if(!gpu->init(copy?nullptr:window,UINT32_MAX,(gpu->features&(15|Device::Mist))!=0)){
                if(gpu->features || gpu->resolution){
                    filterFailed=true;
                    gpu.reset();
                    return true;
                }
                gpu.reset();
                if(copy)return false;
                retrySurface();
                return true;
            }
#ifdef TERMINA_SESSION
            gpu->bindPack(sessionScene(app),&app.mods);
#else
            gpu->bindPack(app.assets);
#endif
        }
        return true;
    }
    void prepareGraphics(){
        // Run on the game worker before starting the game clock. The
        // presentation thread has no frame yet. Release display between
        // pipelines so pause, detach, settings and cancellation can proceed.
        uint64_t start=0;
        long baseline=0;
        for(;;){
            {
                std::unique_lock lock(mutex);
                wake.wait(lock,[&]{return !paused || app.cancelled;});
                if(app.cancelled)return;
            }
            std::unique_lock lock(display);
            if(paused)continue;
            if(!window)return;
            if(!ensureDevice(copyOutput.load()) || !gpu)return;
            if(!start){
                start=diag::now();
                rusage r{};
                if(!getrusage(RUSAGE_SELF,&r))baseline=r.ru_maxrss;
            }
            cacheLoaded=gpu->loadedBytes;
            const bool ok=gpu->warmStep();
            warmed=gpu->warmDone;
            warming=int(gpu->warmDone*100/Device::warmTotal);
            rusage r{};
            const bool large=baseline>0 && !getrusage(RUSAGE_SELF,&r) &&
                r.ru_maxrss-baseline>192*1024;
            const auto ms=(diag::now()-start)/1000;
            if(!ok || large || ms>15000 || trimRequested || gpu->warmDone==Device::warmTotal){
                const bool saved=ok && !large && !trimRequested && gpu->savePipelines();
                __android_log_print(ANDROID_LOG_INFO,"TerminaPerf",
                    "Graphics startup %u/%u in %llu ms, cache %u bytes, saved %d, pressure %d, ok %d",
                    gpu->warmDone,Device::warmTotal,(unsigned long long)ms,gpu->loadedBytes,saved,large,ok);
                if(gpu->deviceLost())gpu.reset();
                return;
            }
        }
    }
    U interpolationUs{};
    bool draw(const Frame& frame,bool generatedFrame,Wide epoch){
        const auto startDraw=diag::now();
        std::lock_guard lock(display);
        if(!window || paused || !presentation.valid(epoch))return true;
        const bool copy=copyOutput.load();
        if(!ensureDevice(copy))return false;
        if(!gpu)return true;
        const auto beginCPU=perfMicros(CLOCK_THREAD_CPUTIME_ID);
        const auto startRender=diag::now();
        const auto bytes=gpu->uploadedBytes(), meshes=gpu->geometryBytes(), images=gpu->imageBytes();
        const auto priorSkipped=gpu->skippedPipelines;
        const bool rendered=gpu->render(frame,generatedFrame);
        if(gpu->skippedPipelines!=priorSkipped)app.rejectedPipelines+=gpu->skippedPipelines-priorSkipped;
        const auto endRender=diag::now();
        const auto& stages=gpu->stages;
        const diag::Faults faults;
        const U stamp=app.flight.stamp();
        if(gpu->probeReady){
            std::copy(gpu->fogProbes.begin(),gpu->fogProbes.end(),fogRow.begin()+5);
            app.flight.fog.push(fogRow);
        }
        if(gpu->probeSubmitted){
            fogRow[0]=stamp;fogRow[1]=U(presentation.sourceSequence());fogRow[2]=U(generatedFrame);
            fogRow[3]=gpu->mistTrace;fogRow[4]=frame.mist.scene;
        }
        app.flight.renders.push({stamp,U(presentation.sourceSequence()),U(generatedFrame),
            U(frame.draws.size()),interpolationUs,U(startRender-startDraw),U(endRender-startRender),
            U(perfMicros(CLOCK_THREAD_CPUTIME_ID)-beginCPU),gpu->gpuMicros,stages.pipeline,
            stages.created,stages.firstPipeline,stages.terrain,stages.fence,stages.upload,
            stages.acquire,stages.submit,stages.present,U(gpu->uploadedBytes()-bytes),
            U(gpu->geometryBytes()-meshes),U(gpu->imageBytes()-images),
            U(rendered)|(U(gpu->presented())<<1)|(U(copy)<<2)|(gpu->features<<8)|gpu->mistTrace,
            faults.minor,faults.major,faults.preempt,gpu->vendorId,gpu->deviceId,gpu->driverVersion,
            gpu->picture.mistHeight,gpu->mistCells[0],gpu->mistCells[1],gpu->mistCells[2],
            gpu->mistCells[3],gpu->mistCells[4]});
        if(endRender-startDraw>75000)app.flight.triggers.fetch_or(8,std::memory_order_relaxed);
        if(rendered){
            const auto endCPU=perfMicros(CLOCK_THREAD_CPUTIME_ID);
            if(beginCPU && endCPU>=beginCPU)renderCPU.add(endCPU-beginCPU);
            gpuTime.add(gpu->gpuMicros);
            if(copy){
                if(!postPixels())return true;
            }else if(!gpu->presented()){
                // A timed-out acquire has no outstanding image. A pending
                // fence, however, must finish before retiring its resources.
                if(step.load()==Step::Acquire)retrySurface();
                return true;
            }
            step=Step::Posted;
            ++output;
            if(generatedFrame)++generated;
            recoveringDevice=false;
            misses=0;
            return true;
        }
        if(gpu->needsRebuild()){
            step=Step::Rebuild;
            gpu.reset();
            if(recoveringDevice)return false;
            recoveringDevice=true;
            return true;
        }
        if(copy || !gpu->needsSurface())return false;
        if(!gpu->detachSurface())gpu.reset();
        retrySurface();
        return true;
    }
    void presentLoop(){
        int64_t stamp=0,interval=0;
        while(!app.cancelled){
            const auto status=clock.panel(stamp,interval);
            if(status==DisplayClock::Stopped)break;
            if(status==DisplayClock::Paused){
                presentation.clear();
                clock.awaitResume();
                stamp=0;
                continue;
            }
            const auto before=diag::now();
            const auto out=presentation.next(stamp,interval,interpolate.load());
            interpolationUs=diag::now()-before;
            if(out.frame && !draw(*out.frame,out.generated,out.epoch)){
                __android_log_print(ANDROID_LOG_ERROR,"Saria","Vulkan presentation failed at step %d",int(step.load()));
                failedStep=int(step.load());
                step=Step::Failed;
                {std::lock_guard lock(mutex);app.cancelled=true;}
                app.events.stop();
                wake.notify_all();
                break;
            }
        }
    }
    void play(){
        prepareGraphics();
        warming=-1;
        if(app.cancelled)return;
        app.waitDisplay=[](Platform& app){
            auto& s=*static_cast<Session*>(app.owner);
#ifdef TERMINA_SESSION
            if(!s.paused && !app.cancelled && sessionHiddenPulse(app))return true;
#endif
            for(;;){
                switch(s.clock.wait()){
                case DisplayClock::Pulse:return true;
                case DisplayClock::Stopped:return false;
                case DisplayClock::Paused:
                    s.gameBudget.reset();
                    if(!pump(app))return false;
                    break;
                case DisplayClock::Unavailable:
                    // Keep the session usable if Android withdraws vsync.
                    app.waitDisplay=nullptr;
                    app.nextDisplay=Platform::Clock::now()+std::chrono::nanoseconds(16666667);
                    return !app.cancelled;
                }
            }
        };
        app.releaseSurface=[](Platform& app){
            auto& s=*static_cast<Session*>(app.owner);
            std::lock_guard lock(s.display);
            s.presentation.invalidate();
            s.gpu.reset();
        };
        app.present=[](Platform& app,const Frame&){
            auto& s=*static_cast<Session*>(app.owner);
            MmOverlay::Layout snapshot;
            {std::lock_guard lock(s.layoutMutex); snapshot=s.hud;}
#ifdef TERMINA_SESSION
            auto next=MmAtlas::capture(PlusMemory{app.ram},app.frame.dekPage==Frame::Map,1);
            int hearts=next[MmAtlas::Hearts];
            snapshot.twoHeartRows=hearts>160 && hearts<=320;
            snapshot.compact=next[MmAtlas::Hud] && hearts>=48 && hearts<=320 && !(hearts%16);
#endif
            const auto beforeUi=diag::now();
            const auto status=MmOverlay::compose(app.frame,snapshot);
#ifdef TERMINA_SESSION
            if(sessionMenuHold(app))return !app.cancelled;
            if(MmAtlas::coversFrame(next,snapshot.atlas)){
                // Keep the last non-map surface until the overlay is drawn.
                // Native cursor, prompt and warp updates still run every tick.
                {std::lock_guard lock(s.layoutMutex);s.atlas=next;}
                s.interfaceFlags=(1u<<24)|U(app.frame.pausePage)|(U(app.frame.pauseTabs)<<4);
                return !app.cancelled;
            }
            next[MmAtlas::Hud]=int(status.compactHud);
            if(status.compactHud && (snapshot.touchControls || snapshot.touch))next[MmAtlas::Hud]|=16;
            dekVm=s.completion.vm;
            bool notebookTabs=false;
            if(InventorySkin::supported(app.frame.dekPage) &&
               (app.frame.dekPage!=Frame::Map || MmAtlas::localMap(PlusMemory{app.ram}))){
                const PlusMemory mem{app.ram};
                int day=mem.Read(MmAtlas::save+0x14).value_or(1);
                int minutes=int((mem.Read(MmAtlas::save+0x20).value_or(0)&65535)*1440/65536);
                bool styled=s.inventory.apply(app.frame,day,minutes);
                if(styled && app.frame.dekPage==Frame::Map)app.frame.pauseTabs=true;
                notebookTabs=styled && InventorySkin::book(app.frame.dekPage);
                if(styled && app.frame.dekPage==Frame::Gear &&
                   !s.gearLinksChecked && mem.Read(0x5a58d4)==InventorySkin::gearLinks){
                    constexpr U bytes=4*InventorySkin::gearCount;
                    if(auto* links=app.ram.at(InventorySkin::gearLinks,bytes)){
                        InventorySkin::placeQuestLinks({links,bytes});
                        s.gearLinksChecked=true;
                    }
                }
            }
            s.text.apply(app.frame);
            dekVm=nullptr;
#endif
            U controls=U(app.frame.pausePage)|(U(app.frame.pauseTabs)<<4);
#ifdef TERMINA_SESSION
            if(notebookTabs)controls|=16; // same footer-present bit as the inventory
            // ReturnToStart owns its confirmation controls even during fades.
            if(app.frame.dekPage==Frame::Modal)
                controls=MmHud::resetChoice(app.ram)?32u:33u;
#endif
            const auto beforeQueue=diag::now();
            auto& tr=app.flight;
            auto& mix=app.audio.mixer;
            U wings=0;
            for(const auto& d:app.frame.draws)
                if(d.params.texel==(preparedTexture|58074760u/4) && d.count==24)++wings;
            const U draws=app.frame.draws.size();
            const U state=U(status.gameplay)|(U(status.panel)<<1)|(U(app.frame.startupPrompt)<<2)
                |(U(app.frame.tatl)<<3)|(U(app.frame.dekPage)<<8);
            app.frame.mist=s.captureMist(app);
            if(!s.presentation.submit(app.frame,app.displayTicks))return !app.cancelled;
            const auto end=diag::now(),cpu=perfMicros(CLOCK_THREAD_CPUTIME_ID);
            const U gap=tr.previous?U(end-tr.previous):0;
            if(status.gameplay && gap>75000)tr.triggers.fetch_or(4,std::memory_order_relaxed);
            if(status.gameplay && wings && !tr.previousWings)tr.triggers.fetch_or(16,std::memory_order_relaxed);
            tr.previousWings=wings;
            const diag::Faults faults;
            tr.games.push({tr.stamp(),++tr.sequence,app.submitted,gap,tr.lastCpu?U(cpu-tr.lastCpu):0,
                tr.geometry,tr.request,tr.sound,U(beforeQueue-beforeUi),U(end-beforeQueue),draws,wings,
                tr.fairy,tr.dash,app.sourceStarts,app.suppressedSourceStarts,app.mergedFairyStarts,
                mix.queuedCommands(),mix.callbacks.load(),mix.callbackPeak.take(),mix.callbackGap.take(),
                mix.hasXruns.load()?mix.totalXruns.load():~0u,mix.bufferFrames.load(),mix.outputRate.load(),state,
                faults.minor,faults.major,faults.preempt});
            tr.lastCpu=cpu;tr.previous=end;
            tr.geometry=tr.sound=tr.request=tr.dash=tr.fairy=0;
#ifdef TERMINA_SESSION
            {std::lock_guard lock(s.layoutMutex);s.atlas=next;}
#endif
            s.interfaceFlags=(U(status.panel)<<24)|(U(status.gameplay)<<25)|(status.shoulderMask<<26)|controls;
            s.gameBudget.sample();
            s.suppressedStarts.store(app.suppressedSourceStarts,std::memory_order_relaxed);
            ++s.originals;
            return !app.cancelled;
        };
        GyroAim::received=0;GyroAim::applied=0;
        Sensors local;
        local.start(package.c_str());
        sensors=&local;
        app.owner=this;app.pump=pump;
        app.events.onInterrupt(&app,[](void* app){
            return pump(*static_cast<Platform*>(app));
        });
        app.epoch=Platform::Clock::now();
#ifdef TERMINA_SESSION
        const auto rc=playSession(app,requestName);
#else
        const auto rc=app.run(app.main,Memory::base,~Wide{});
#endif
        if(!app.cancelled && !(app.titleRequested && rc==ok))
            __android_log_print(ANDROID_LOG_ERROR,"Saria","Stopped %u at %08x import %x (%s) asset %s",
                rc,app.main.fault_pc,app.main.svc,app.reason,app.assetName.c_str());
        stopTarget=app.main.missing_target;stopLr=app.main.r[14];stopR1=app.main.r[1];
        app.audio.close();
        sensors=nullptr;
        const auto handle=reinterpret_cast<jlong>(this);
        if(app.titleRequested && rc==ok && failedStep<0 && !app.cancelled)completion.release(handle,0x5449544c);
        else if(app.exitRequested)completion.release(handle);
        else if(failedStep>=0 || !app.cancelled){
            // Only the game thread calls Java. A renderer failure wakes this
            // thread and never races a second callback during teardown.
            completion.release(handle,failedStep>=0?-1-failedStep.load():int(rc?rc:host_failure),
                               app.main.fault_pc,app.main.svc,originals.load());
        }
    }
    ~Session(){
        {std::lock_guard lock(mutex);app.cancelled=true;}
        app.events.stop();
        clock.stop();
        wake.notify_all();
        if(thread.joinable())thread.join();
        if(presenter.joinable())presenter.join();
        gpu.reset();
        if(window)ANativeWindow_release(window);
    }
};
#define API extern "C" __attribute__((visibility("default")))
static Session* createSession(ANativeWindow* window,AAssetManager* manager,const char* files,
                              const char* package,JNIEnv* env,jobject owner,jlong reportId=0,unsigned seed=0){
    if(!window || !manager || !files || !package)return nullptr;
#ifdef TERMINA_SESSION
    if(!env || !owner)return nullptr;
    auto type=env->GetObjectClass(owner);
    if(!type)return nullptr;
    InputVerifier v{env,type,env->GetStaticMethodID(type,"verifyCompiledInput","(Ljava/nio/ByteBuffer;Ljava/lang/String;)Z")};
    if(!v.digest)return nullptr;
    auto runtime=openSession(files,InputVerifier::verify,&v,seed);
    env->DeleteLocalRef(type);
    if(!runtime)return nullptr;
    auto s=new(std::nothrow) Session(std::move(runtime));
#else
    auto s=new(std::nothrow) Session();
#endif
    if(!s)return nullptr;
    s->package=package;
    if(reportId>0){
        const auto path=std::string(files)+"/mm-reports/"+std::to_string(reportId)+".cpu";
        s->app.emergency.log.openNew(path.c_str());
    }
    s->cachePath=std::string(files)+"/mm3d-vulkan-12.bin";
    ANativeWindow_acquire(window);
    s->window=window;
#ifndef TERMINA_SESSION
    if(!s->mapping.open(manager,s->app.assets) || !s->app.saves.openDirectory(files) ||
       !s->app.initialize()){
        delete s;
        return nullptr;
    }
#endif
    auto* config=AConfiguration_new();
    if(config){
        char language[2]{};
        AConfiguration_fromAssetManager(config,manager);
        AConfiguration_getLanguage(config,language);
        if(!std::memcmp(language,"fr",2))s->app.language=2;
        if(!std::memcmp(language,"es",2))s->app.language=5;
        AConfiguration_delete(config);
    }
#ifdef TERMINA_SESSION
    if(int choice=languageChoice.load())s->app.language=choice==3?5:choice;
#endif
#ifndef TERMINA_SESSION
    s->app.packFd=s->mapping.fd;
    s->app.packOffset=Wide(s->mapping.offset);
#endif
    if(!s->completion.bind(env,owner)){
        delete s;
        return nullptr;
    }
    // surfaceChanged may occur before onResume. Wait for the activity's
    // first ready + resumed notification before entering the game. Native
    // callers without an activity already own an active window.
    if(owner){
        s->paused=true;
        s->clock.enable(false);
        s->app.audio.mixer.setOutputLevel(0.f);
    }
    s->clock.start();
    s->presenter=std::thread(&Session::presentLoop,s);
    s->thread=std::thread(&Session::play,s);
    return s;
}
#ifndef TERMINA_SESSION
API Session* saria_create(ANativeWindow* window,AAssetManager* manager,const char* files,const char* package){
    return createSession(window,manager,files,package,nullptr,nullptr);
}
#endif
API void saria_resume(Session* s,bool active,int rotation){
    if(!s)return;
    OOT3D::Rumble::running=active;
#ifdef TERMINA_SESSION
    if(!active)MM3D::Rumble::Clear();
#endif
    if(!active){
        OOT3D::OrbitCamera::stick_x=0;
        OOT3D::OrbitCamera::stick_y=0;
        s->app.controls.reset();s->presentation.invalidate();}
    {std::lock_guard lock(s->mutex);s->paused=!active;s->rotation=rotation&3;}
    if(!active)s->app.events.interrupt();
    s->clock.enable(active);
    s->wake.notify_one();
}
// The activity supplies a coherent key/axis snapshot, including hat directions.
API void saria_input(Session* s,const int* keys,size_t count,float x,float y,
                     int touchX,int touchY,bool touching){
    if(!s || s->paused || (!keys && count))return;
    constexpr int binding[]={AKEYCODE_BUTTON_A,AKEYCODE_BUTTON_B,AKEYCODE_BUTTON_SELECT,
        AKEYCODE_BUTTON_START,AKEYCODE_DPAD_RIGHT,AKEYCODE_DPAD_LEFT,AKEYCODE_DPAD_UP,
        AKEYCODE_DPAD_DOWN,AKEYCODE_BUTTON_R1,AKEYCODE_BUTTON_L1,AKEYCODE_BUTTON_X,
        AKEYCODE_BUTTON_Y,AKEYCODE_BUTTON_L2,AKEYCODE_BUTTON_R2};
    U buttons=0;
    for(size_t i=0;i<count;++i)
        for(size_t j=0;j<std::size(binding);++j)
            if(keys[i]==binding[j])buttons|=1u<<j;
    // Java maps both the inventory and the quick actions to original
    // touchscreen coordinates. Keep simultaneous physical buttons intact.
    s->app.controls.publish(padSample(buttons,x,y,0.f),touchSample(touchX,touchY,touching));
}
API void saria_destroy(Session* s){delete s;}
}

namespace saria::port {
API JNIEXPORT jlong JNICALL Java_org_saria_termina_GameActivity_start(
    JNIEnv* env,jobject owner,jobject surface,jobject assets,jstring files,jstring package,jlong reportId,jint seed){
    auto* window=ANativeWindow_fromSurface(env,surface);
    if(!window)return 0;
    const char* dir=env->GetStringUTFChars(files,nullptr);
    const char* id=dir?env->GetStringUTFChars(package,nullptr):nullptr;
    auto* session=id?createSession(window,AAssetManager_fromJava(env,assets),dir,id,env,owner,reportId,seed):nullptr;
    if(id)env->ReleaseStringUTFChars(package,id);
    if(dir)env->ReleaseStringUTFChars(files,dir);
    ANativeWindow_release(window);
    return reinterpret_cast<jlong>(session);
}
#ifdef TERMINA_SESSION
using NameGrid=saria::naming::Grid;
API JNIEXPORT jlong JNICALL Java_org_saria_termina_GameActivity_nameOpen(
    JNIEnv* env,jclass,jobject manager){
    auto* assets=AAssetManager_fromJava(env,manager);
    if(!assets)return 0;
    auto* asset=AAssetManager_open(assets,"map/latin.ttf",AASSET_MODE_BUFFER);
    if(!asset)return 0;
    auto grid=std::make_unique<NameGrid>();
    if(auto* data=AAsset_getBuffer(asset))
        grid->init(static_cast<const unsigned char*>(data),AAsset_getLength(asset));
    AAsset_close(asset);
    return grid->ready?reinterpret_cast<jlong>(grid.release()):0;
}
API JNIEXPORT jstring JNICALL Java_org_saria_termina_GameActivity_nameInput(
    JNIEnv* env,jclass,jlong handle,jint op,jint a,jint b){
    auto* grid=reinterpret_cast<NameGrid*>(handle);
    if(!grid || !grid->event(op,a,b))return nullptr;
    return env->NewStringUTF(grid->result().c_str());
}
API JNIEXPORT void JNICALL Java_org_saria_termina_GameActivity_nameDraw(
    JNIEnv* env,jclass,jlong handle,jint width,jint height,jintArray colors){
    auto* grid=reinterpret_cast<NameGrid*>(handle);
    if(!grid || width<1 || height<1 || width>1920 || height>1080 ||
       !colors || env->GetArrayLength(colors)<width*height)return;
    grid->resize(width,height);
    grid->draw();
    env->SetIntArrayRegion(colors,0,width*height,reinterpret_cast<const jint*>(grid->pixels.data()));
}
API JNIEXPORT void JNICALL Java_org_saria_termina_GameActivity_nameClose(
    JNIEnv*,jclass,jlong handle){
    delete reinterpret_cast<NameGrid*>(handle);
}
#endif
API JNIEXPORT void JNICALL Java_org_saria_termina_GameActivity_submitName(
    JNIEnv* env,jclass,jlong handle,jstring name){
#ifdef TERMINA_SESSION
    auto* s=reinterpret_cast<Session*>(handle);
    if(!s || !name)return;
    const auto n=env->GetStringLength(name);
    if(n>8)return;
    auto* chars=env->GetStringUTFChars(name,nullptr);
    if(!chars)return;
    std::string text(chars);
    env->ReleaseStringUTFChars(name,chars);
    {
        std::lock_guard lock(s->mutex);
        if(!s->awaitingName || s->app.cancelled)return;
        s->submittedName=std::move(text);
        s->awaitingName=false;
    }
    s->wake.notify_all();
#endif
}
API JNIEXPORT void JNICALL Java_org_saria_termina_GameActivity_surface(
    JNIEnv* env,jclass,jlong handle,jobject surface){
    auto* session=reinterpret_cast<Session*>(handle);
    if(!session)return;
    auto* next=surface?ANativeWindow_fromSurface(env,surface):nullptr;
    std::lock_guard lock(session->display);
    session->presentation.invalidate();
    if(next!=session->window){
        if(session->copyOutput)session->gpu.reset();
        session->copyOutput=false;
        session->configured=false;
        session->misses=0;
        session->step=Session::Step::Window;
    }
    if(session->gpu && !session->gpu->detachSurface())session->gpu.reset();
    if(session->window)ANativeWindow_release(session->window);
    session->window=next;
    session->updateHUD();
}
API JNIEXPORT void JNICALL Java_org_saria_termina_GameActivity_active(
    JNIEnv*,jclass,jlong handle,jboolean active,jint rotation){
    saria_resume(reinterpret_cast<Session*>(handle),active,rotation);
}
API JNIEXPORT void JNICALL Java_org_saria_termina_GameActivity_hudLayout(
    JNIEnv* env,jclass,jlong handle,jfloatArray positions,jint size,jint opacity,jboolean labels,jboolean atlas,jboolean actions,jboolean vanilla){
    auto* s=reinterpret_cast<Session*>(handle);
    if(!s)return;
    MmOverlay::Layout layout;
    if(positions && env->GetArrayLength(positions)==21){
        jfloat p[21];
        env->GetFloatArrayRegion(positions,0,21,p);
        if(env->ExceptionCheck())return;
        for(unsigned i=0;i<2;++i)layout.shoulder[i]={p[15+3*i],p[16+3*i],p[17+3*i]};
        layout.padVisible=p[14]!=0;
        if(layout.padVisible)layout.padRight={p[12],p[13],p[14]};
        for(unsigned i=0;i<4;++i)layout.face[i]={p[3*i],p[3*i+1],p[3*i+2]};
        if(layout.valid()){layout.touchControls=true;layout.touch=!labels;}
        else layout={};
    }
    layout.setMap(size,opacity);
    layout.atlas=atlas;
    layout.actions=actions==JNI_TRUE;
    layout.vanilla=vanilla==JNI_TRUE;
    std::lock_guard lock(s->layoutMutex);
    s->hud=layout;
}
API JNIEXPORT void JNICALL Java_org_saria_termina_GameActivity_input(
    JNIEnv* env,jclass,jlong handle,jintArray keys,jint count,jfloat x,jfloat y,jint u,jint v){
    jint values[48];
    if(count<0 || count>48 || count>env->GetArrayLength(keys))return;
    env->GetIntArrayRegion(keys,0,count,values);
    if(!env->ExceptionCheck())
        saria_input(reinterpret_cast<Session*>(handle),values,count,x,y,u,v,u>=0 && v>=0);
}
API JNIEXPORT void JNICALL Java_org_saria_termina_GameActivity_outputLevel(
    JNIEnv*,jclass,jlong handle,jfloat level){
    auto* s=reinterpret_cast<Session*>(handle);
    if(s)s->app.audio.mixer.setOutputLevel(level);
}
API JNIEXPORT void JNICALL Java_org_saria_termina_GameActivity_trim(JNIEnv*,jclass,jlong handle){
    auto* s=reinterpret_cast<Session*>(handle);
    if(!s)return;
    // Android signals pressure on the UI thread. Wake either kind of
    // waiter without resuming the game or touching the allocator here.
    {std::lock_guard lock(s->mutex);s->trimRequested=true;}
    s->app.events.interrupt();
    s->wake.notify_one();
}
API JNIEXPORT void JNICALL Java_org_saria_termina_GameActivity_mouseAim(
    JNIEnv*,jclass,jboolean capture,jfloat x,jfloat y){
#ifdef TERMINA_SESSION
    namespace aim=MM3D::FirstPersonAim;
    if(!capture || !aim::mouse_enabled.load()){aim::mouse.Capture(false);return;}
    if(x==0 && y==0){aim::mouse.Capture(true);return;}
    // Ignore counts outside a live aim session, including menus and resume.
    using namespace std::chrono;
    const auto age=duration_cast<microseconds>(steady_clock::now().time_since_epoch()).count()-aim::last_aim_us.load();
    if(age>=0 && age<=aim::SessionGapUs && std::isfinite(x) && std::isfinite(y))aim::mouse.Move(x,y);
#endif
}
API JNIEXPORT void JNICALL Java_org_saria_termina_GameActivity_hardwareLabels(
    JNIEnv* env,jclass,jboolean pad,jbyteArray text){
    using namespace saria::port::ItemRings;
    Captions value{};
    if(!text || env->GetArrayLength(text)!=sizeof(value))return;
    env->GetByteArrayRegion(text,0,sizeof(value),reinterpret_cast<jbyte*>(value.data()));
    const auto mode=pad?Bindings::Pad:Bindings::Keyboard;
    setLabels(mode,value);bindings=mode;
}
API JNIEXPORT void JNICALL Java_org_saria_termina_GameActivity_orbit(
    JNIEnv*,jclass,jfloat x,jfloat y){
    OOT3D::OrbitCamera::stick_x=x;
    OOT3D::OrbitCamera::stick_y=-y;
}
API JNIEXPORT void JNICALL Java_org_saria_termina_GameActivity_menuTab(
    JNIEnv*,jclass,jlong handle,jint page){
#ifdef TERMINA_SESSION
    auto* s=reinterpret_cast<Session*>(handle);
    if(s && !s->paused && (s->interfaceFlags.load()&16) && page>=Frame::Gear && page<=Frame::Map)
        sessionMenuTab(s->app,U(page));
#endif
}
API JNIEXPORT void JNICALL Java_org_saria_termina_GameActivity_atlasCommand(
    JNIEnv*,jclass,jlong handle,jint command){
#ifdef TERMINA_SESSION
    auto* s=reinterpret_cast<Session*>(handle);
    if(s && !s->paused)sessionMapCommand(s->app,U(command));
#endif
}
#ifdef TERMINA_SESSION
API JNIEXPORT void JNICALL Java_org_saria_termina_GameActivity_inventorySheet(
    JNIEnv* env,jclass,jlong handle,jint page,jintArray input){
    auto* s=reinterpret_cast<Session*>(handle);
    constexpr auto count=InventorySkin::width*InventorySkin::height;
    if(!s || !input || env->GetArrayLength(input)!=count)return;
    auto* data=env->GetIntArrayElements(input,nullptr);
    if(!data)return;
    s->inventory.install(page,{data,count});
    env->ReleaseIntArrayElements(input,data,JNI_ABORT);
}
API JNIEXPORT jintArray JNICALL Java_org_saria_termina_GameActivity_mapOwl(
    JNIEnv* env,jclass,jlong handle){
    auto* s=reinterpret_cast<Session*>(handle);
    MapOwl::Pixels pixels;
    if(!s || !MapOwl::load(s->app.assets,s->app.language,pixels))return nullptr;
    auto result=env->NewIntArray(pixels.size());
    if(result)env->SetIntArrayRegion(result,0,pixels.size(),pixels.data());
    return result;
}
#endif
API JNIEXPORT jint JNICALL Java_org_saria_termina_GameActivity_shortcuts(
    JNIEnv* env,jclass,jlong handle,jintArray state){
    auto* s=reinterpret_cast<Session*>(handle);
    if(!s)return 0;
#ifdef TERMINA_SESSION
    if(state && env->GetArrayLength(state)==MmAtlas::Count){
        MmAtlas::State snap;
        {std::lock_guard lock(s->layoutMutex);snap=s->atlas;}
        env->SetIntArrayRegion(state,0,MmAtlas::Count,snap.data());
    }
    const auto motor=MM3D::Rumble::Sample();
#else
    const auto motor=OOT3D::Rumble::Sample();
#endif
    return jint(s->interfaceFlags.load()|(U(motor>>8)<<16));
}
API JNIEXPORT void JNICALL Java_org_saria_termina_GameActivity_tune(
    JNIEnv* env,jclass,jint flags,jintArray values){
    using namespace OOT3D;
    jint v[45];
    if(!values || env->GetArrayLength(values)!=std::size(v))return;
    env->GetIntArrayRegion(values,0,std::size(v),v);
    if(env->ExceptionCheck())return;
    saria::port::ItemRings::bindings=v[43]?saria::port::ItemRings::Bindings::ShoulderSwap:saria::port::ItemRings::Bindings::Pad;
    saria::port::RevealClock::mode=std::clamp(v[42],0,2);
#ifdef TERMINA_SESSION
    saria::port::MmPause::manualJump=(flags&(1<<6))!=0;
    saria::port::RollRun::enabled=(flags&(1<<9))!=0;
    MM3D::Rumble::enabled=(flags&(1<<15))!=0;
    MM3D::Rumble::strength=std::clamp(v[10],0,100);
    MM3D::Prices::multiplier=1+std::min(2u,(unsigned(flags)>>29)&3u);
    MM3D::OwlSword::enabled=(flags&(1<<27))!=0;
    MM3D::OwlIntro::disabled=(flags&(1<<28))!=0;
    namespace aim=MM3D::FirstPersonAim;
    MM3D::FastTime::enabled=v[35]!=0;
    MM3D::FastTime::stop_in_dungeons=v[36]!=0;
    saria::port::DialogueOptions::set(v[37],v[38]);
    saria::port::GyroAim::gain=std::clamp(v[40],-1,300);
    saria::port::GyroAim::invert=unsigned(v[41])&3;
    saria::port::DialogueOptions::clockSize=std::clamp(v[39],50,100);
    languageChoice=std::clamp(v[34],0,3);
    aim::sensitivity=std::clamp(v[28],25,300)*.01f;
    aim::acceleration=std::clamp(v[29],0,100);
    aim::deceleration=std::clamp(v[30],0,100);
    MM3D::StickControls::shoulder_fire=v[31]!=0;
    aim::mouse_enabled=v[32]!=0;
    aim::mouse_sensitivity=std::clamp(v[33],25,300)*.01f;
    if(!v[32])aim::mouse.Capture(false);
    MM3D::DeathPenalties::world_ends=v[27]==2;
    MM3D::DeathPenalties::advance_six_hours=v[27]==1;
    MM3D::DeathPenalties::lose_rupees=(flags&(1<<23))!=0;
    MM3D::ClassicSaving::enabled=(flags&(1<<25))!=0;
    MM3D::ClassicDoubleTime::enabled=(flags&(1<<26))!=0;
    MM3D::BomberApproach::disabled=(flags&(1<<24))!=0;
    MM3D::Difficulty::damage_multiplier=std::clamp(v[11],1,16);
    MM3D::Difficulty::weaker_enhanced_defense=(flags&(1<<22))!=0;
    MM3D::Difficulty::disable_heart_drops=(flags&(1<<16))!=0;
    MM3D::Difficulty::disable_rupee_drops=(flags&(1<<18))!=0;
    MM3D::Difficulty::disable_fairy_drops=(flags&(1<<21))!=0;
    MM3D::Difficulty::disable_magic_drops=(flags&(1<<19))!=0;
    MM3D::Difficulty::disable_ammo_pickups=(flags&(1<<20))!=0;
    MM3D::BottleHealing::red_hearts=std::clamp(v[12],1,20);
    MM3D::BottleHealing::blue_hearts=std::clamp(v[13],1,20);
    MM3D::BottleHealing::fairy_hearts=std::clamp(v[14],1,20);
    DekText::scale=v[19]>0?std::min(4,int(v[19])):4;
    MM3D::CameraResponse::Apply({std::clamp(v[0],25,300)/100.f,
        std::clamp(v[2],0,1000)/1000.f,std::clamp(v[3],0,1000)/1000.f});
    MM3D::CameraDistance::multiplier=std::clamp(v[1],50,200)/100.f;
    MM3D::CameraDistance::smooth_pullback=(flags & (1<<3))!=0;
    MM3D::CameraLive::SetCutsceneFov(v[20]);
    MM3D::FormCamera::use_c_stick_distance=v[21]!=0;
    for(unsigned i=0;i<MM3D::CameraDistance::Forms.size();++i)
        MM3D::CameraDistance::form_percent[i]=std::clamp(v[22+i],-50,50);
#else
    HDFont::SetMode(v[19]);
#endif
    auto layout=DPad::GetLayout();
    GrassBlades::Settings grass;
    OrbitCamera::enabled=(flags & (1<<0))!=0;
    OrbitCamera::invert_x=(flags & (1<<1))!=0;
    OrbitCamera::invert_y=(flags & (1<<2))!=0;
    OrbitCamera::smooth_collision_return=(flags & (1<<3))!=0;
    DialogueCamera::mm_style=(flags & (1<<4))!=0;
    layout.enabled=(flags & (1<<5))!=0;
    GroundJump::enabled=(flags & (1<<6))!=0;
    SwimBurst::enabled=(flags & (1<<7))!=0;
    ControlSwap::cycle_arrows=(flags & (1<<8))!=0;
    RollDash::enabled=(flags & (1<<9))!=0;
    QOL::climb_hop=(flags & (1<<10))!=0;
    QOL::disable_navi=(flags & (1<<11))!=0;
    QOL::disable_heart_beep=(flags & (1<<12))!=0;
    QOL::no_bombchu_first_person=(flags & (1<<13))!=0;
    QOL::hide_sheikah_stones=(flags & (1<<14))!=0;
    Rumble::enabled=(flags & (1<<15))!=0;
    Difficulty::disable_hearts=(flags & (1<<16))!=0;
    Difficulty::disable_fairies=(flags & (1<<17))!=0;
    Difficulty::disable_rupees=(flags & (1<<18))!=0;
    Difficulty::disable_magic=(flags & (1<<19))!=0;
    Difficulty::disable_ammo=(flags & (1<<20))!=0;
    Difficulty::disable_fairy_drops=(flags & (1<<21))!=0;
    Difficulty::weaker_defense=(flags & (1<<22))!=0;
    Difficulty::lose_rupees_on_death=(flags & (1<<23))!=0;
    OrbitCamera::sensitivity=v[0]*.01f;
    OrbitCamera::distance_scale=v[1]*.01f;
    OrbitCamera::acceleration_time=v[2]*.001f;
    OrbitCamera::deceleration_time=v[3]*.001f;
    Camera::desired_fov=v[4];
    ActorDrawDistance::multiplier=v[5]*.01f;
    RollDash::ground_percent=v[6];
    RollDash::movement_percent=v[7];
    RollDash::animation_percent=v[8];
    QOL::climb_speed_percent=v[9];
    Rumble::strength=v[10];
    Difficulty::damage_multiplier=v[11];
    Difficulty::red_potion_hearts=v[12];
    Difficulty::blue_potion_hearts=v[13];
    Difficulty::bottled_fairy_hearts=v[14];
    grass.density=v[15];
    grass.automatic_distance=v[16]==0;
    if(!grass.automatic_distance)grass.distance=v[16];
    grass.card_density=v[17];
    grass.card_distance=v[18];
    grass.detailed=v[44]==2;
    DPad::SetLayout(layout,false);
    GrassBlades::SetSettings(grass);
}
API JNIEXPORT void JNICALL Java_org_saria_termina_GameActivity_configure(
    JNIEnv* env,jclass,jlong handle,jint effects,jboolean interpolation,jint resolution,jint shadowLevel,jintArray values){
    if(!values || env->GetArrayLength(values)<8)return;
    jint v[8];
    env->GetIntArrayRegion(values,0,8,v);
    auto picture=Device::Picture::fromControls(v);
    picture.aoOnly=(effects&256)!=0 && (effects&Device::Ambient) && picture.ao>0;
    if(picture.aoOnly)effects&=~(Device::Bloom|Device::FXAA|Device::Shadows|Device::Mist);
    effects&=~256;
    effects=picture.enabled(effects);
    if(env->GetArrayLength(values)>=10){
        jint mist[2];
        env->GetIntArrayRegion(values,8,2,mist);
        picture.mistDensity=.01f*std::clamp(mist[0],10,200);
        picture.mistRange=float(Device::Picture::mistDistance(mist[1]));
        if(env->GetArrayLength(values)>=11){
            jint height=35;
            env->GetIntArrayRegion(values,10,1,&height);
            picture.mistHeight=U(std::clamp(height,5,200));
        }
        if(env->GetArrayLength(values)>=12){
            jint coverage=35;
            env->GetIntArrayRegion(values,11,1,&coverage);
            picture.mistCoverage=U(std::clamp(coverage,0,100));
        }
    }
    auto* s=reinterpret_cast<Session*>(handle);
    if(!s)return;
    s->interpolate=interpolation;
    std::lock_guard lock(s->display);
    const bool expand=(effects&128)!=0;
    const U scale=std::clamp(resolution,1,6);
    const U shadow=Device::Picture::shadowPixels(shadowLevel);
    const bool layoutChange=picture!=s->picture || shadow!=s->shadowSize || expand!=s->expand || scale!=s->resolution;
    s->resolution=scale;
    s->shadowSize=shadow;
    s->picture=picture;
    s->expand=expand;
    s->updateHUD();
    if(!layoutChange && (U(effects)&(31|Device::Mist))==s->effects)return;
    s->presentation.invalidate();
    s->gpu.reset();
    s->filterFailed=false;
    s->mistEnabled=(effects&Device::Mist)!=0;
    s->effects=U(effects)&(31|Device::Mist);
}
// Called only on the activity thread, serialized with stop(). The ZIP
// worker receives a detached byte buffer and never holds a session pointer.
API JNIEXPORT jstring JNICALL Java_org_saria_termina_GameActivity_renderReport(JNIEnv* env,jclass,jlong handle,jboolean force){
    auto* s=reinterpret_cast<Session*>(handle);
    if(!s)return nullptr;
    auto& log=s->app.renderLog;
    const auto revision=log.revision.load(std::memory_order_acquire);
    if(!force && revision==s->reportedRevision)return nullptr;
    s->reportedRevision=revision;
    return env->NewStringUTF(log.snapshot().c_str());
}

API JNIEXPORT jint JNICALL Java_org_saria_termina_GameActivity_trace(
    JNIEnv* env,jclass,jlong handle,jobject target){
    auto* s=reinterpret_cast<Session*>(handle);
    if(!s)return 0;
    if(!target)return s->app.flight.triggers.exchange(0,std::memory_order_relaxed);
    const auto size=env->GetDirectBufferCapacity(target);
    if(size<=0)return 0;
    return s->app.flight.snapshot(static_cast<unsigned char*>(env->GetDirectBufferAddress(target)),size);
}
API JNIEXPORT void JNICALL Java_org_saria_termina_GameActivity_statistics(
    JNIEnv* env,jclass,jlong handle,jlongArray counters,jboolean enabled){
    auto* s=reinterpret_cast<Session*>(handle);
    if(!s || env->GetArrayLength(counters)<6)return;
    if(s->interpolate.exchange(bool(enabled))!=bool(enabled))s->presentation.invalidate();
    auto& mixer=s->app.audio.mixer;
    const jlong xruns=mixer.hasXruns.load()?jlong(mixer.underruns.exchange(0)):-1;
    const jlong values[]={jlong(s->originals.load()),jlong(s->output.load()),jlong(s->generated.load()),
                          jlong(s->step.load()),jlong(s->copyOutput.load()),jlong(s->app.emergency.slots.load()),
                          s->gameBudget.cpu.take(),s->renderCPU.take(),s->gpuTime.take(),
                          mixer.callbackTime.take(),xruns,s->gameBudget.gap.take(),s->suppressedStarts.load(),s->warming.load(),s->warmed.load(),s->cacheLoaded.load(),s->stopTarget.load(),s->stopLr.load(),s->stopR1.load(),
                          s->app.rejectedMeshes.load(),s->app.rejectedUi.load(),s->app.rejectedSprites.load(),
                          s->app.rejectedAudio.load(),s->app.rejectedPipelines.load(),s->app.lastDrawPc.load(),s->app.lastAudioId.load(),s->app.saves.recovered.load(),s->app.saves.backupErrors.load(),s->app.emergency.log.errors.load(),GyroAim::received.load(),GyroAim::applied.load()};
    env->SetLongArrayRegion(counters,0,std::min(jsize(std::size(values)),env->GetArrayLength(counters)),values);
    if(env->GetArrayLength(counters)>=jsize(std::size(values)+mixer.watch.size())){
        jlong active[64];
        for(unsigned i=0;i<mixer.watch.size();++i)active[i]=jlong(mixer.watch[i].load(std::memory_order_relaxed));
        env->SetLongArrayRegion(counters,std::size(values),std::size(active),active);
    }
}
API JNIEXPORT void JNICALL Java_org_saria_termina_GameActivity_stop(JNIEnv*,jclass,jlong handle){
    saria_destroy(reinterpret_cast<Session*>(handle));
}
}
