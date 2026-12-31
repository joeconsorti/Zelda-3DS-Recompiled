// SPDX-License-Identifier: GPL-2.0-or-later
#include "../platform.hpp"
#include "oot3d/dialogue_speed.h"
#include "../render/item_rings.hpp"
#include "../render/hyrule_chart.hpp"
#include "../render/game_hud.hpp"
#include "../plus_pointer.hpp"
#include "oot3d/hd_font.h"
#include "oot3d/textbox_layout.h"
#include "oot3d/hud_layout.h"
#include "../textures.hpp"
#include "oot3d/dpad_assets.h"
#include "../../../src/oot3d/android_touch_items.h"
#include <optional>
#include "../pack_pages.hpp"
#include <sys/mman.h>
#include <sys/stat.h>
#include <fcntl.h>
#include "display_clock.hpp"
#include "../controls.hpp"
#include "../render/device.hpp"
#include "window_presenter.hpp"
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
    bool open(AAssetManager* assets, Assets& pack, const char* files) {
#ifdef SARIA_LOCAL_IMPORT
        fd=::open((std::string(files)+"/oot3d/assets.pack").c_str(),O_RDONLY|O_CLOEXEC|O_NOFOLLOW);
        struct stat st{};
        if(fd<0 || fstat(fd,&st) || !S_ISREG(st.st_mode))return false;
        off64_t size=st.st_size;
#else
        AAsset* file=AAssetManager_open(assets,"assets.pack",AASSET_MODE_RANDOM);
        if(!file)return false;
        off64_t size{};
        fd=AAsset_openFileDescriptor64(file,&offset,&size);
        AAsset_close(file);
#endif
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
        devices[0]=activate(ASENSOR_TYPE_GAME_ROTATION_VECTOR);
        if(!devices[0])devices[0]=activate(ASENSOR_TYPE_ROTATION_VECTOR);
        if(!devices[0])devices[0]=activate(ASENSOR_TYPE_GYROSCOPE);
        devices[1]=activate(ASENSOR_TYPE_ACCELEROMETER);
    }
    void drain(Motion& motion,GyroAim& gyro,int rotation) {
        if(!queue)return;
        if(axes!=rotation){
            if(axes!=-1)boundary();
            motion.reset();gyro={};
            axes=rotation;
        }
        ASensorEvent events[32];
        auto count=ASensorEventQueue_getEvents(queue,events,32);
        for(int i=0;i<count;++i){
            const auto& e=events[i];
            if(e.timestamp<since)continue;
            float x=e.data[0],y=e.data[1];
            if(rotation==1){x=-e.data[1];y=e.data[0];}
            else if(rotation==2){x=-x;y=-y;}
            else if(rotation==3){x=e.data[1];y=-e.data[0];}
            if(GyroAim::gain.load()>=0){
                if(e.type==ASENSOR_TYPE_ACCELEROMETER)gyro.gravity(x,y,e.data[2]);
                else{
                    if(e.type==ASENSOR_TYPE_GYROSCOPE)gyro.rate(x,y,e.data[2],e.timestamp);
                    else gyro.rotation(x,y,e.data[2],e.data[3],e.timestamp);
                    motion.rotate(0,0,0,1,e.timestamp);
                    continue; // Keep the native motion reader from applying the same turn again.
                }
            }
            if(e.type==ASENSOR_TYPE_GAME_ROTATION_VECTOR || e.type==ASENSOR_TYPE_ROTATION_VECTOR)
                motion.rotate(x,y,e.data[2],e.data[3],e.timestamp);
            if(e.type==ASENSOR_TYPE_GYROSCOPE)motion.gyroscope(x,y,e.data[2],e.timestamp);
            if(e.type==ASENSOR_TYPE_ACCELEROMETER)motion.accelerate(x,y,e.data[2]);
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
    bool bind(JNIEnv* env,jobject owner){
        if(!owner)return true;
        if(env->GetJavaVM(&vm)!=JNI_OK)return false;
        auto type=env->GetObjectClass(owner);
        if(!type)return false;
        ended=env->GetMethodID(type,"onGameExit","(JIIIJ)V");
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
struct Session : WindowPresenter {
    uint32_t reportedRevision{}; // Android main thread only
    ActivityExit completion;
    Mapping mapping;
    Platform app;
    DisplayClock clock;
    std::unique_ptr<Device> gpu;
    std::mutex display;
    ANativeWindow* window{};
    std::mutex mutex;
    std::condition_variable wake;
    std::thread thread,presenter;
    Presentation presentation;
    std::atomic_bool mistEnabled{};
    std::array<U,197> fogRow{};
#include "../mist_capture.inc"
    std::atomic_bool interpolate{true};
    std::atomic_bool single{true};
    U effects{};
    bool expand{};
    U resolution{2},shadowSize{1024};
    Device::Picture picture;
    void updateHUD(){
        float span=400.f;
        if(window && view==Device::View::Game){
            span=expand?Device::gameSpan(ANativeWindow_getWidth(window),ANativeWindow_getHeight(window),true)
                       :240.f*16/9;
        }
        OOT3D::HUD::nativeSpan=span;
    }
    Device::View view{Device::View::Game};
    std::atomic<Wide> originals{},output{},generated{};
    std::atomic_bool paused{},trimRequested{};
    std::atomic<int> rotation{};
    std::string package,cachePath;
    std::atomic<int> warming{0},failedStep{-1};
    std::atomic<U> warmed{},cacheLoaded{},stopTarget{},stopLr{},stopR1{},skipped{};
    ThreadBudget gameBudget;
    PeakMicros renderTime,gpuTime;
    U interpolationUs{};
    Sensors* sensors{};
    Platform::Clock::time_point next{};
    void trimMemory(){
        if(!trimRequested.exchange(false))return;
        app.trimMemory();
        presentation.invalidate();
        // Keep foreground presentation alive. On pause presentation can
        // reconstruct the device and texture pack from the retained surface.
        std::lock_guard lock(display);
        if(paused){
            gpu.reset();
            mapping.trim(app.assets);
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
            app.motion.reset();app.gyro={};AimInput::clear();
            app.audio.pause(false);
            app.epoch+=Platform::Clock::now()-at;
        }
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
    void configureDevice(Device& target,bool copy,bool filterFailed){
            target.renderLog=&app.renderLog;
            target.pipelineStore.path=cachePath;
            target.measureTime=true;
            target.view=copy?Device::View::Dual:view;
            target.expand=expand&&!copy;
            target.widescreen=!copy;
            target.shadowSize=shadowSize;
            target.picture=picture;
            target.resolution=copy||filterFailed?0:resolution;
            target.features=filterFailed?0:(copy?effects&Device::Grass:effects);
    }
    bool ensure(){
        return ensureDevice(window,gpu,[this](Device& d,bool c,bool f){configureDevice(d,c,f);},
            [this](Device& d){d.bindPack(app.assets,&app.mods);});
    }
    void prepare(){
        if(cachePath.empty())return;
        uint64_t start=0;
        long baseline=0;
        while(!app.cancelled){
            {
                std::unique_lock lock(mutex);
                wake.wait(lock,[&]{return !paused || app.cancelled;});
                if(app.cancelled)return;
            }
            std::lock_guard lock(display);
            if(paused)continue;
            if(!window || trimRequested)return;
            if(!ensure())return;
            if(!gpu)continue;
            rusage r{};
            if(!start){
                start=diag::now();
                if(!getrusage(RUSAGE_SELF,&r))baseline=r.ru_maxrss;
            }
            cacheLoaded=gpu->loadedBytes;
            if(!gpu->warmStep()){
                // Warmup is optional. Recreate on demand with a fresh device.
                gpu.reset();
                cachePath.clear();
                return;
            }
            warmed=gpu->warmDone;
            warming=int(gpu->warmDone*100/Device::warmTotal);
            if(trimRequested || (baseline && !getrusage(RUSAGE_SELF,&r) && r.ru_maxrss-baseline>192*1024))
                return;
            if(gpu->warmDone==Device::warmTotal || diag::now()-start>=15000000){
                gpu->savePipelines();
                return;
            }
        }
    }
    bool draw(const Frame& frame,bool generatedFrame,Wide epoch){
        const auto begin=diag::now();
        std::lock_guard lock(display);
        if(!window || paused || !presentation.valid(epoch))return true;
        if(!ensure())return false;
        if(!gpu)return true;
        const auto bytes=gpu->uploadedBytes(),meshes=gpu->geometryBytes(),images=gpu->imageBytes();
        const auto prior=gpu->skippedPipelines;
        const auto cpu=perfMicros(CLOCK_THREAD_CPUTIME_ID),start=diag::now();
        const bool result=present(window,view,gpu,frame,false,[this](Device& d,bool c,bool f){configureDevice(d,c,f);},
            [this](Device& d){d.bindPack(app.assets,&app.mods);},[&](Device&){
            ++output;
            if(generatedFrame)++generated;
        });
        const auto duration=diag::now()-start;
        renderTime.add(duration);
        if(duration>75000)app.flight.triggers.fetch_or(8);
        if(gpu){
            const auto& t=gpu->stages;
            gpuTime.add(gpu->gpuMicros);
            skipped+=gpu->skippedPipelines-prior;
            diag::Faults f;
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
                U(frame.draws.size()),interpolationUs,U(start-begin),U(duration),
                U(perfMicros(CLOCK_THREAD_CPUTIME_ID)-cpu),gpu->gpuMicros,t.pipeline,t.created,t.firstPipeline,
                t.terrain,t.fence,t.upload,t.acquire,t.submit,t.present,U(gpu->uploadedBytes()-bytes),
                U(gpu->geometryBytes()-meshes),U(gpu->imageBytes()-images),
                U(result)|(U(gpu->presented())<<1)|(U(copyOutput.load())<<2)|(gpu->features<<8)|gpu->mistTrace,
                f.minor,f.major,f.preempt,gpu->vendorId,gpu->deviceId,gpu->driverVersion,
                gpu->picture.mistHeight,gpu->mistCells[0],gpu->mistCells[1],gpu->mistCells[2],
                gpu->mistCells[3],gpu->mistCells[4]});
        }
        return result;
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
            const auto begin=diag::now();
            const auto out=presentation.next(stamp,interval,interpolate.load(),hyrule::Chart::refresh);
            interpolationUs=U(diag::now()-begin);
            if(out.frame && !draw(*out.frame,out.generated,out.epoch)){
                __android_log_print(ANDROID_LOG_ERROR,"Saria","Vulkan presentation failed at step %d",int(step.load()));
                failedStep=int(step.load());
                step=Step::Failed;
                app.cancelled=true;
                app.events.stop();
                wake.notify_all();
                break;
            }
        }
    }
    void play(){
        app.waitDisplay=[](Platform& app){
            auto& s=*static_cast<Session*>(app.owner);
            if(!s.paused && !app.cancelled && app.skipInventoryWait())return true;
            for(;;){
                switch(s.clock.wait()){
                case DisplayClock::Pulse:return true;
                case DisplayClock::Stopped:return false;
                case DisplayClock::Paused:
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
            auto& tr=app.flight;
            auto& mix=app.audio.mixer;
            const U draws=U(app.frame.draws.size());
            const auto before=diag::now();
            app.frame.mist=s.captureMist(app);
            if(s.single)app.stylePause();
            else if(!app.frame.menu && !app.frame.title &&
                    !OOT3D::HUD::gameplay_touch_visible.load(std::memory_order_relaxed)){
                // Dual view uses the unmodified lower screen. Style only
                // the upper button sprites, without rerouting either view.
                GameHud{false,0,0,false,OOT3D::HUD::actionPrompts.load(std::memory_order_relaxed),
                        OOT3D::HUD::vanillaButtons.load(std::memory_order_relaxed)}.itemRings(app.frame);
            }
            s.presentation.submit(app.frame,app.displayTicks);
            const auto end=diag::now(),cpu=perfMicros(CLOCK_THREAD_CPUTIME_ID);
            const U gap=tr.previous?U(end-tr.previous):0;
            if(gap>75000)tr.triggers.fetch_or(4);
            const diag::Faults f;
            tr.games.push({tr.stamp(),++tr.sequence,app.submitted,gap,tr.lastCpu?U(cpu-tr.lastCpu):0,
                tr.geometry,tr.request,tr.sound,0,U(end-before),draws,0,0,0,app.sourceStarts,0,0,
                mix.queuedCommands(),mix.callbacks.load(),mix.callbackPeak.take(),mix.callbackGap.take(),
                mix.hasXruns.load()?mix.totalXruns.load():~0u,mix.bufferFrames.load(),mix.outputRate.load(),
                0,f.minor,f.major,f.preempt});
            tr.lastCpu=cpu;tr.previous=end;
            tr.geometry=tr.request=tr.sound=0;
            s.gameBudget.sample();
            ++s.originals;
            return !app.cancelled;
        };
        Sensors local;
        local.start(package.c_str());
        sensors=&local;
        app.owner=this;app.pump=pump;
        app.events.onInterrupt(&app,[](void* app){
            return pump(*static_cast<Platform*>(app));
        });
        try{prepare();}
        catch(const std::bad_alloc&){
            std::lock_guard lock(display);
            gpu.reset();
            cachePath.clear();
        }
        warming=-1;
        app.epoch=Platform::Clock::now();
        const auto rc=app.run(app.main,Memory::base,~Wide{});
        if(!app.cancelled)
            __android_log_print(ANDROID_LOG_ERROR,"Saria","Stopped %u at %08x import %x (%s) asset %s",
                rc,app.main.fault_pc,app.main.svc,app.reason,app.assetName.c_str());
        app.audio.close();
        sensors=nullptr;
        stopTarget=app.main.missing_target;stopLr=app.main.r[14];stopR1=app.main.r[1];
        const auto handle=reinterpret_cast<jlong>(this);
        if(failedStep>=0)completion.release(handle,-1-failedStep.load(),app.main.fault_pc,app.main.svc,originals.load());
        else if(app.exitRequested)completion.release(handle);
        else if(!app.cancelled)completion.release(handle,int(rc?rc:host_failure),app.main.fault_pc,app.main.svc,originals.load());
    }
    ~Session(){
        {std::lock_guard lock(mutex);app.cancelled=true;}
        app.events.stop();
        clock.stop();
        wake.notify_one();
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
    auto s=new(std::nothrow) Session();
    if(!s)return nullptr;
    s->package=package;
    ANativeWindow_acquire(window);
    s->window=window;
    const auto saveDir=seed?std::string(files)+"/random-"+std::to_string(seed):std::string(files);
    if(!s->mapping.open(manager,s->app.assets,files) || !s->app.saves.openDirectory(saveDir.c_str()) ||
       !s->app.initialize()){
        delete s;
        return nullptr;
    }
    s->app.mods.mount(files,s->app.assets,s->app.assets,false);
    s->app.mods.shuffle.init(s->app.assets,false,seed);
    auto* config=AConfiguration_new();
    if(config){
        char language[2]{};
        AConfiguration_fromAssetManager(config,manager);
        AConfiguration_getLanguage(config,language);
        if(!std::memcmp(language,"fr",2))s->app.language=2;
        if(!std::memcmp(language,"es",2))s->app.language=5;
        AConfiguration_delete(config);
    }
    s->app.packFd=s->mapping.fd;
    s->app.packOffset=Wide(s->mapping.offset);
    if(!s->completion.bind(env,owner)){
        delete s;
        return nullptr;
    }
    // surfaceChanged may occur before onResume. Wait for the activity's
    // first ready + resumed notification before entering the game. Native
    // callers without an activity already own an active window.
    if(reportId>0){
        const auto path=std::string(files)+"/oot-reports/"+std::to_string(reportId)+".cpu";
        s->app.emergency.log.openNew(path.c_str());
    }
    if(owner){
        s->cachePath=std::string(files)+"/oot3d-vulkan-136.bin";
        s->paused=true;
        s->clock.enable(false);
        s->app.audio.mixer.setOutputLevel(0.f);
    }
    s->clock.start();
    s->presenter=std::thread(&Session::presentLoop,s);
    s->thread=std::thread(&Session::play,s);
    return s;
}
API Session* saria_create(ANativeWindow* window,AAssetManager* manager,const char* files,const char* package){
    return createSession(window,manager,files,package,nullptr,nullptr);
}
API void saria_resume(Session* s,bool active,int rotation){
    if(!s)return;
    OOT3D::Rumble::running=active;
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
    if(s->single){
        const U page=menuPage();
        if(page){
            U sample=0;
            const U shoulder=touching?menuShoulder(page,touchX,touchY):0;
            const U tab=touching?menuTab(page,touchX,touchY):0;
            if(touching && !shoulder && !tab){
                const auto point=menuPointer(touchX,touchY,240.f*16/9);
                if(point)sample=touchSample(int((*point)[0]*320),int((*point)[1]*240),true);
            }
            s->app.controls.menuInput(padSample(buttons,x,y,0.f),page,sample,touching,shoulder,tab);
            return;
        }
        touching=false;
    }
    s->app.controls.publish(padSample(buttons,x,y,0.f),touchSample(touchX,touchY,touching));
}
API void saria_destroy(Session* s){delete s;}
}

namespace saria::port {
API JNIEXPORT jlong JNICALL Java_org_saria_port_GameActivity_start(
    JNIEnv* env,jobject owner,jobject surface,jobject assets,jstring files,jstring package,jlong reportId,jint seed){
    auto* window=ANativeWindow_fromSurface(env,surface);
    if(!window)return 0;
    const char* dir=env->GetStringUTFChars(files,nullptr);
    const char* id=dir?env->GetStringUTFChars(package,nullptr):nullptr;
    OOT3D::HDFont::SetMode(OOT3D::HDFont::Heavy);
    auto* session=id?createSession(window,AAssetManager_fromJava(env,assets),dir,id,env,owner,reportId,seed):nullptr;
    if(id)env->ReleaseStringUTFChars(package,id);
    if(dir)env->ReleaseStringUTFChars(files,dir);
    ANativeWindow_release(window);
    return reinterpret_cast<jlong>(session);
}
API JNIEXPORT void JNICALL Java_org_saria_port_GameActivity_surface(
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
API JNIEXPORT void JNICALL Java_org_saria_port_GameActivity_active(
    JNIEnv*,jclass,jlong handle,jboolean active,jint rotation){
    saria_resume(reinterpret_cast<Session*>(handle),active,rotation);
}
API JNIEXPORT void JNICALL Java_org_saria_port_GameActivity_input(
    JNIEnv* env,jclass,jlong handle,jintArray keys,jint count,jfloat x,jfloat y,jint u,jint v){
    jint values[48];
    if(count<0 || count>48 || count>env->GetArrayLength(keys))return;
    env->GetIntArrayRegion(keys,0,count,values);
    if(!env->ExceptionCheck())
        saria_input(reinterpret_cast<Session*>(handle),values,count,x,y,u,v,u>=0 && v>=0);
}
API JNIEXPORT void JNICALL Java_org_saria_port_GameActivity_outputLevel(
    JNIEnv*,jclass,jlong handle,jfloat level){
    auto* s=reinterpret_cast<Session*>(handle);
    if(s)s->app.audio.mixer.setOutputLevel(level);
}
API JNIEXPORT void JNICALL Java_org_saria_port_GameActivity_trim(JNIEnv*,jclass,jlong handle){
    auto* s=reinterpret_cast<Session*>(handle);
    if(!s)return;
    // Android signals pressure on the UI thread. Wake either kind of
    // waiter without resuming the game or touching the allocator here.
    {std::lock_guard lock(s->mutex);s->trimRequested=true;}
    s->app.events.interrupt();
    s->wake.notify_one();
}
API JNIEXPORT void JNICALL Java_org_saria_port_GameActivity_aimOptions(
    JNIEnv*,jclass,jint sensitivity,jint gain,jint invert){
    AimInput::sensitivity=std::clamp(int(sensitivity),25,300);
    GyroAim::gain=std::clamp(int(gain),-1,300);
    GyroAim::invert=unsigned(invert)&3;
}
API JNIEXPORT void JNICALL Java_org_saria_port_GameActivity_mouseAim(
    JNIEnv*,jclass,jboolean captured,jfloat x,jfloat y){
    if(!captured || (!x&&!y))AimInput::clear();
    else AimInput::move(x,y);
}
API JNIEXPORT void JNICALL Java_org_saria_port_GameActivity_hardwareLabels(
    JNIEnv* env,jclass,jboolean pad,jbyteArray text){
    using namespace saria::port::ItemRings;
    Captions value{};
    if(!text || env->GetArrayLength(text)!=sizeof(value))return;
    env->GetByteArrayRegion(text,0,sizeof(value),reinterpret_cast<jbyte*>(value.data()));
    const auto mode=pad?Bindings::Pad:Bindings::Keyboard;
    setLabels(mode,value);bindings=mode;
}
API JNIEXPORT void JNICALL Java_org_saria_port_GameActivity_orbit(
    JNIEnv*,jclass,jfloat x,jfloat y){
    OOT3D::OrbitCamera::stick_x=x;
    OOT3D::OrbitCamera::stick_y=-y;
}
API JNIEXPORT jint JNICALL Java_org_saria_port_GameActivity_shortcuts(JNIEnv*,jclass,jlong handle){
    auto* s=reinterpret_cast<Session*>(handle);
    using namespace OOT3D;
    const auto menu=currentMenu();
    const bool hide=AndroidPointer::HideMovePads(menu,PauseMenu::item_page.load(),PauseMenu::gear_page.load());
    const bool chart=menu==AndroidPointer::Menu::Pause && hyrule::displayed.load()!=0;
    return s?jint((U(chart)<<28)|(U(menu==AndroidPointer::Menu::Save)<<27)|(U(menu==AndroidPointer::Menu::Pause)<<26)|(U(hide)<<25)|(U(menu!=AndroidPointer::Menu::None)<<24)|(U(Rumble::Sample()>>8)<<16)):0;
}
API JNIEXPORT void JNICALL Java_org_saria_port_GameActivity_tune(
    JNIEnv* env,jclass,jlong handle,jint flags,jintArray values){
    using namespace OOT3D;
    jint v[25];
    if(!values || env->GetArrayLength(values)!=std::size(v))return;
    env->GetIntArrayRegion(values,0,std::size(v),v);
    if(env->ExceptionCheck())return;
    saria::port::ItemRings::bindings=v[23]?saria::port::ItemRings::Bindings::ShoulderSwap:saria::port::ItemRings::Bindings::Pad;
    OOT3D::DialogueSpeed::mode=std::clamp(v[22],0,2);
    HDFont::SetMode(v[19]==HDFont::Thin?HDFont::Thin:HDFont::Heavy);
    Textboxes::SetSizePercent(v[20]);
    if(auto* session=reinterpret_cast<Session*>(handle))
        session->app.audio.mixer.setEchoLevel(std::clamp(v[21],0,100)/100.f);
    auto layout=DPad::GetLayout();
    GrassBlades::Settings grass;
    OrbitCamera::enabled=(flags & (1<<0))!=0;
    OrbitCamera::invert_x=(flags & (1<<1))!=0;
    OrbitCamera::invert_y=(flags & (1<<2))!=0;
    OrbitCamera::smooth_collision_return=(flags & (1<<3))!=0;
    DialogueCamera::mm_style=(flags & (1<<4))!=0;
    layout.enabled=(flags & (1<<5))!=0;
    saria::port::Saves::resumeHere=(flags & (1<<24))!=0;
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
    grass.detailed=v[24]==2;
    DPad::SetLayout(layout,false);
    GrassBlades::SetSettings(grass);
}
API JNIEXPORT void JNICALL Java_org_saria_port_GameActivity_configure(
    JNIEnv* env,jclass,jlong handle,jint effects,jboolean interpolation,jint resolution,jint shadowLevel,jintArray values){
    if(!values || env->GetArrayLength(values)<8)return;
    jint v[8];
    env->GetIntArrayRegion(values,0,8,v);
    Device::Picture picture{
        std::clamp(v[0],0,200)*.01f,std::clamp(v[1],25,95)*.01f,
        std::clamp(v[2],50,200)*.01f,U(std::clamp(v[3],0,2)),0,
        std::clamp(v[4],0,200)*.01f,std::clamp(v[5],0,160)*.01f,
        std::clamp(v[6],10,100)*.01f,std::clamp(v[7],0,200)*.01f};
    if(!v[0])effects&=~Device::Bloom;
    if(!v[4])effects&=~Device::Ambient;
    if(!v[5])effects&=~Device::Shadows;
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
    const auto next=(effects&32)?Device::View::Dual:
                    (effects&64)?Device::View::Touch:Device::View::Game;
    s->single=next==Device::View::Game;
    const bool expand=(effects&128)!=0;
    const U scale=std::clamp(resolution,1,6);
    constexpr U sizes[]={256,512,768,1024,1536,2048};
    const U shadow=sizes[std::clamp(shadowLevel,0,5)];
    const bool layoutChange=picture!=s->picture || shadow!=s->shadowSize || expand!=s->expand || scale!=s->resolution ||
        (next!=s->view && (expand || next==Device::View::Dual || s->view==Device::View::Dual));
    s->resolution=scale;
    s->shadowSize=shadow;
    s->picture=picture;
    s->expand=expand;
    if(next!=s->view){
        s->configured=false;
        s->view=next;
        if(s->gpu && !s->copyOutput)s->gpu->view=next;
    }
    s->updateHUD();
    if(!layoutChange && (U(effects)&(31|Device::Mist))==s->effects)return;
    s->presentation.invalidate();
    s->gpu.reset();
    s->filterFailed=false;
    s->mistEnabled=(effects&Device::Mist)!=0;
    s->effects=U(effects)&(31|Device::Mist);
}
API JNIEXPORT jlong JNICALL Java_org_saria_port_GameActivity_equipment(JNIEnv*,jclass,jlong handle){
    auto* s=reinterpret_cast<Session*>(handle);
    return s?jlong(OOT3D::AndroidTouchItems::snapshot.load()):0;
}
API JNIEXPORT jboolean JNICALL Java_org_saria_port_GameActivity_menuHit(JNIEnv*,jclass,jint u,jint v){
    return menuClaimsControl(u,v);
}
API JNIEXPORT jlong JNICALL Java_org_saria_port_GameActivity_touchSlots(JNIEnv*,jclass,jint mask,jboolean visible,jboolean actions,jboolean vanilla){
    OOT3D::HUD::vanillaButtons.store(vanilla==JNI_TRUE,std::memory_order_relaxed);
    OOT3D::HUD::actionPrompts.store(actions==JNI_TRUE,std::memory_order_relaxed);
    OOT3D::HUD::gameplay_touch_visible.store(visible==JNI_TRUE,std::memory_order_relaxed);
    namespace Items=OOT3D::AndroidTouchItems;
    Items::requested_controls=U(mask)&Items::AllVisibleControls;
    if(!(mask&Items::DpadControl))Items::dpad_snapshot=0;
    if(!(mask&Items::All))Items::snapshot=0;

    return jlong(Items::dpad_snapshot.load());
}
API JNIEXPORT jintArray JNICALL Java_org_saria_port_GameActivity_countGlyphs(JNIEnv* env,jclass,jboolean light){
    const auto& art=PauseArt::get(light);
    std::vector<jint> out(20+640*64);
    for(int i=0;i<10;++i){
        auto g=art.glyphs['0'+i];
        out[2*i]=g.left;out[2*i+1]=g.advance;
        for(int y=0;y<64;++y)for(int x=0;x<64;++x)
            out[20+640*y+64*i+x]=(*art.sheet)[(g.y+y)*PauseArt::width+g.x+x]>>24;
    }
    auto result=env->NewIntArray(out.size());
    if(result)env->SetIntArrayRegion(result,0,out.size(),out.data());
    return result;
}
API JNIEXPORT void JNICALL Java_org_saria_port_GameActivity_moveChart(
    JNIEnv*,jclass,jfloat x,jfloat y,jfloat u,jfloat v,jfloat factor){
    hyrule::view.gesture({x,y},{u,v},factor);
}
API JNIEXPORT jboolean JNICALL Java_org_saria_port_GameActivity_setHyrule(
    JNIEnv* env,jclass,jobject buffer,jint stride){
    using hyrule::Paper;
    if(hyrule::artwork.load())return JNI_TRUE;
    if(!buffer || stride<4*Paper::width ||
       env->GetDirectBufferCapacity(buffer)<jlong(stride)*Paper::height)return JNI_FALSE;
    const auto* rgba=static_cast<const unsigned char*>(env->GetDirectBufferAddress(buffer));
    if(!rgba)return JNI_FALSE;
    auto paper=Paper::decode([&](int offset,U* dst,int count){
        std::memcpy(dst,rgba+size_t(offset/Paper::width)*stride+(offset%Paper::width)*4,count*4);
        return true;
    });
    if(!paper)return JNI_FALSE;
    hyrule::artwork.store(std::move(paper));
    return JNI_TRUE;
}
API JNIEXPORT jintArray JNICALL Java_org_saria_port_GameActivity_atlas(JNIEnv* env,jclass,jlong handle){
    auto* s=reinterpret_cast<Session*>(handle);
    if(!s)return nullptr;
    Wide bytes{};
    const auto* file=saria_asset(&s->app.assets,"menu/01_US_ENGLISH/icon_item_menu00.ctxb",&bytes);
    if(!file || bytes<72+512*512)return nullptr;
    char key[64];
    textureKey(key,file+72,512,512,0x675b);
    const auto* rgba=saria_asset(&s->app.assets,key,&bytes);
    if(!rgba || bytes!=512*512*4)return nullptr;
    auto result=env->NewIntArray(512*560);
    if(!result)return nullptr;
    std::vector<jint> pixels(512*512);
    for(size_t i=0;i<pixels.size();++i){
        const auto* c=rgba+i*4;
        pixels[i]=jint(U(c[3])<<24|U(c[0])<<16|U(c[1])<<8|c[2]);
    }
    file=saria_asset(&s->app.assets,"menu/01_US_ENGLISH/menu_okarina_parts00.ctxb",&bytes);
    const unsigned char* songs=nullptr;
    if(file && bytes==72+512*256){
        textureKey(key,file+72,512,256,0x675b);
        songs=saria_asset(&s->app.assets,key,&bytes);
        if(bytes!=512*256*4)songs=nullptr;
    }
    OOT3D::DPad::CopySongStones([&](U sx,U sy,U x,U y){
        if(!songs)return pixels[512*y+336+x];
        const auto* c=songs+4*(512*sy+sx);
        return jint(U(c[3])<<24|U(c[0])<<16|U(c[1])<<8|c[2]);
    },[&](U x,U y,jint argb){pixels[512*y+x]=argb;});
    env->SetIntArrayRegion(result,0,pixels.size(),pixels.data());
    file=saria_asset(&s->app.assets,"menu/01_US_ENGLISH/menu_top_parts00.ctxb",&bytes);
    if(file && bytes==72+512*256*2){
        textureKey(key,file+72,512,256,0x80336752);
        const auto* top=saria_asset(&s->app.assets,key,&bytes);
        if(top && bytes==512*256*4){
            std::array<jint,48> row;
            for(U y=0;y<48;y++){
                for(U x=0;x<48;x++){
                    const auto* c=top+4*(512*y+176+x);
                    row[x]=jint(U(c[3])<<24|U(c[0])<<16|U(c[1])<<8|c[2]);
                }
                env->SetIntArrayRegion(result,512*(512+y),48,row.data());
            }
        }
    }
    return result;
}
API JNIEXPORT jstring JNICALL Java_org_saria_port_GameActivity_renderReport(JNIEnv* env,jclass,jlong handle,jboolean force){
    auto* s=reinterpret_cast<Session*>(handle);
    if(!s)return nullptr;
    auto& log=s->app.renderLog;
    const auto revision=log.revision.load(std::memory_order_acquire);
    if(!force && revision==s->reportedRevision)return nullptr;
    s->reportedRevision=revision;
    return env->NewStringUTF(log.snapshot().c_str());
}

API JNIEXPORT jint JNICALL Java_org_saria_port_GameActivity_trace(
    JNIEnv* env,jclass,jlong handle,jobject target){
    auto* s=reinterpret_cast<Session*>(handle);
    if(!s)return 0;
    if(!target)return s->app.flight.triggers.exchange(0,std::memory_order_relaxed);
    const auto size=env->GetDirectBufferCapacity(target);
    if(size<=0)return 0;
    return s->app.flight.snapshot(static_cast<unsigned char*>(env->GetDirectBufferAddress(target)),size);
}
API JNIEXPORT void JNICALL Java_org_saria_port_GameActivity_statistics(
    JNIEnv* env,jclass,jlong handle,jlongArray counters,jboolean enabled){
    auto* s=reinterpret_cast<Session*>(handle);
    if(!s || env->GetArrayLength(counters)<6)return;
    if(s->interpolate.exchange(bool(enabled))!=bool(enabled))s->presentation.invalidate();
    auto& mix=s->app.audio.mixer;
    const jlong values[]={jlong(s->originals.load()),jlong(s->output.load()),jlong(s->generated.load()),
                          jlong(s->step.load()),jlong(s->copyOutput.load()),jlong(s->app.emergency.slots.load()),
                          s->gameBudget.cpu.take(),s->renderTime.take(),s->gpuTime.take(),mix.callbackTime.take(),
                          mix.hasXruns?jlong(mix.underruns.exchange(0)):-1,s->gameBudget.gap.take(),0,
                          s->warming.load(),s->warmed.load(),s->cacheLoaded.load(),s->stopTarget.load(),
                          s->stopLr.load(),s->stopR1.load(),s->app.rejectedMeshes.load(),s->app.rejectedUi.load(),
                          0,s->app.rejectedAudio.load(),s->skipped.load(),s->app.lastDrawPc.load(),s->app.lastAudioId.load(),
                          s->app.saves.recovered.load(),s->app.saves.backupErrors.load(),s->app.emergency.log.errors.load()};
    env->SetLongArrayRegion(counters,0,std::min(jsize(std::size(values)),env->GetArrayLength(counters)),values);
}
API JNIEXPORT void JNICALL Java_org_saria_port_GameActivity_stop(JNIEnv*,jclass,jlong handle){
    saria_destroy(reinterpret_cast<Session*>(handle));
}
}
