// SPDX-License-Identifier: GPL-2.0-or-later
#include "platform.hpp"
#include "display_ops.hpp"
#include "delay.hpp"
#include "device_request.hpp"
#include "sound_archive.hpp"
#include "plus_runtime.hpp"
#include "plus_pointer.hpp"
#include <ctime>
#include <unistd.h>
namespace saria::port {
// DrawUi replaces the SDK method containing the two presentation sites.
// Feed the shared handlers the original temporary view and material color
// before multiplying the model. The caller's stack and registers are preserved.
bool Platform::prepareUiModel(U stack,U node,U instance,float* view,float* color){
    constexpr U bytes=0x80;
    auto* local=ram.at(stack-bytes,bytes);
    if(!local)return false;
    std::array<unsigned char,bytes> saved;
    std::memcpy(saved.data(),local,bytes);
    std::memcpy(local,view,48);
    std::memcpy(local+0x40,color,16);
    std::array<U,16> regs{};
    std::array<U,64> fp{};
    U flags{},fpscr{};
    PlusMemory m{ram};
    PlusRegisters live{regs,fp,flags,fpscr};
    regs[0]=instance;regs[1]=stack-bytes;regs[4]=node;
    regs[13]=stack-bytes+0x40-0x2c;
    bool handled=true;
    const auto now=PlusRuntime::time(*this);
    plus.ui.dispatch(OOT3D::ScreenModels::FirstSVC,m,live,now,handled);
    plus.ui.dispatch(OOT3D::HUD::FirstSVC+8,m,live,now,handled);
    std::memcpy(view,local,48);
    std::memcpy(color,local+0x40,16);
    std::memcpy(local,saved.data(),bytes);
    return handled;
}
// Game-wide operator new/delete and the C allocator share a registered
// expandable heap. Keep its count and lock words visible to linked callers.
bool Platform::defaultStorage(U tls,bool allocate,U argument,U& result){
    result=0;
    if(!allocate && !argument)return true;
    const U owner=ram.get(0x54aa10);
    if(!ram.at(owner,0x64))return false;
    U depth{},count{};
    if(!events.enter(ram,owner+0x58,tls,depth))return false;
    const bool success=allocate?heaps.allocate(ram,owner,argument,4,0,0,0,result)
                               :retireStorage(argument,heaps.payload(owner,argument)) &&
                                heaps.release(ram,owner,argument,count);
    if(!events.leave(ram,owner+0x58,tls,depth))return false;
    return success;
}
bool Platform::closePool(AssetPool& target,U tls){
    const U lock=target.lockAddress(),start=target.start(),length=target.capacity();
    target.close(ram);
    U ignored{};
    return retireStorage(start,length) && (!lock || defaultStorage(tls,false,lock,ignored));
}
bool Platform::closeHeap(U id){
    U start{};
    const U length=heaps.extent(id,start);
    if(!retireStorage(start,length))return false;
    heaps.close(ram,id);
    return true;
}
bool Platform::startArenas(Context& c){
    // US Rev 1 startup layout. Keep every address visible to the static
    // initializers, but let Android own and release each backing range.
    constexpr U linearBytes=0x1b00000,defaultBytes=0x80000,cacheBytes=0x630000;
    constexpr U region=0x5aed00,allocator=0x5aecd4;
    if(linear || normal || allocated+linearBytes+0x6e0000>heapLimit)return false;
    const U total=(heapLimit-allocated-linearBytes)&~4095u;
    if(!resizeHeap(true,linearBytes) || !resizeHeap(false,total) ||
       !reservations.open(ram,region,Memory::heapStart[0],total))return false;
    *ram.at(0x54ab34,1)=1;
    auto reserve=[&](U owner,U bytes){
        if(!ram.at(owner,17))return U(0);
        *ram.at(owner+16,1)=0;
        return reservations.reserve(ram,region,owner,bytes,0);
    };

    // The default allocator owns its 100-byte header and critical section.
    const U owner=reserve(0x5aece0,defaultBytes);
    if(!owner || !ram.at(owner,defaultBytes))return false;
    std::memset(ram.at(owner,0x64),0,0x64);
    ram.put(owner,0x4ec334);
    if(!heaps.open(ram,owner+0x18,owner+0x64,defaultBytes-0x64,0))return false;
    ram.put(owner+0x58,1);
    ram.put(0x54aa10,owner);
    ram.put(allocator,0x4ec31c);
    ram.put(allocator+4,owner);
    ram.put(allocator+8,0);
    ram.put(0x54aa14,allocator);

    // The primary asset pool is followed by the game's initialization
    // callbacks. Run the linked constructor chain with its real arguments.
    const U bytes=total-0x6e0000;
    const U address=reserve(0x565674,bytes);
    U ignored{};
    auto constructor=c;
    constructor.r[1]=bytes;
    if(!address || !callback(constructor,0x4164dc,address,ignored))return false;
    c.r[0]=reserve(0x565688,cacheBytes);
    return c.r[0]!=0;
}
bool Platform::releaseReservation(U region,U owner){
    U at{},length{};
    if(!reservations.release(ram,region,owner,&at,&length))return false;
    // The address-only region has no backing storage. All backed spans
    // must drop their native owners before the next reservation.
    if(!ram.at(at,length))return true;
    if(!retireStorage(at,length))return false;
    if(at==ram.get(0x54aa10)){
        ram.put(0x54aa10,0);
        ram.put(0x54aa14,0);
        ram.put(0x5aecd4,0);
        ram.put(0x5aecd8,0);
    }
    return true;
}
bool Platform::resizeHeap(bool contiguous,U size){
    U& region=contiguous?linear:normal;
    const U start=Memory::heapStart[contiguous];
    if(size%4096 || size>heapLimit-(allocated-region))return false;
    if(!contiguous && size<region && !reservations.resize(ram,0x5aed00,size))return false;
    if(size<region && !retireStorage(start+size,region-size,true))return false;
    if(!ram.resize(contiguous,size))return false;
    if(!contiguous && size>region && !reservations.resize(ram,0x5aed00,size))return false;
    if(size<region){
        if(!contiguous && !size){
            ram.put(0x54aa10,0);
            ram.put(0x54aa14,0);
            ram.put(0x5aecd4,0);
            ram.put(0x5aecd8,0);
            *ram.at(0x54ab34,1)=0;
        }
    }
    allocated=allocated-region+size;
    region=size;
    if(contiguous)ram.put(0x54ab28,size?start:0);
    ram.put(contiguous?0x54ab2c:0x54ab30,size);
    return true;
}

Status Platform::nativeCall(Context& c,U request,U pc){
    auto& app=*static_cast<Platform*>(c.opaque);
    ++app.requests;
    if(request>=0xfff000 && request<0xfff800)return plus.call(app,c,request,pc);
    // A callback can enter the compiled game on a child context. Only
    // pump the Android looper at input and slice boundaries.
    if(request==ReadPad && app.pump && !app.pump(app))return host_failure;
    if(!app.dispatch(c))return host_failure;
    if(app.cancelled.load(std::memory_order_relaxed))return limit;
    switch(request){
#ifdef SARIA_VERIFY_VIEWS
    case FinishView:case CopyBuffer:
        c.r[14]=pc+4;
        c.missing_target=request==FinishView?0x300240:0x2df380;
        return branch_request;
#endif
    case SelectMaterial:c.r[14]=pc+4;c.missing_target=c.r[3];return branch_request;
    default:return ok;
    }
}

void Platform::relinquishDisplay(bool close){
    if(display==Display::Owned && releaseSurface)releaseSurface(*this);
    display=close?Display::Closed:Display::Released;
    if(close){
        std::fill_n(displayCallbacks,std::size(displayCallbacks),0u);
        copies.clear();copied=0;
        recycleFrame();
        if(trimPending)trimMemory();
        routed=views=fogOffset=0;
    }
}
bool Platform::notifyDisplay(Context& caller,U screen){
    // The two registered SDK wrappers deliver the optional application
    // callback first, then increment a signed counter modulo INT32_MAX.
    // A handler may change the counter, so read it after the callback.
    if(screen>=2 || displayCallbacks[screen+2]!=displayEntries[screen]){
        reason="unexpected display registration";
        return false;
    }
    const U count=displayOwner+0x154+4*screen;
    if(const U handler=ram.get(count+8)){
        U ignored{};
        if(!callback(caller,handler,0x400+screen,ignored))return false;
    }
    const auto next=std::bit_cast<int32_t>(ram.get(count)+1u);
    return ram.put(count,U(next%INT32_MAX));
}

bool Platform::dispatch(Context& c) {
    auto* r=c.r;
    reason="unknown platform request";
    switch(c.svc) {
    case StartRegions:{
        extern void loadPlusAssets(const Assets&);
        if(assets.data)loadPlusAssets(assets);
    }
        reason="failed to initialize memory regions";
        if(!reservations.open(ram,0x5b6348,0x10000000,0x4000000) ||
           !reservations.open(ram,0x5bdb08,Memory::stackTop-0x2000000,0x2000000))return false;
        if(!ram.put(0x54ab54,Events::arbiter))return false;
        eventsReady=true;
        break;
    case StartArenas:
        reason="failed to initialize native application heaps";
        return startArenas(c);
    case DropReservation:{
        const U owner=r[0];
        if(!ram.at(owner,16))return false;
        if(!ram.get(owner+8))break;
        if(owner==0x565674 && !closePool(assetPools[0],c.tls))return false;
        if(!releaseReservation(0x5aed00,owner))return false;
        break;
    }
    case OpenRegion:
        reason="invalid memory region";
        return reservations.open(ram,r[0],r[1],r[2]);
    case ReserveRegion:
        r[0]=reservations.reserve(ram,r[0],r[1],r[2],r[3]);
        return true;
    case ReleaseRegion:
        reason="unknown memory reservation";
        if(!releaseReservation(r[0],r[1]))return false;
        break;
    case AcquireLock:
        reason="invalid critical section";
        if(!events.acquire(ram,r[0],c.tls))return false;
        r[0]=c.tls;
        return true;
    case GuardEnter:case GuardLeave:case DirectEnter:case DirectLeave:
    case PoolEnter:case PoolLeave:case RegionEnter:case RegionLeave:{
        reason="invalid recursive critical section";
        const bool enter=c.svc==GuardEnter || c.svc==DirectEnter ||
                         c.svc==PoolEnter || c.svc==RegionEnter;
        const bool guard=c.svc==GuardEnter || c.svc==GuardLeave;
        U lock=r[0];
        if(guard){
            if(!ram.at(lock,4))return false;
            lock=enter?r[1]:ram.get(lock);
        }else if(c.svc==PoolEnter || c.svc==PoolLeave){
            if(!ram.at(lock,12))return false;
            lock=ram.get(lock+8);
        }else if(c.svc==RegionEnter || c.svc==RegionLeave){
            if(!ram.at(lock,0x9c))return false;
            lock+=0x90;
        }
        U depth{};
        if(enter){
            if(!events.enter(ram,lock,c.tls,depth))return false;
            if(guard)ram.put(r[0],lock);
            else r[0]=depth;
        }else{
            if(!events.leave(ram,lock,c.tls,depth))return false;
            if(!guard)r[0]=depth==1?0:(c.svc==DirectLeave?depth:depth-1);
        }
        return true;
    }
    case PrepareExit:
        // Preserve the title's requested exit state. Android owns the
        // activity lifecycle and needs no application-manager IPC.
        *ram.at(0x54a836,1)=9;
        *ram.at(0x54a83d,1)=uint8_t(r[0]^1);
        ready=active=false;
        break;
    case ExitApplication:
        // A title exit ends only this session. Never terminate Android's process.
        ready=active=false;
        if(!flushSaves())return false;
        relinquishDisplay(true);
        exitRequested=true;
        cancelled=true;
        events.stop();
        break;
    case DefaultAllocate:case DefaultRelease:
        reason="invalid default heap operation";
        return defaultStorage(c.tls,c.svc==DefaultAllocate,r[0],r[0]);
    case InitializeHeap:
        reason="unable to initialize expandable heap";
        if(!ram.at(r[0],0x58) || !heaps.open(ram,r[0]+0x18,r[1],r[2],r[3]&65535))return false;
        ram.put(r[0]+0x54,0);
        break;
    case FinalizeHeap:
        if(!ram.at(r[0],0x58))return false;
        if(ram.get(r[0]+0x18)){
            if(!closeHeap(r[0]+0x18))return false;
            ram.put(r[0]+0x18,0);
        }
        break;
    case OpenHeap:
        r[0]=heaps.open(ram,r[0],r[1],r[2],r[3]);
        return true;
    case CloseHeap:
        if(!closeHeap(r[0]))return false;
        break;
    case AllocateHeap:
        reason="unknown expandable heap";
        return ram.at(r[13],8) && heaps.allocate(ram,r[0],r[1],r[2],r[3],
            ram.get(r[13])&1,ram.get(r[13]+4)&255,r[0]);
    case ReleaseHeap:{
        reason="invalid expandable heap release";
        if(!retireStorage(r[1],heaps.payload(r[0],r[1])) ||
           !heaps.release(ram,r[0],r[1],r[0]))return false;
        return true;
    }
    case OpenPool:case ClosePool:case AllocateFront:case AllocateBack:
    case ReleaseBlock:case PoolUsage:{
        reason="invalid asset pool";
        auto* target=pool(r[0]);
        if(!target)return false;
        U lock=target->lockAddress(),depth{};
        if(c.svc==OpenPool || c.svc==ClosePool){
            if(!closePool(*target,c.tls))return false;
            if(c.svc==ClosePool)break;
            if(!defaultStorage(c.tls,true,12,lock) || !lock)return false;
            ram.put(lock,1);ram.put(lock+4,0);ram.put(lock+8,0);
            if(!target->open(ram,r[0],r[1],r[2],lock)){
                defaultStorage(c.tls,false,lock,depth);
                return false;
            }
            break;
        }
        if(!events.enter(ram,lock,c.tls,depth))return false;
        bool success=true;
        U result=0;
        if(c.svc==ReleaseBlock){
            success=retireStorage(r[1],target->payload(ram,r[1]));
            if(success)target->release(ram,r[1]);
        }
        else if(c.svc==PoolUsage)success=target->usage(ram,r[1],r[2],r[3]);
        else result=target->allocate(ram,r[1],c.svc==AllocateBack);
        if(!events.leave(ram,lock,c.tls,depth))return false;
        r[0]=result;
        return success;
    }
    case HeapCapacity:r[0]=heapLimit;return true;
    case HeapUsage:r[0]=allocated;return true;
    case ResizeLinear:case ResizeHeap:
        reason="invalid application heap size";
        if(!resizeHeap(c.svc==ResizeLinear,r[0]))return false;
        break;
    case ProcessIdentity:
        // All three SDK callers request the current application process.
        if(r[1]!=0xffff8001u){r[0]=Events::invalid;return true;}
        if(!ram.put(r[0],U(getpid())))return false;
        break;
    case ThreadIdentity:{
        // Duplicate the current game thread's lifetime token. Its value
        // must be closeable and must never expose a host thread ID.
        if(!ram.at(r[0],4))return false;
        U id{};
        const U result=events.duplicateThread(r[1],id);
        if(!result)ram.put(r[0],id);
        r[0]=result;
        return true;
    }
    case InitEvents:
        if(!ram.put(0x54ab54,Events::arbiter))return false;
        eventsReady=true;
        break;
    case SignalEvent:
        if(!eventsReady || !events.signal(ram,r[0]))return false;
        break;
    case CreateEvent:{
        if(!ram.at(r[0],4))return false;
        U id{};
        const U result=events.create(r[1],id);
        if(!result)ram.put(r[0],id);
        r[0]=result;
        return true;
    }
    case SetEvent:case ClearEvent:
        r[0]=events.set(r[0],c.svc==SetEvent);
        return true;
    case CloseEvent:
        if(r[0]==Events::arbiter && eventsReady){
            eventsReady=false;
            ram.put(0x54ab54,0);
            break;
        }
        r[0]=events.close(r[0]);
        return true;
    case WaitEvents:{
        reason="invalid event wait";
        if(!ram.at(r[0],4) || !ram.at(r[13],8))return false;
        std::array<U,256> ids{};
        if(r[2]>ids.size()){r[0]=Events::range;return true;}
        if(r[2]){
            auto* list=ram.at(r[1],4*r[2]);
            if(!list)return false;
            std::memcpy(ids.data(),list,4*r[2]);
        }
        auto ns=std::bit_cast<int64_t>(ram.get(r[13])|(Wide(ram.get(r[13]+4))<<32));
        U selected{};
        const U result=events.wait(ids.data(),r[2],r[3]!=0,ns,selected);
        if(!result && !r[3])ram.put(r[0],selected);
        r[0]=result;
        return true;
    }
    case WaitAddress:{
        if(!eventsReady || r[0]!=Events::arbiter){r[0]=Events::invalid;return true;}
        const auto ns=std::bit_cast<int64_t>(r[4]|(Wide(r[5])<<32));
        r[0]=events.address(ram,r[1],r[2],std::bit_cast<int32_t>(r[3]),ns);
        return true;
    }
    case Sleep:return deviceRequest(c,0x5aec58);
    case ClockTicks:{
        ++tickReads;
        const auto t=clockTicks(std::chrono::duration_cast<std::chrono::nanoseconds>(Clock::now()-epoch));
        r[0]=U(t);r[1]=U(t>>32);return true;
    }
    case LocalCalendar:{
        // The save menu expects local milliseconds since 1900, wrapped
        // to the same 2000..2099 calendar as the original date routine.
        const auto now=std::chrono::system_clock::now();
        const auto seconds=std::chrono::system_clock::to_time_t(now);
        std::tm local{};
        if(!localtime_r(&seconds,&local))return false;
        const int64_t ms=std::chrono::duration_cast<std::chrono::milliseconds>(
            now.time_since_epoch()).count()+(2208988800ll+local.tm_gmtoff)*1000;
        const auto time=calendarTime(ms);
        r[0]=U(time);r[1]=U(time>>32);return true;
    }
    case BeginInstrument:case SetInstrument:case SetNote:case SetVibrato:
        return instrumentRequest(c);
    case FindSoundSource:case StartSound:case RefreshSound:case SetSourceVariable:
    case StopSoundId:case SoundIdPlaying:
        return soundRequest(c);
    case StartNature:case SetNature:case StopNature:
        return natureCommand(c.svc,r[0],r[1],r[2]);
    case MusicPlaying:case MusicId:{
        const bool playing=musicPlaying(r[0]);
        r[0]=c.svc==MusicId?(playing?musicIds[r[0]]:UINT32_MAX):U(playing);
        return true;
    }
    case StopMusic:case PauseMusic:case ResumeMusic:{
        const U player=r[0];
        if(!musicPlaying(player))break;
        const bool stop=c.svc==StopMusic;
        const U frames=std::bit_cast<int32_t>(r[1])>0?r[1]:0;
        if(pendingMusic[player]>=0){
            if(stop){
                pendingMusic[player]=-1;
                musicIds[player]=fieldModes[player]=0;
                if(!audio.mixer.stopOwner(musicBase+4*player))return false;
                break;
            }
            if(!startMusic(player))break;
        }
        if(!audio.mixer.musicControl(player,stop,c.svc==PauseMusic,frames))return false;
        if(stop && !frames)musicIds[player]=fieldModes[player]=0;
        break;
    }
    case SetMusicVariable:{
        const U player=r[0];
        if(player>=pendingMusic.size())break;
        const U id=musicIds[player];
        if(id==fieldMusic){
            if(r[1]==0 && pendingMusic[player]>=0)pendingMusic[player]=int(r[2]==1);
            if(r[1]==2 && r[2]<=2){
                fieldModes[player]=r[2];
                if(pendingMusic[player]<0 && !audio.mixer.fieldMode(musicBase+4*player,r[2]))
                    return false;
            }
        }else if(id && pendingMusic[player]>=0){
            const U policy=selector(id);
            if((policy>>4)==4 && r[1]==0)pendingMusic[player]=int(r[2]!=0);
            if((policy>>4)==1 && r[1]==7)
                pendingMusic[player]=std::clamp(int(int16_t(r[2])),0,int(policy&15)-1);
        }
        break;
    }
    case PlayCue:{
        const U player=(r[1]-musicBase)/4;
        if(player<pendingMusic.size() && !(r[1]&3)){
            pendingMusic[player]=-1;
            musicIds[player]=r[2];
            fieldModes[player]=0;
            musicLevels[player]={};
            // Both start wrappers preserve r5 from the music request at
            // 0x36ec40. Other callers do not supply a fade-in duration.
            const bool musicCall=(r[14]==0x2dd4a4 && ram.get(r[13]+12)==0x36ecc4) ||
                                 (r[14]==0x2d44bc && ram.get(r[13]+4)==0x36eca0);
            musicFade[player]=musicCall && std::bit_cast<int32_t>(r[5])>0?r[5]:0;
            const U control=selector(r[2]);
            if(r[2]==fieldMusic || (((control>>4)==1 || (control>>4)==4) && (control&15))){
                pendingMusic[player]=int((control>>4)==4);
                r[0]=0;
                return true;
            }
            r[0]=startMusic(player)?0:1;
            return true;
        }
        if(playCue(r[2],r[1])){++played;r[0]=0;}
        else {
#ifndef __ANDROID__
            // Preserve the first failed requests in long host replays.
            if(missingCues<16)std::fprintf(stderr,
                "Unavailable sound %08x at frame %u, caller %08x\n",r[2],submitted,r[14]);
#endif
            ++missingCues;r[0]=1;
        }
        return true;
    }
    case UpdateGroups:
        if(!updateGroups(r[0]))return false;
        break;
    case InstallReverb:
        if(r[0]!=0 || !ram.at(r[1],36))return false;
        effects[0].settings=r[1];r[0]=1;return true;
    case InstallEffect:
        if(r[0]>1 || !ram.at(r[1],16))return false;
        effects[r[0]].settings=r[1];r[0]=1;return true;
    case EffectCallback:{
        if(r[0]>1)return false;
        const U bus=r[0];
        effects[bus].notify=r[1];effects[bus].arg=r[2];
        // The app can save and restore both registrations around a
        // suspension. Keep its visible callback words in sync as well.
        if(!ram.put(0x5b6388+4*bus,r[1]) || !ram.put(0x5b6390+4*bus,r[2]))return false;
        break;
    }
    case ReadEffectCallback:{
        if(r[0]!=0x5b6378 || r[1]>1 || !ram.at(r[2],4) || !ram.at(r[3],4))return false;
        const auto& bus=effects[r[1]];
        ram.put(r[2],bus.notify);
        ram.put(r[3],bus.arg);
        r[0]=bus.arg;
        return true;
    }
    case RemoveEffect:
        if(r[0]>1)return false;
        // The callback registration and the running effect have
        // independent lifetimes. Stop the tail even on a same-frame swap.
        effects[r[0]].settings=0;
        if(!updateDelay())return false;
        r[0]=1;return true;
    case StopAudioGroup:
        if(r[0]<0x4000000 || r[0]>=0x400000a || !audio.mixer.stopGroup(r[0]&255))return false;
        for(U i=0;i<soundSources.size();++i)
            if(soundSources[i].id && soundSources[i].group==(r[0]&255))releaseSource(i,false);
        if((r[0]&255)==5)instrument={};
        if((r[0]&255)==8){pendingMusic.fill(-1);musicIds={};fieldModes={};}
        if((r[0]&255)==9)nature={};
        break;
    case UpdateSound:{
        const U player=r[0];
        auto* state=ram.at(player,0x48a);
        if(!state)return false;
        if(state[0x488]==4){
            // Keep fractional display ticks between calls. Game state
            // changes at the sound tick while AAudio mixes continuously.
            if(state[0x489]<2)break;
            reason="native music update";
            if(!advanceMusic(c) || !updateGroups(player+0x3b0))return false;
            setListener(player+0x458,false);
        }else if(state[0x488]==2 || state[0x488]==3){
            // The file service already completed the read on this thread.
            // The request's status byte replaces the SDK queue pump.
            const U request=ram.get(player);
            const auto* record=ram.at(request,20);
            if(!record)return false;
            if(record[8]!=1)break;
            const U archive=ram.get(player+0x30),size=ram.get(request+4);
            if(ram.get(request)!=0 || !archive || ram.get(request+16)!=archive)return false;
            if(state[0x488]==2){
                state[0x488]=3;
                break;
            }
            reason="invalid sound player archive";
            const auto* source=ram.at(archive,size);
            SoundBlocks blocks;
            if(!validSoundArchive(source,size,&blocks))return false;
            // Some game queries still read these CSAR fields. Audio voices
            // themselves reference the immutable prepared PCM and cue data.
            const U reader=player+0x40,header=reader+0x110;
            std::memcpy(state+0x150,source,56);
            ram.put(reader+4,header);
            ram.put(reader+0x108,blocks.files);
            ram.put(reader+0x10c,archive);
            ram.put(header+0x38,blocks.strings?archive+blocks.strings:0);
            ram.put(header+0x3c,archive+blocks.info);
            // The game writes volume and walks the active-sound lists in each player.
            constexpr U groups=10, stride=0x48;
            U group=assetPools[0].allocate(ram,groups*stride,false);
            auto* memory=ram.at(group,groups*stride);
            if(!memory)return false;
            std::memset(memory,0,groups*stride);
            for(U i=0;i<groups;++i){
                U base=group+i*stride;
                for(U item:{4,16,28}){ram.put(base+item,base+item);ram.put(base+item+4,base+item);}
                ram.put(base+0x2c,0x3f800000);
            }
            U mixer=player+0x3b0;
            ram.put(mixer+4,player+0x40);ram.put(mixer+0x20,groups);
            ram.put(mixer+0x24,group);ram.put(0x54abbc,mixer);
            setListener(player+0x458,true);
            // The native archive reader replaces 0x453120. Retain its
            // title-specific preset initializers (0x4532ec..0x453318)
            // before publishing the player. They install bus A, register
            // the effect callback and build the eighteen bus B presets.
            // Keep the workspace addresses visible to the game. Actual
            // delay history lives in the native mixer.
            reason="sound effect initialization";
            U bytes{},work{},ignored{};
            if(!callback(c,0x465a80,0,bytes) || !bytes || bytes>Memory::heapLimit ||
               !heaps.allocate(ram,ram.get(player+4),bytes,32,0,0,0,work) || !work)return false;
            auto setup=c;
            setup.r[1]=bytes;
            if(!callback(setup,0x465b34,work,ignored) || !updateDelay())return false;
            state[0x488]=4;
        }
        state[0x489]=0;
        break;
    }
    case ReleaseMesh:case StoreMesh:case PoseMesh:case EmitMesh:
        return meshRequest(c);
    case DrawObject:return drawObject(r[0],r[1]);
    case SelectMaterial:
        sceneMesh=r[4];
        sceneMaterial=r[1];
        return true;
    case OpenSoundArchive:{
        // Preserve the player's request and archive fields for the game's
        // two-step loading state. Samples and notes stay in the native pack.
        const U player=r[0];
        if(!ram.at(player,0x48a))return false;
        constexpr char name[]="sound/QueenSound.bcsar";
        constexpr char path[]="rom:/sound/QueenSound.bcsar";
        assetName=name;
        Wide bytes{};
        const auto* source=saria_asset(&assets,name,&bytes);
        if(!source){reason="missing archive";return false;}
        if(bytes>Memory::heapLimit || !validSoundArchive(source,bytes)){
            reason="invalid QueenSound archive";
            return false;
        }
        if(!openAudio())return false;
        const U owner=ram.get(player+4);
        U address{};
        reason="sound archive allocation failed";
        const Wide offset=packOffset+Wide(source-assets.data);
        const U page=ram.pageBytes();
        // Prefer a payload that has the same in-page offset as the APK.
        // If the alignment gap will not fit, preserve the ordinary heap path.
        if(packFd>=0 && page && !(offset&3) &&
           !heaps.allocate(ram,owner,U(bytes),page,0,0,0,address,U(offset%page)))return false;
        if(!address && (!heaps.allocate(ram,owner,U(bytes),4,0,0,0,address) || !address))return false;
        const U request=assetPools[0].allocate(ram,0x118,false);
        auto* record=ram.at(request,0x118);
        if(!record || !ram.loadArchive(address,source,U(bytes),packFd,offset)){
            if(request)assetPools[0].release(ram,request);
            U count{};
            heaps.release(ram,owner,address,count);
            return false;
        }
        std::memset(record,0,0x118);
        for(size_t i=0;i<sizeof(path);++i)record[20+2*i]=path[i];
        ram.put(request+4,U(bytes));
        ram.put(request+12,4);
        ram.put(request+16,address);
        record[8]=1;
        ram.put(player+0x30,address);
        ram.put(player,request);
        ++loadedAssets;
        r[0]=request;
        return true;
    }
    case StreamSeek:case StreamRead:case StreamLength:case StreamResize:case StreamWrite:
        return streamRequest(c);
    case CommitSaves:
        if(!ram.at(r[0],6) || std::memcmp(ram.at(r[0],6),"data:",6) || !flushSaves())return false;
        break;
    case FileOpen: case FileLength: case FileRead: case FileClose:
        return deviceRequest(c,0x5aec58);
    case AssetSize:{
        reason="invalid archive path";
        auto* name=reinterpret_cast<const char*>(ram.terminated(r[0],512));
        if(!name || std::strncmp(name,"rom:/",5))return false;
        assetName=name+5;
        Wide size{};
        const auto* data=saria_asset(&assets,name+5,&size);
        // The object table includes optional archives. The SDK size query
        // returns zero when the file is absent (US Rev 1, 0x3250b4).
        if(!data && r[14]==0x2e4efc){r[0]=0;return true;}
        if(!data || !size || size>64*1024*1024) {
            reason="missing archive";
            return false;
        }
        if(assetName=="sound/QueenSound.bcsar" && !validSoundArchive(data,size)){
            reason="invalid QueenSound archive";
            return false;
        }
        r[0]=U(size);
        return true;
    }
    case QueueAsset:
        // Finish before returning to the requesting thread. A null item
        // was the shutdown sentinel for the old file worker.
        if(!mounted || r[0]!=0x565510)return false;
        if(r[1] && !readAsset(c,r[1]))return false;
        break;
    case WaitDisplay:{
        if(!paceDisplay(r[0]))return false;
        if(!notifyDisplay(c,0) || !notifyDisplay(c,1))return false;
        break;
    }
    case SetUniforms:
        if(r[1]>=96 || r[2]>96-r[1] || !ram.at(r[3],16*r[2]))return false;
        std::memcpy(uniforms[r[1]],ram.at(r[3],16*r[2]),16*r[2]);
        break;
    case UpdateMaterialColors:case UpdateMaterialMatrix:case UpdateProjector:case UpdateMaterialImage:
        reason="invalid live material update";
        if(!updateMaterial(c))return false;
        break;
    case SelectFog:
        reason="invalid scene fog";
        if(!r[1] || !selectFog(r[0]))return false;
        break;
    case ClearFog:
        fog[1]=0;
        break;
    case StageColor:
        reason="invalid material color";
        if(!stageColor(c))return false;
        break;
    case DrawUi:case DrawIndexed:
        if(!draw(c))return false;
        break;
    case SetSurface:
        return deviceRequest(c,0x5aec58);
    case OpenDisplay:
        return deviceRequest(c,0x5aec58);
    case AcquireDisplay:
        if(display==Display::Released){
            display=Display::Owned;
            nextDisplay=Clock::now();
        }
        break;
    case ReleaseDisplay:
        if(display==Display::Owned)relinquishDisplay(false);
        break;
    case CloseDisplay:
        relinquishDisplay(true);
        break;
    case SaveDisplay:case RestoreDisplay:
        // The system VRAM save/restore requests bracket an app switch.
        // Native image storage belongs to this session for its full life,
        // including when the window and Vulkan resources are destroyed.
        if(display==Display::Closed)return false;
        break;
    case ShowDisplay:
        // Android unblanks the window on presentation. No LCD control.
        break;
    case RegisterDisplay: case PublishBuffer:
        return deviceRequest(c,0x5aec58);
    case FinishView:return finishView(r[1]);
    case CopyBuffer:return copyBuffer(r[0],r[1],r[2]);
    case BootQueue:{
#ifndef SARIA_VERIFY_VIEWS
        reason="unexpected display queue submission";
        return false;
#else
        // Reference builds also execute the old synchronous display queue.
        constexpr U graphics=0x5a6f30;
        const U list=ram.get(graphics+0xa0);
        if(!ram.at(list,48))return false;
        const U count=ram.get(list+32);
        if(count>ram.get(list+28))return false;
        reason="native display does not match the transfer list";
        if(!compareViews(ram.get(list+24),ram.get(list+36),count))return false;
        ram.put(list+36,count);
        ram.put(list+40,count);
        *ram.at(graphics+17,1)=0;
        if(r[14]==0x312d7c)break;
        [[fallthrough]];
#endif
    }
    case PresentFrame:
        audio.service();
        if(!updateDelay())return false;
        updateMusic();
        if(!updateNature() || !updateSources() || !updateInstrument() || !presentFrame())return false;
        break;
    case OfflineStart:offline=true;break;
    case OfflineMode:if(!offline || r[0]!=0)return false;break;
    case ReadTouch:{
        if(!inputReady || !r[2] || !ram.at(r[1],8) || !ram.at(r[3],4))return false;
        const U page=menuPage();
        U sample=controls.readTouch(page,page==itemsPage);
        if(!sample)sample=plus.tabTouch;
        ram.put(r[1],sample & 0x7fffffff);
        ram.put(r[1]+4,sample>>31);
        ram.put(r[3],1);
        break;
    }
    case ReadPad:{
        if(!inputReady || !r[2] || !ram.at(r[1],16) || !ram.at(r[3],4))return false;
        U generation{},drop{};
        auto sample=controls.readPad(&generation,&drop);
        if(drop && menuPage()==itemsPage){
            // Use the same equip actions as the physical buttons. The item
            // handler retains age checks, restrictions, sounds and animation.
            namespace Items=OOT3D::ItemEquip;
            const U col=ram.get(Items::Items+0x78),row=ram.get(Items::Items+0x7c);
            const int x=drop&255,y=(drop>>8)&255;
            PlusMemory memory{ram};
            if(col<5 && row<4 && std::abs(x-int(32+48*col))<=26 &&
               std::abs(y-int(28+48*row))<=26 && Items::Ready(memory)){
                constexpr U equip[]={1u<<12,1u<<10,1u<<11,1u<<13};
                sample[0]|=equip[OOT3D::PauseMenu::Slot((drop>>16)&255)];
            }
        }
        plus.poll(*this,sample,generation);
        std::memcpy(ram.at(r[1],16),sample.data(),16);
        ram.put(r[3],1);
        break;
    }
    case OpenInput: case EnableAcceleration: case DisableAcceleration: case ReadAcceleration: case EnableMotion: case ReadMotionHistory: case ResetOrientation: case ReadOrientation: case BeginSettings: case EndSettings: case Region: case ReadSettings: case AppStart: case Activate:
        return deviceRequest(c,0x5aec58);
    case OpenRomCache:
        reason="invalid ROM cache reservation";
        if(!romCache.open(ram,r[0],r[1]))return false;
        break;
    case EnableRomCache:
        if(!romCache.enable(ram))return false;
        r[0]=1;
        return true;
    case TrimRomCache:
        romCache.clear();
        break;
    case CloseRomCache:
        // All reads complete on this thread. No pending worker to drain.
        romCache.close(ram);
        break;
    case MountSaves:
        if(!saves.available() || !ram.at(r[0],6) || std::memcmp(ram.at(r[0],6),"data:",6)){
            reason="save directory unavailable";return false;
        }
        break;
    case Mount:
        if(!started || !assets.data || !ram.at(0x50c0cc,17)){reason="asset pack unavailable";return false;}
        mounted=true;
        *ram.at(0x50c0cd,1)=1;
        *ram.at(0x50c0dc,1)=0;
        break;
    case Unmount:
        if(!ram.at(0x50c0cc,17))return false;
        // All writes have completed. No SDK thread, stack or handle was
        // created at mount. Submitted draws retain their own mesh data.
        if(!flushSaves())return false;
        mounted=false;
        romCache.close(ram);
        files={};
        archives.clear();
        models.clear();
        building.clear();
        sceneMesh=sceneMaterial=animatedMaterial=colorMask=0;
        fog.fill(0);
        fogOffset=0;
        *ram.at(0x50c0cd,1)=0;
        ram.put(0x50c0d0,0);
        ram.put(0x50c0d8,0);
        *ram.at(0x50c0dc,1)=1;
        break;
    case AppReady:
        if(!active || !mounted || !inputReady)return false;
        ready=true;
        break;
    case Priority:
        return deviceRequest(c,0x5aec58);
    case Fatal:reason="game aborted";return false;
    default:return false;
    }
    r[0]=0;
    return true;
}
}
