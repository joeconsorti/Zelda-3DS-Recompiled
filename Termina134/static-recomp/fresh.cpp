#include <ctime>
#include "cartridge_pack.hpp"
#include "local_dialogue.hpp"
#include "startup_threads.hpp"
#include <map>
#include <memory>
#include "port/device_request.hpp"
#include "port/delay.hpp"
#include "fresh_bindings.hpp"
#include "port/render/actor_visibility.hpp"
#include "port/events.hpp"
#include "phone/runner.hpp"
#include "request.hpp"
#include "observe.hpp"
#include "display_check.hpp"
#include "audio_check.hpp"
#include "save_check.hpp"
#include "joker_audio.hpp"
#include "check_metadata.hpp"
#include "check_banks.hpp"
#include "port/memory.hpp"
#include <fstream>
#include <cstdio>
#include <cassert>
#ifdef TERMINA_SESSION
#include "mm_session.hpp"
#include "mm_pause.hpp"
#include "mm_pause_photo.hpp"
#include "mm3d/menu_page_switch.h"
#include "mm_roll_run.hpp"
#ifdef MM_FLYOUT
#include "verification/flyout.hpp"
#endif
#include "mm_overlay.hpp"
#include <sstream>
#endif
#ifdef TERMINA_DIRECT
#include "mm_camera.hpp"
#include "mm_dek_sites.hpp"
#include "mm_hud.hpp"
#include "mm_dek_runtime.hpp"
#include "mm_classic.hpp"
#include "mm_rewind.hpp"
#include "mm_owl.hpp"
#include "mm_owl_return.hpp"
#endif
#ifdef TERMINA_NATIVE_SCENE
#include "mm_render_check.hpp"
#endif
using namespace saria;
#ifdef TERMINA_NATIVE_SCENE
#include "check_step.hpp"
#endif
std::vector<U> readFile(const char* path){
    std::ifstream f(path,std::ios::ate|std::ios::binary);
    if(!f || f.tellg()<=0 || f.tellg()%4)throw std::runtime_error(path);
    std::vector<U> v(f.tellg()/4);
    f.seekg(0);if(!f.read((char*)v.data(),v.size()*4))throw std::runtime_error(path);
    return v;
}
struct Boot : port::Platform {
#ifdef TERMINA_DIRECT
    port::MmCamera camera;
    port::MmHud hud;
    port::DekRuntime dek;
    port::ClassicSession classic;
    port::Rewind rewind;
    port::OwlArrival arrival;
#endif
    AssetDispatch requests;
    DisplayCheck check;
#ifdef TERMINA_NATIVE_SCENE
    port::RenderCheck graphics;
    StepCheck step;
#endif
#ifdef TERMINA_SESSION
    static constexpr bool live=true;
    port::MmPause pause;
    MM3D::MenuPageSwitch::Hook pageSwitch;
    port::RollRun rollRun;
    std::vector<U> table,initial;
    std::unique_ptr<phone::Executable> module;
    std::string thumbTable;
    port::RequestName requestName{};
    static constexpr bool reference=false;
#else
    static constexpr bool live=false;
    bool reference=std::getenv("TRACE_VIEWS")!=nullptr;
#endif
    // The three static calls and a possible indirect call share the same
    // output policy. Only the offline comparison keeps the original views.
    bool closeView(U target){
#ifdef TERMINA_SESSION
        const U first=routed;
#endif
        if(!finishView(target))return false;
#ifdef TERMINA_SESSION
        if(target==0x400)frame.mainFinished=true;
        else{
            if(target==0x401)port::MmOverlay::collect(frame,first);
            frame.draws.resize(first);
            routed=first;
        }
#endif
        return true;
    }
    U presents{};
    // The test driver feeds normal input through Controls at the next VBlank.
    std::map<U,U> buttons,touches;
    struct Stick {float x,y;};
    std::map<U,Stick> stick;
    U padMask{},touchSample{};
    Stick axis{};
    bool loadStick(const char* path){
        if(!path)return true;
        std::ifstream file(path);
        if(!file)return false;
        U n;Stick v{};
        while(file>>std::ws && !file.eof())
            if(!(file>>n>>v.x>>v.y) || !n || !std::isfinite(v.x) || !std::isfinite(v.y) ||
               std::abs(v.x)>1 || std::abs(v.y)>1 || !stick.emplace(n,v).second)return false;
        return file.eof();
    }
    bool loadButtons(const char* path,std::map<U,U>& map){
        if(!path)return true;
        std::ifstream file(path);
        if(!file)return false;
        U n,mask;
        while(file>>std::ws && !file.eof()){
            if(!(file>>std::dec>>n>>std::hex>>mask) || !n || !map.emplace(n,mask).second)return false;
        }
        return file.eof();
    }
    // Test runner only. Advance monotonically within each presentation so
    // comparing two ARM builds doesn't depend on scheduler or logging speed.
    const bool deterministic=!live && getenv("MM_TEST_CLOCK")!=nullptr;
    Wide testTicks{};
    Wide nextTick(){
        return testTicks=std::max<Wide>(testTicks+268,Wide(presents+1)*268111856/30);
    }
    float peak{};
    // Measure actual callback samples in consecutive windows. Trigger counts
    // alone cannot distinguish silent cues or a stalled stream.
    double energy[2]{};
    U samplesMeasured{};
    const bool traceMix=getenv("MM_TRACE_MIX")!=nullptr;
    U totalNodes{},totalImmediate{},totalU8{},totalU16{},totalCopies{},totalUniforms{},totalViews{};
    Wide dataChecked{};
    bool savesMounted{};
    U saveMounts{},saveCommits{},saveCloses{};
    std::map<U,U> imports;
    JokerAudio sound;
    port::CartridgePack pack;
    unsigned delivered{};
    U mount{};
    unsigned hits{},ctors{};
    static Status handle(Context& c,U op,U pc){
        using namespace port;
        auto& b=*static_cast<Boot*>(c.opaque);
        auto& r=c.r;
        if(!live && op!=phone::observeEntry){
            ++b.hits;
            ++b.imports[pc];
        }
#ifdef TERMINA_DIRECT
#ifdef TERMINA_SESSION
        // Leave photo allocation, ownership, the transfer fence and page
        // transition entirely with the retail code. Replace only its two
        // pixel loops, falling through for any other texture or format.
        if(op==photoPack){
            if(pc!=0x120648)return invalid_input;
            constexpr U transfer=PausePhoto::transfer;
            auto* src=b.ram.at(r[4],400*240*3);
            auto* dst=b.ram.at(r[8],PausePhoto::bytes);
            if(r[7]==transfer && !r[5] && src && dst &&
               (r[8]==b.ram.get(transfer+4) || r[8]==b.ram.get(transfer+8))){
                PausePhoto::pack(src,dst);
                c.continuation=0x12069c;
            }else{
                r[1]=3*r[5];
                c.continuation=pc+4;
            }
            return ok;
        }
        if(op==photoTile){
            if(pc!=0x15be30)return invalid_input;
            const U sp=r[13];
            if(r[4]==512 && r[5]==256 && b.ram.get(sp+0x48)==1 &&
               b.ram.get(sp+0x1c)==PausePhoto::bytes){
                const U source=b.ram.get(sp+0xbc),desc=b.ram.get(sp+0x80);
                if(source && (source==b.ram.get(PausePhoto::transfer+4) ||
                              source==b.ram.get(PausePhoto::transfer+8)) &&
                   b.ram.get(desc+0x1c)==3){
                    auto* src=b.ram.at(source,PausePhoto::bytes);
                    auto* dst=b.ram.at(b.ram.get(desc+4),PausePhoto::bytes);
                    if(src && dst && src!=dst){
                        PausePhoto::tile(src,dst);
                        c.continuation=0x15c568;
                        return ok;
                    }
                }
            }
            if(!b.ram.put(sp+0x34,r[4]) || !b.ram.put(sp+0x38,r[5]))return bad_memory;
            c.continuation=pc+4;
            return ok;
        }
        if(op==dashInput){
            PlusMemory m{b.ram};
            b.rollRun.observe(m,r[4]);
            b.pause.carry(m,r[4],r[5]);
            if(b.pause.takeJump(m,r[4],r[5])){
                // US 1.1's ledge launch sets the airborne action, takeoff
                // clip, voice, foot sound and fall origin together.
                auto child=c;
                child.r[0]=r[5];child.r[1]=r[4];
                child.r[2]=*m.GetPointer(r[4]+0x207)?0x136:0x1b1;
                child.r[3]=0x100080d;
                child.fp[0]=std::bit_cast<U>(MmPause::jumpSpeed);
                child.r[14]=0xfffffff0;
                auto rc=b.requests.executable->run(&child,0x1ee910);
                if(rc!=bad_target || child.missing_target!=0xfffffff0 ||
                   child.r[13]!=r[13])return host_failure;
                c.remaining=child.remaining;
                b.pause.launch(m,r[4],r[5]);
            }
#if defined(MM_PICKUP_REPLAY) && !defined(__ANDROID__)
            if(b.presents==666 && !getenv("MM_SKIP_PICKUP")){
                auto value=[&](U at){return std::bit_cast<float>(b.ram.get(at));};
                U player=r[4],game=r[5];
                const float x=value(player+0x24),y=value(player+0x28),z=value(player+0x2c);
                float dx=x-value(game+0x408+0x5c),dz=z-value(game+0x408+0x64);
                float length=std::max(1.f,std::hypot(dx,dz));dx/=length;dz/=length;
                for(int slot=0;slot<2;slot++){
                    const float side=slot?44.f:-44.f;
                    auto ch=c;
                    ch.r[0]=game+0x20b0;ch.r[1]=game;ch.r[2]=14;ch.r[3]=0;
                    ch.fp[0]=std::bit_cast<U>(x+40*dx+side*dz);
                    ch.fp[1]=std::bit_cast<U>(y+15.f);
                    ch.fp[2]=std::bit_cast<U>(z+40*dz-side*dx);
                    ch.r[13]=(r[13]-32)&~7u;ch.r[14]=0xfffffff0;
                    for(int i=0;i<4;i++)b.ram.put(ch.r[13]+4*i,i==2?(slot?6:3):0);
                    auto result=b.requests.executable->run(&ch,0x22053c);
                    fprintf(stderr,"Pickup %u result=%d actor=%x player=%x xyz=%f %f %f\n",slot,result,ch.r[0],player,x,y,z);
                    if(result!=bad_target||ch.missing_target!=0xfffffff0)return host_failure;
                    c.remaining=ch.remaining;
                }
            }
            if(b.presents>=710 && b.presents<=800)
                fprintf(stderr,"Roll %u %x %x %d %f\n",b.presents,b.ram.get(0x7ac234),
                        b.ram.get(r[4]+0xe14),b.rollRun.dash,std::bit_cast<float>(b.ram.get(r[4]+0x70)));
#endif
            r[3]=b.ram.get(pc+8+0x144);
            return ok;
        }
        if(op==dashSpeed){
            auto ptr=b.ram.at(r[4]+0x20b,1);
            if(!ptr)return bad_memory;
            r[0]=b.rollRun.speedTest(r[4],*ptr);
            return ok;
        }
        if(op>=menuSite && op<menuSite+8){
            namespace pages=MM3D::MenuPageSwitch;
            const U i=op-menuSite;
            if(pages::PCs[i]!=pc)return invalid_input;
            PlusMemory m{b.ram};
            auto& hook=b.pageSwitch;
            switch(i){
            case 0:
                b.pause.dispatch(m,r[0]);
                hook.Tick(m,r[0],false,std::exchange(b.pause.touchTab,0u));
                r[4]=r[0];break;
            case 1:{
                // Run the native capture pipeline in this manager update.
                // The Android scene uses the retained Vulkan frame. Both
                // guest buffers still get their normal allocation and copy.
                const bool switching=hook.PairPending(m,r[1]);
                const U page=switching?hook.target:b.pause.target;
                if(auto game=b.pause.captureOwner(m,r[1],switching?page:0)){
                    const U owner=b.ram.get(0x66889c);
                    const auto phase=[&]{return b.ram.get(owner+0x184)>>16;};
                    auto invoke=[&](U entry,U a,U arg){
                        auto child=c;
                        child.r[0]=a;child.r[1]=arg;child.r[14]=0xfffffff0;
                        auto status=b.requests.executable->run(&child,entry);
                        if(status!=bad_target || child.missing_target!=0xfffffff0 ||
                           child.r[13]!=r[13])return false;
                        c.remaining=child.remaining;
                        return true;
                    };
                    for(unsigned step=0;step<4 && phase()>=1 && phase()<=3;++step)
                        if(!invoke(0x17fa38,game+0x11010,game))return host_failure;
                    constexpr U transfer=0x6b7b74;
                    // Only a normal 512x256 inventory photo. Other kinds or
                    // an unprepared display stay on the stock polling path.
                    if(phase()==4 && (b.ram.get(transfer+0x1c)&0xffffff)==2 &&
                       m.Mapped(b.ram.get(transfer+12),400*240*3) &&
                       m.Mapped(b.ram.get(transfer+20),400*240*3)){
                        if(!invoke(0x11232c,transfer,0) || !invoke(0x11232c,transfer,0))
                            return host_failure;
                        if((b.ram.get(transfer+0x1c)&0xff0000) &&
                           !invoke(0x17fa38,game+0x11010,game))return host_failure;
                        // Recheck the page's own readiness after completing
                        // the normal copy. Gear owns a separate photo loader.
                        const U vt=b.ram.get(page);
                        if(phase()==8 && (vt==pages::ItemsVtable || vt==pages::MasksVtable)){
                            auto ready=c;
                            ready.r[0]=page;ready.r[1]=r[1];ready.r[14]=0xfffffff0;
                            auto rc=b.requests.executable->run(&ready,b.ram.get(vt+0x18));
                            if(rc!=bad_target || ready.missing_target!=0xfffffff0 ||
                               ready.r[13]!=r[13])return host_failure;
                            c.remaining=ready.remaining;
                            m.Write8(r[1]+16,ready.r[0]!=0);
                        }
                    }
                }
                // Direct entry to Gear does not create a photo. Masks
                // PrepareOpen can create one *after* Tick checked ownership.
                // Don't let the outgoing page destroy the new page's photo.
                if(switching && (hook.target_vtable==pages::ItemsVtable ||
                                 hook.target_vtable==pages::MasksVtable))
                    hook.preserve_capture=true;
                r[14]=pc+4;
                if(switching || b.pause.returning(m,r[1]) || b.pause.enteringNotebook(m,r[1])){r[0]=1;c.continuation=r[14];}
                else c.continuation=r[2];
                break;
            }
            case 2:
                if(b.pause.retiringHud(m,r[14]) || hook.FinishLayout(m,r[0]))c.fp[0]=std::bit_cast<U>(10.f);
                r[4]=r[0];break;
            case 6:c.fp[1]=pages::GearBackdropAlpha();break;
            default:{
                std::array<U,16> regs{};
                std::copy_n(r,15,regs.begin());
                if(i==7)hook.MapCloseSound(m,regs);else hook.CaptureCall(m,regs,i);
                r[14]=regs[14];c.continuation=regs[15];
            }}
            return ok;
        }
#endif
        if(aimOp(op)){
            PlusMemory m{b.ram};
            return b.dek.aim.step(m,c,op-aimBase,pc,&b.gyro)?ok:bad_memory;
        }
        if(priceOp(op)){
            if(retailPrices[op-priceBase].pc!=pc)return invalid_input;
            PlusMemory m{b.ram};
            b.dek.purchase(m,c,op,pc);
            return ok;
        }
#endif
        U id=0;
        switch(op){
#ifdef TERMINA_DIRECT
        case circlePad:case cameraMode:case orbitEntry:case orbitRadius:{
            PlusMemory m{b.ram};
            if(op==circlePad){
                r[0]=r[8]+0x1000;
                b.camera.pad(m,r[0]);
            }else if(op==cameraMode){
                r[1]=b.camera.change(m,r[0],r[1]);
                r[4]=r[0]+0x100;
            }else if(op==orbitEntry)b.camera.entry(m,r);
            else b.camera.radius(m,r);
            return ok;
        }
        case clockRate:case sceneRate:case clockCopy:case npcRate:
        case continueDeath:case deathSound:
        case titleMatrices:case titleBone:case questBind:case questLeave:case questEnd:
        case questCapture:case questMark:case questSync:case questRefresh:case questClose:
        case scheduleLoad:case scheduleStop:case scheduleAlarm:case messageLookup:
        case songDialog:case songChoice:case songAccept:case songJump:{
            PlusMemory m{b.ram};
            b.dek.dispatch(m,b.hud,c,op,pc);
            return ok;
        }
        case returnIdle:b.arrival.idle(b.ram,c,pc);return ok;
        case returnDone:{
            PlusMemory m{b.ram};b.arrival.finish(m,c);return ok;
        }
        case returnCue:{
            ReturnMemory m{{b.ram},b.arrival.notice.player};
            r[14]=pc+4;
            c.continuation=b.arrival.notice.SuppressFocusSound(m,r)?pc+4:0x2004d4;
            return ok;
        }
        case actorBounds:{
            if(pc!=0x1754d8)return invalid_input;
            c.fp[0]=c.fp[16]; // vmov s0,s16 before the draw visibility call
            saria::port::visibility::drawBounds(b.ram,r[4],b.ram.get(r[0]+0x20dc),0x24,0xf0,
                                                c.fp[3],c.fp[1],c.fp[0],b.camera.ratio);
            return ok;
        }
        case returnBars:{
            PlusMemory m{b.ram};
            if(!m.Mapped(r[0]+1,1))return bad_memory;
            const auto height=U(*m.GetPointer(r[0]+1));
            r[4]=b.arrival.notice.HideFocusBars(m)?0:(height&128?height|0xffffff00u:height);
            return ok;
        }
        case confirmRewind:{
            PlusMemory m{b.ram};
            if(!m.Mapped(r[1]+0x66,2))return bad_memory;
            MM3D::DeathPenalties::StoreHalf(m,r[1]+0x66,r[0]);
            if(r[0]==0x16)b.hud.rewindAccepted=true;
            b.rewind.confirm(m,r[1]-0x8300,r[0]);
            return ok;
        }
        case cycleSave:case walletDeath:case owlIntro:case owlTatl:case owlOffer:case owlEntry:{
            PlusMemory m{b.ram};
            if(op==cycleSave){
                if(!b.rewind.enter(m,b.saves,c,pc))return host_failure;
            }else if(op==walletDeath){
                if(!m.Mapped(r[0]+0xac,2))return bad_memory;
                MM3D::DeathPenalties::Death(m,r,MM3D::DeathPenalties::lose_rupees);
            }else if(op==owlTatl){
                if(!m.Mapped(r[0]+0x2d3,1))return bad_memory;
                r[0]=MM3D::OwlIntro::TatlFlags(*m.GetPointer(r[0]+0x2d3));
            }else{
                OwlMemory owl{{b.ram},r[0]};
                if(op==owlEntry){
                    owl.update();r[4]=r[0];
                }else if(op==owlIntro){
                    r[4]=r[0];c.continuation=pc+4;
                    if(owl.feather()){r[0]=1;c.continuation=0x43fc50;}
                    else if(MM3D::OwlIntro::disabled){
                        r[14]=0x43fc50;c.continuation=OwlMemory::idle;
                    }
                }else{
                    c.continuation=pc+4;
                    if(!owl.feather() && !owl.locked()){r[14]=pc+4;c.continuation=0x3c3384;}
                }
            }
            return ok;
        }
        case recordBegin:case recordPoll:case recordEnd:case recordRead:
        case recordLoaded:case owlTick:{
            PlusMemory m{b.ram};
            auto& state=b.classic;
            if(op==recordBegin){
                const U caller=m.Read(r[13]+12).value_or(0);
#ifndef __ANDROID__
                if(getenv("MM_OWL_TEST") || getenv("MM_TIME_TEST"))printf("Save writer caller=%x slot=%u ctx=%x delta=%x mode=%x\n",caller,state.current(m),r[5],r[0]-r[5],m.Read(r[5]+0x13c).value_or(0));
#endif
                state.begin(m,b.saves,r[0],caller,caller==0x16f558?r[4]:r[5]);
                r[4]=r[0];
            }else if(op==recordPoll){
                auto result=m.Read(r[0]+8);
                if(!result)return bad_memory;
                r[0]=*result;
                if(state.writer==r[4])state.success=!(r[0]&0x80000000u);
                if(!(r[0]&0x80000000u) && ClassicStore::copyCompleted(m,b.saves,r[13]))state.listed=false;
            }else if(op==recordEnd){
                if(!m.Mapped(r[4]+16,2))return bad_memory;
                r[0]=b.ram.get(r[4]+16)&65535;
                if(!r[0])state.finish(m,b.saves,r[4]);
            }else if(op==recordRead){
                r[0]=r[5];state.loaded=!(m.Read(r[5]+8).value_or(~0u)&0x80000000u);
            }else if(op==recordLoaded){
                r[4]=b.ram.get(0x346cd4);
                state.stageLoad(m,r[4]);
            }else if(op==owlTick){
                r[1]=r[4]+0x20c;
                if(state.tick(m,r[5])){b.titleRequested=true;return timeslice;}
            }
            return ok;
        }
        case changeHP:
            r[2]=MM3D::Difficulty::ApplyDamage(r[2],r[4],MM3D::Difficulty::damage_multiplier);
            return ok;
        case defense:
            r[4]=MM3D::Difficulty::DefenseDelta(r[4],r[1],c.flags,MM3D::Difficulty::weaker_enhanced_defense);
            return ok;
        case spawnDrop:{
            namespace difficulty=MM3D::Difficulty;
            PlusMemory m{b.ram};
            if(r[13]<16 || !m.Mapped(r[13]-16,28))return bad_memory;
            std::array<U,16> regs{};
            std::copy_n(r,15,regs.begin());
            regs[15]=pc+4;
            difficulty::Spawn(m,regs,difficulty::disable_heart_drops,difficulty::disable_rupee_drops,
                difficulty::disable_fairy_drops,difficulty::disable_magic_drops,difficulty::disable_ammo_pickups);
            std::copy_n(regs.begin(),15,r);c.continuation=regs[15];
            return ok;
        }
        case potion:case fairyRelease:case fairyRevive:{
            namespace heal=MM3D::BottleHealing;
            PlusMemory m{b.ram};
            heal::Apply(m,r,op-potion,heal::red_hearts,heal::blue_hearts,heal::fairy_hearts);
            return ok;
        }
        case bomberState:case bomberApproach:{
            PlusMemory m{b.ram};
            bool suppress=suppressBomber(m,r[4]);
            if(op==bomberState){
                auto state=m.Read(r[5]+0x8c);
                if(!state)return bad_memory;
                r[0]=MM3D::BomberApproach::State(U(int16_t(*state)),suppress);
            }else{
                if(!suppress)r[1]=15;
                c.continuation=suppress?resetPC:pc+4;
            }
            return ok;
        }
        case cameraPublish:
            return b.camera.publish(b.ram,c,b.presents)?ok:bad_memory;
        case cameraResponse:
            ++b.camera.responses;
            MM3D::CameraResponse::Prepare(r,c.fp);
            return ok;
        case cameraProjection:{
            if(!b.ram.at(r[4],28))return bad_memory;
            c.fp[0]=b.ram.get(r[4]+24);
            b.camera.observe(b.ram,r[4],c.fp[0]);
            return ok;
        }
        case menuPass:
#ifndef __ANDROID__
            b.hud.debugPass=r[1];
#endif
            b.hud.pass(b.ram,b.frame,r[0],r[1]);
            r[4]=r[0];
            return ok;
        case hudBegin:
#ifndef __ANDROID__
            if(getenv("MM_LAYOUT_AUDIT") && b.presents%5==0 && r[4]){
                PlusMemory m{b.ram};
                auto ptr=m.Read(m.Read(r[4]+4).value_or(0)+0x18).value_or(0);
                if(m.Mapped(ptr,48))printf("Tree %u %u %x %.47s\n",b.presents+1,b.hud.debugPass,r[4],m.GetPointer(ptr));
            }
#endif
            b.hud.begin(b.ram,r[4],r[13],b.frame);
            r[2]=b.hud.root(b.ram,r[4],r[13]);
            return ok;
        case hudEnd:
            b.hud.finishRoot(b.ram,r[4],r[13]);
            b.hud.end(b.ram,r[4],r[13]);
            return b.ram.put(r[6],r[0])?ok:bad_memory;
        case messageBegin:
            b.hud.beginMessage(b.ram,r[4]);
            r[0]=r[4]+8;
            return ok;
        case messageEnd:
            b.hud.endMessage(b.ram,r[4]);
            r[13]+=8;
            return ok;
#endif
    case WaitEvents:{
        auto& ram=b.ram;auto& events=b.events;
        if(!ram.at(r[0],4) || !ram.at(r[13],8))return bad_memory;
        std::array<U,256> ids{};
        if(r[2]>ids.size()){r[0]=Events::range;return ok;}
        if(r[2]){
            auto* list=ram.at(r[1],4*r[2]);
            if(!list)return bad_memory;
            std::memcpy(ids.data(),list,4*r[2]);
        }
        auto ns=std::bit_cast<int64_t>(ram.get(r[13])|(Wide(ram.get(r[13]+4))<<32));
        U selected{};
        const U result=events.wait(ids.data(),r[2],r[3]!=0,ns,selected);
        if(!result && !r[3])ram.put(r[0],selected);
        r[0]=result;
        return ok;
    }
        case arenaTrace:{
            auto msg=b.ram.at(r[0],41);
            if(!msg || memcmp(msg,"create: from %p to %p, size of header %d\n",41))return invalid_input;
            printf("arena %x..%x header=%u\n",r[1],r[2],r[3]);
            r[0]=0;return ok;
        }
        case constructors:return timeslice;
        case ClockTicks:{
            ++b.tickReads;
            auto t=b.deterministic?b.nextTick():clockTicks(std::chrono::duration_cast<std::chrono::nanoseconds>(Clock::now()-b.epoch));
            r[0]=U(t);r[1]=U(t>>32);return ok;
        }
        case infraredInit:
#ifdef TERMINA_SESSION
            // The host supplies a connected second stick directly at the HID
            // sample hook. The file controller otherwise enters an infinite
            // physical pairing loop. Return from its complete adapter probe,
            // including the IR worker setup. Never fabricate an IR handle.
            if(r[14]==0x1d9554 && r[1]==0x1000 && b.ram.at(r[13],392)){
                const U sp=r[13];
                // Rev 1 call chain and saved nonvolatile registers. Other
                // accessory callers must still see "no physical infrared".
                if(b.ram.get(sp+20)==0x1d5808 && b.ram.get(sp+236)==0x1d5580 &&
                   b.ram.get(sp+268)==0x1cb520 && b.ram.get(sp+292)==0x1c11dc &&
                   b.ram.get(sp+300)==0x1b425c && b.ram.get(sp+372)==0x192fd4 &&
                   b.ram.get(sp+388)==0x602810 && b.ram.get(0x17a7f4)==0x6b0840){
                    *b.ram.at(0x6b0843,1)=3; // model with integrated secondary input
                    *b.ram.at(0x72a014,1)=1;
                    for(U i=0;i<7;++i)r[4+i]=b.ram.get(sp+344+4*i);
                    r[13]=sp+376;
                    r[14]=c.continuation=0x192fd4;
                    r[0]=0;
                    return ok;
                }
            }
#endif
            if((r[14]!=0x1b4298 && r[14]!=0x1d9554) || r[1]!=0x1000)return invalid_input;
            printf("IR unavailable at %x\n",r[14]);
            r[0]=0xd88007fa;return ok;
        case nameApplet:{
#ifdef TERMINA_SESSION
            std::string answer;
            if(!b.requestName || !b.requestName(b,answer))return host_failure;
            const char* text=answer.c_str();
#else
            const char* text=getenv("MM_TEST_NAME");
#endif
            if(!text || strlen(text)>24 || r[14]!=0x5b9184 ||
               !b.ram.at(r[0],0x150) || r[3]<18 || !b.ram.at(r[2],18))return invalid_input;
            auto* out=b.ram.at(r[2],18);
            memset(out,0,18);
            // The name applet has eight UTF-16 cells and a terminator.
            auto* src=reinterpret_cast<const unsigned char*>(text);
            for(U i=0;*src;++i){
                if(i>=8)return invalid_input;
                unsigned c=*src++;
                if(c>=128){
                    if(c<194 || c>=240)return invalid_input;
                    bool three=c>=224;
                    c&=three?15:31;
                    for(int j=three?2:1;j;--j){
                        if((*src&192)!=128)return invalid_input;
                        c=(c<<6)|(*src++&63);
                    }
                    if((three && c<2048) || (c>=0xd800 && c<=0xdfff))return invalid_input;
                }
                if(c<32 || (c>=127 && c<160))return invalid_input;
                out[2*i]=c&255;out[2*i+1]=c>>8;
            }
            b.ram.put(r[0]+0x13c,*text?2:1);b.ram.put(r[0]+0x148,0);
            r[0]=0;return ok;
        }
#ifdef TERMINA_DIRECT
        case StoreMesh:case SelectMaterial:case DrawObject:case EmitMesh:case DrawUi:
            if(!b.graphics.handle(b,c,op)){
                const auto why=b.graphics.problem;
                auto kind=strstr(why,"texture") || strstr(why,"pattern")?RenderJournal::Texture:
                    strstr(why,"material")?RenderJournal::Material:RenderJournal::Draw;
                b.renderEvent(kind,why,pc,op==DrawUi?r[4]:r[10],b.graphics.instance,op);
#ifdef TERMINA_SESSION
                // These emissions publish their draw only after validation.
                // Binding and material selection failures are stateful.
                if(op==EmitMesh || op==DrawUi){
                    auto& count=op==EmitMesh?b.rejectedMeshes:b.rejectedUi;
                    b.lastDrawPc=pc;
                    if(++count<=4)fprintf(stderr,"Omitted %x: %s\n",pc,b.graphics.problem);
                    return ok;
                }
#endif
                fprintf(stderr,"Direct submit %u at %x: %s, mesh=%x material=%x r1=%x\n",
                        b.presents+1,pc,b.graphics.problem,r[10],b.graphics.instance,r[1]);
                return invalid_input;
            }
            return ok;
#endif
        case phone::observeEntry:
#ifdef TERMINA_DIRECT
            if(int i=mm::rumbleAt(pc);i>=0){
                PlusMemory m{b.ram};
                mm::rumble(unsigned(i),m,r);
#ifndef __ANDROID__
                if(getenv("MM_RUMBLE_TEST") && pc==0x346ae0)
                    printf("File start rumble frame=%u sample=%u\n",b.presents,MM3D::Rumble::Sample());
#endif
                return ok;
            }
#endif
            if(pc==0x159e0c || pc==0x159ee8){
#ifdef TERMINA_NATIVE_SCENE
                b.graphics.sprites.modulate=r[6];
#endif
                return ok;
            }
            if(pc==0x144b70 || pc==0x159adc || pc==0x159c30){
#ifdef TERMINA_NATIVE_SCENE
                auto& sprite=b.graphics.sprites;
                if(pc==0x159adc)sprite.prepare(b.ram,r);
                else if(pc==0x159c30)sprite.current=sprite.pending;
                else if(b.graphics.sidecar.data && !sprite.submit(b.ram,b.frame,r[0])){
#ifdef TERMINA_SESSION
                    b.lastDrawPc=pc;
                    ++b.rejectedSprites;
                    auto t=sprite.current;
                    b.renderEvent(RenderJournal::Particle,"sprite submit",pc,t.source,
                                  U(t.width)|(U(t.height)<<16),int(t.format));
                    return ok;
#else
                    auto t=sprite.current;
                    fprintf(stderr,"Sprite error %u %x %u image=%x %ux%u %x\n",
                        b.presents,r[0],b.ram.get(r[0]+0xc3c),t.source,t.width,t.height,t.format);
                    return invalid_input;
#endif
                }
#endif
                return ok;
            }
            if(pc==0x148e8c){
#ifdef TERMINA_NATIVE_SCENE
#ifndef __ANDROID__
                if(getenv("MM_MEMORY_TEST") && b.presents>=590 && (b.presents%30)==29)
                    fprintf(stderr,"Transfer %u %x %x %x %x %x %x\n",b.presents+1,r[1],r[2],r[3],
                            b.ram.get(r[13]),b.ram.get(r[13]+4),b.ram.get(r[13]+8));
#endif
                if(b.graphics.sidecar.data && b.ram.get(r[13]+4)==0x8058)
                    b.graphics.ui.capture(b.frame,r[1],r[2],r[3]&65535,b.ram.get(r[13])&65535);
#endif
                return ok;
            }
            if(pc==0x140e10 || pc==0x1259b4){
#ifdef TERMINA_NATIVE_SCENE
#ifdef MM_FLYOUT
                port::flyout::Timer measure{port::flyout::work.geometry};
#endif
#ifdef __ANDROID__
                port::diag::Timer traceGeometry{b.flight.geometry};
#endif
                if(!b.graphics.observe(b,c,pc,b.presents+1))return invalid_input;
#endif
                return ok;
            }
            if(pc==0x1fdefc || pc==0x1fdf6c || pc==0x1fdd2c){
                if(getenv("TRACE_CUES"))printf("Cue gate %x id=%x result=%x group=%u flags=%x\n",pc,r[11],r[0],r[1],r[4]);
                return ok;
            }
            if(pc==0x1fdc20 || pc==0x17bfa4){
                printf("Audio trace at %x after %u owner=%x id=%x arg=%x lr=%x\n",pc,b.presents,r[0],r[1],r[2],r[14]);
                return ok;
            }
            if(!b.check.observe(b,c,pc,b.reference)){
                printf("Probe failed at %x, uniform %u row %u count %u node %u indexed %u\n",pc,b.check.uniformCalls,b.check.row,b.check.rows,b.check.nodes,b.check.indexed);
                printf("params %x %x %x %x sp=%x,%x layout %x idx=%x off=%x mode=%x n=%u\n",
                   r[0],r[1],r[2],r[3],b.ram.get(r[13]),b.ram.get(r[13]+4),b.check.ui.obj,
                   b.check.ui.index,b.check.ui.start,b.check.ui.topology,b.check.ui.count);
                return invalid_input;
            }
            return ok;
        case CopyBuffer:return b.copyBuffer(r[0],r[1],r[2])?ok:bad_memory;
#ifdef TERMINA_DIRECT
        case collectHud:case finishMain:case discardEye:{
            const U target=op==collectHud?0x401:op==finishMain?0x400:0x410;
            if(target!=r[1])return invalid_input;
            r[14]=pc+4; // displaced BL
            if(!b.check.observe(b,c,0x115a30,false))return invalid_input;
            return b.closeView(target)?ok:invalid_input;
        }
#endif
        case FinishView:
#if defined(TERMINA_SESSION) && !defined(__ANDROID__)
            if(getenv("MM_DISPLAY_AUDIT") && b.presents<16)fprintf(stderr,"Indirect %u lr=%x target=%x\n",b.presents+1,r[14],r[1]);
#endif
            return b.closeView(r[1])?ok:invalid_input;
        case SetUniforms:
            if(r[1]>=96 || r[2]>96-r[1] || !b.ram.at(r[3],16*r[2]))return invalid_input;
            std::memcpy(b.uniforms+r[1],b.ram.at(r[3],16*r[2]),16*r[2]);return ok;
        case PresentFrame:{
#if defined(TERMINA_SESSION) && !defined(__ANDROID__)
            if(getenv("MM_DISPLAY_AUDIT") && b.presents<5)
                fprintf(stderr,"First display lr=%x views=%x count=%u draw=%zu routed=%u uploads=%u/%u copies=%zu/%u\n",
                    r[14],b.views,b.check.viewCount,b.frame.draws.size(),b.routed,b.check.uniformCalls,
                    b.check.verifiedUploads,b.copies.size(),b.check.transfers);
#endif
            if(r[14]!=0x140b2c)return invalid_input;
            auto& dc=b.check;
            if(b.reference && !dc.checkList(b,b.ram.get(0x7b279c)))return invalid_input;
            if(!b.drainCopies(b.copies.size()))return bad_memory;
            if(!live)for(const auto& cp:b.copies)
                if(memcmp(b.ram.at(cp.source,cp.bytes),b.ram.at(cp.destination,cp.bytes),cp.bytes))return invalid_input;
            b.audio.service();
            if(!b.updateDelay())return host_failure;
            if(dc.pendingUpload || dc.pendingUi || dc.indexCmd || dc.uniformCalls!=dc.verifiedUploads ||
               dc.nodes+dc.dynamic+dc.meshes!=dc.indexed || dc.transfers!=b.copies.size())return invalid_input;
#ifdef TERMINA_NATIVE_SCENE
#ifdef TERMINA_DIRECT
            b.camera.present(b.frame);
            b.frame.ownedForms=port::MmPause::forms(PlusMemory{b.ram});
            auto& files=b.hud.files;
            auto& fx=b.graphics.fileFx;
            // The menu queues a dormant PopupWindow even in browse mode.
            // Check the native open flag, not allocation of the layout.
            const bool modal=files.popup && (b.ram.get(files.popup+0x174)&0xff00);
            fx.pending=b.classic.markers(b.saves,b.frame.dekPage==Frame::Files &&
                files.stone_anchors && !modal && !files.entrance_pending);
#ifndef __ANDROID__
            if(getenv("MM_MARKER_TEST") && b.presents==219)printf(
                "File listing page=%u active=%d anchored=%d popup=%x modal=%d entrance=%d slotmask=%u y=%.2f opacity=%.2f\n",
                U(b.frame.dekPage),files.active,files.stone_anchors,files.popup,modal,files.entrance_pending,
                fx.pending,files.stone_y[0],files.stone_opacity);
#endif
            if(fx.pending){
                const auto pose=files.Mapping(MM3D::NativeFileSelect::Files);
                for(unsigned i=0;i<3;++i){
                    fx.badges[i]={pose.tx+pose.xx*154-files.name_exit[i]+
                                    (files.entrance_active?files.stone_slide[i]:0),
                                  pose.ty+pose.yy*(files.stone_y[i]+15+files.frame_spacing*i),
                                  pose.xx,files.stone_opacity};
                }
            }
#endif
#ifdef MM_FLYOUT
            port::flyout::present(b,b.presents+1);
#endif
            if(!b.graphics.present(b,b.presents+1,live))return invalid_input;
#endif
#ifdef TERMINA_DIRECT
            { PlusMemory m{b.ram};b.rewind.observe(m);b.arrival.observe(m); }
            if(!b.classic.arrival.empty()){
                PlusMemory m{b.ram};
                if(b.classic.enterPlay(m,b.saves))b.arrival.arm(m);
            }
#endif
            ++b.presents;
#ifdef TERMINA_NATIVE_SCENE
#if defined(TERMINA_BOOT) && !defined(__ANDROID__)
            // Offline Twinmold fixture. Switch only the known file-zero entrance,
            // leaving mask ownership, transformation and the boss intro to MM.
            if(b.presents==573 && std::getenv("MM_TEST_TWINMOLD")){
                if(!std::getenv("MM_TEST_CLOCK") || b.ram.get(0x7786f0)!=0xd8b0)return invalid_input;
                b.ram.put(0x7786f0,0x6600);
            }
#endif
            if(!live && !b.step.run(b))return host_failure;
#endif
            if(live){
                b.views=0;b.copies.clear();b.copied=0;
                b.check=DisplayCheck{};
                return timeslice;
            }
            auto key=b.buttons.find(b.presents);
            auto axis=b.stick.find(b.presents);
            auto touch=b.touches.find(b.presents);
            if(key!=b.buttons.end() || axis!=b.stick.end() || touch!=b.touches.end()){
                if(key!=b.buttons.end()){
                    b.padMask=key->second;
                    printf("Button %u mask=%x\n",b.presents,key->second);
                }
                if(axis!=b.stick.end()){
                    b.axis=axis->second;
                    printf("Stick %u %g %g\n",b.presents,b.axis.x,b.axis.y);
                }
                if(touch!=b.touches.end()){
                    b.touchSample=touch->second;
                    printf("Touch %u sample=%x\n",b.presents,touch->second);
                }
                b.controls.publish(port::padSample(b.padMask,b.axis.x,b.axis.y),b.touchSample);
            }
            if(b.presents==1 && (dc.viewCount!=3 || dc.orderedViews!=0x10010 || dc.transfers!=1 ||
               dc.nodes!=53 || dc.uniformCalls!=215 || b.views!=7 ||
               (b.reference && (dc.records!=24 || dc.clears!=3 || dc.arrays!=2))))return invalid_input;
            b.totalNodes+=dc.nodes;b.totalImmediate+=dc.dynamic;
            b.totalU8+=dc.meshes-dc.shorts;b.totalU16+=dc.shorts;
            b.totalUniforms+=dc.verifiedUploads;b.totalViews+=dc.viewCount;b.totalCopies+=dc.transfers;
            printf("Submission %u pre-presentation, views=%x transfers=%u layouts=%u immediate=%u meshes=%u/%u indexed=%u uniforms=%u/%u asm=%llu referenceRecords=%u clears=%u directArrays=%u digest=%llx\n",
                b.presents,dc.orderedViews,dc.transfers,dc.nodes,dc.dynamic,dc.meshes-dc.shorts,dc.shorts,dc.indexed,dc.verifiedUploads,dc.uniformCalls,
                (unsigned long long)c.uniform_copies,dc.records,dc.clears,dc.arrays,(unsigned long long)dc.digest);
            if(getenv("ADVANCE") && b.presents<U(atoi(getenv("ADVANCE")))){

                b.views=0;b.copies.clear();b.copied=0;
                b.check=DisplayCheck{};
                // The active instruction counter lives in x25. Yield to the
                // harness at the validated display return, as for constructors.
                if(b.presents%180==0)return timeslice;
                return ok;
            }
            return timeslice;
        }
        case immediatePlane:
            // Preserve the index offset store. The original submission
            // walk still independently validates topology and index count.
            if(!b.ram.put(r[13],r[7]))return bad_memory;
#ifdef TERMINA_NATIVE_SCENE
            if(b.graphics.sidecar.data)b.graphics.post.submit(b.ram,b.frame,r[4]);
#endif
            return ok;
        case startArchiveSound:{
#ifdef MM_FLYOUT
            port::flyout::Timer profile{port::flyout::work.request};
            port::flyout::work.record(r[2]);
#endif
#ifdef __ANDROID__
            port::diag::Timer traceRequest{b.flight.request};
            b.flight.requested(b.submitted,r[2],b.fairyStarts.index(r[2])>=0);
#endif
            return b.sound.start(b,c,b.presents)?ok:host_failure;
        }
        case prepareStream:case streamPrepared:case playPreparedStream:
            if(r[0]!=JokerAudio::streamPlayer)return invalid_input;
            if(op==prepareStream)r[0]=b.sound.preload(b,r[1]);
            else if(op==streamPrepared)r[0]=b.sound.prepared(b);
            else r[0]=b.sound.playPreload(b,b.presents);
            return ok;
        case currentStream:return b.sound.current(b,c)?ok:invalid_input;
        case stopStream:return b.sound.stop(b,c,b.presents)?ok:invalid_input;
        case StartSound:case RefreshSound:case FindSoundSource:{
            if(c.svc!=op)return invalid_input;
            if(op==FindSoundSource){
                if(r[0]!=0x7cbe1c)return invalid_input;
                r[0]=r[1];r[1]=r[2];
            }
#ifdef MM_FLYOUT
            port::flyout::Timer profile{port::flyout::work.request};
            if(op!=FindSoundSource)port::flyout::work.record(r[1]);
            if(op!=FindSoundSource && r[1]>=0x01000000u){
                const U slot=(r[0]-0x7cc108u)/0xfc;
                printf("Source frame=%u tick=%u cue=%u slot=%u held=%d src=%x policy=%x handle=%x row=%u weight=%u lr=%x\n",
                    b.presents,b.submitted,r[1]&0xffffff,slot,op==RefreshSound,
                    b.ram.get(r[0]+0xc4),b.ram.get(r[0]+0xe0),b.ram.get(r[0]+0xc0),
                    b.ram.get(0x7cbe1c+0xb0+slot*24),b.ram.get(0x7cbe1c+0xb8+slot*24),r[14]);
            }
#endif
#ifdef __ANDROID__
            port::diag::Timer traceRequest{b.flight.request};
#endif
            return b.soundRequest(c)?ok:host_failure;
        }
        case UpdateSound:{
            if(r[0]!=JokerAudio::player || r[14]!=0x105118)return invalid_input;
            // 109f24 checks the engine archive before any DSP work.
            if(!b.sound.infoBuffer)return b.ram.get(JokerAudio::engine+4)?invalid_input:ok;
            b.audio.mixer.setGameLevel(std::bit_cast<float>(b.ram.get(JokerAudio::player+0x6d8)));
#ifdef MM_FLYOUT
            port::flyout::Timer profile{port::flyout::work.sound};
#endif
#ifdef __ANDROID__
            port::diag::Timer traceSound{b.flight.sound};
#endif
            ++b.submitted;
            if(!b.sound.updateStreams(b,&c,b.requests.executable) ||
               !b.sound.tickInstrument(b,c,*b.requests.executable,b.presents,b.traceMix) ||
               !b.updateSources() || b.missingCues)return host_failure;
#ifndef __ANDROID__
            // Exercise the host mixer at 48 kHz without Android's audio callback.
            std::array<float,3200> samples{};
#ifdef TERMINA_BOOT
            auto& meter=b.audio.mixer;
            meter.measuredEnergy=0;
            meter.measuredOwner=b.traceMix?(b.instrument.held?JokerAudio::instrument:b.sound.replyOwner):0;
#endif
#ifdef MM_FLYOUT
            {port::flyout::Timer measure{port::flyout::work.mix};
#endif
            b.audio.mixer.render(samples.data(),1600);
#ifdef MM_FLYOUT
            }
#endif
#ifdef TERMINA_BOOT
            if(meter.measuredOwner && (b.instrument.held || meter.measuredEnergy>0))
                printf("Instrument PCM frame=%u live=%u rms=%g\n",b.presents,b.instrument.held,
                       std::sqrt(meter.measuredEnergy/samples.size()));
#endif
            for(float v:samples){
                if(!std::isfinite(v))return host_failure;
                b.peak=std::max(b.peak,std::abs(v));
            }
            if(b.traceMix){
                for(U k=0;k<samples.size();++k)b.energy[k&1]+=double(samples[k])*samples[k];
                b.samplesMeasured+=samples.size()/2;
                if(b.samplesMeasured==port::Mixer::rate){
                    printf("PCM through %u rms=%g,%g\n",b.presents,
                        std::sqrt(b.energy[0]/b.samplesMeasured),std::sqrt(b.energy[1]/b.samplesMeasured));
                    b.samplesMeasured=0;b.energy[0]=b.energy[1]=0;
                }
            }
#endif
            b.collectIdleCues();
            return b.updateDelay()?ok:host_failure;
        }
        case StopSoundId:{
            if(r[0]!=0x7cbe1c || r[1]>>24!=1 || (r[1]&0xffffff)>=b.cueCount())return invalid_input;
            if(r[1]==JokerAudio::noteCue && !JokerAudio::releaseNote(b))return host_failure;
            // The MM wrapper takes the player and ID. Its iterator stops
            // every matching sound, leaving other owners on the bus alone.
            if(!b.ram.put(0x6a0de8,r[1]))return bad_memory;
            const U prior=b.sourceReleases;
            r[0]=r[1];
            if(!b.soundRequest(c))return host_failure;
            if(b.sourceReleases!=prior)*b.ram.at(0x6a0de4,1)=1;
            r[0]=0;return ok;
        }
        case RemoveEffect:
            if(r[0]>1)return invalid_input;
            b.effects[r[0]].settings=0;
            if(!b.updateDelay())return host_failure;
            r[0]=1;return ok;
        case InstallEffect:
            if(r[0]!=1 || !b.ram.at(r[1],16) || b.ram.get(r[1])!=0x63b050)return invalid_input;
            b.effects[1].settings=r[1];
            if(!b.updateDelay())return host_failure;
            printf("Mixer delay %u ms on bus %u\n",b.delayState[0],r[0]);
            r[0]=1;return ok;
        case EffectCallback:
            if(r[0]>1 || !b.ram.put(0x7c1718+4*r[0],r[1]) ||
               !b.ram.put(0x7c1720+4*r[0],r[2]))return invalid_input;
            b.effects[r[0]].notify=r[1];b.effects[r[0]].arg=r[2];
            r[0]=0;return ok;
        case loadSoundGroup:return b.sound.select(b,r[0],r[1],r[2])?ok:invalid_input;
        case OpenSoundArchive:
            if(!b.sound.open(b,c))return host_failure;
            return b.sound.attachInfo(b,c,*b.requests.executable)?ok:host_failure;
        case QueueAsset:return b.mounted && b.requests.submit(c,b.ram,b.saves)?ok:host_failure;
        case CommitSaves:case releaseSaves:
            if(!b.savesMounted || !b.ram.at(r[0],6) || std::memcmp(b.ram.at(r[0],6),"data:",6) || !b.flushSaves())return invalid_input;
            if(op==releaseSaves){b.savesMounted=false;++b.saveCloses;}
            else{
                ++b.saveCommits;
#ifdef TERMINA_DIRECT
                b.classic.listed=false;
#endif
            }
            r[0]=0;return ok;
        case MountSaves:
            if(!b.ready || !b.ram.at(r[0],6) || std::memcmp(b.ram.at(r[0],6),"data:",6) ||
               (!b.saves.available() && (live || !b.saves.openDirectory("test-saves",true))))return invalid_input;
            b.savesMounted=true;++b.saveMounts;
            r[0]=0;return ok;
        case Mount:{
            if(!b.started || b.mount || r[14]!=0x103f18 || r[0]!=0x6f8180 || r[1]!=0x72f7f0 ||
               !b.ram.at(r[0],0x22091) || (live?!b.pack.count():!b.pack.open("pack")))return host_failure;
            Wide size{};auto data=b.pack.find("shaders/GzwShader.shbin",size);
            if(!data || size!=4576 || memcmp(data,"DVLB",4))return invalid_input;
            if(!live)b.assets=b.pack.view();
            MM3D::LocalDialogue::mount(b.pack.view());
            b.mounted=true;b.mount=r[0];b.ram.put(b.mount,r[1]);*b.ram.at(b.mount+0x22090,1)=1;
#ifdef TERMINA_NATIVE_SCENE
            if(!live && !b.graphics.open(b))return invalid_input;
#endif
            printf("Mounted %u assets, DVLB probe %llu bytes\n",b.pack.count(),(unsigned long long)size);
            r[0]=1;return ok;
        }
        case StreamResize:case StreamWrite:return b.streamRequest(c)?ok:host_failure;
        case FileOpen:case FileLength:case FileRead:case FileClose:{
            U output=r[0];
            auto* file=op==FileRead?b.lookupFile(r[1]):nullptr;
            const Wide offset=r[2]|(Wide(r[3])<<32);
            U dest=file?b.ram.get(r[13]):0;
            if(!b.mounted || c.svc!=op || !b.deviceRequest(c,0x7b2d30,28))return host_failure;
            if(!live && op==FileRead){
                U count=b.ram.get(output);
                if(!file || (count && (!file->data || offset>=file->length ||
                    count>file->length-offset || !b.ram.at(dest,count) ||
                    std::memcmp(b.ram.at(dest,count),file->data+offset,count))))return invalid_input;
                b.delivered+=count;b.dataChecked+=count;
                printf("Read %s %u bytes\n",b.assetName.c_str(),count);
            }
            return ok;
        }
        case AppReady:
            if(!b.active || !b.mounted || !b.inputReady || r[14]!=0x11e97c || !*b.ram.at(0x6a3e14,1))return invalid_input;
            b.ready=true;r[0]=0;return ok;
        case AppStart:
            if(r[0] || b.ctors!=144 || r[14]!=0x104334)return invalid_input;
            break;
        case Activate:
            if(r[14]!=0x1157b8)return invalid_input;
            break;
        case ReadPad:case ReadTouch:{
            auto* destination=b.ram.at(r[1],op==ReadPad?16:8);
            if(!b.inputReady || !destination || !r[2] || !b.ram.at(r[3],4))return invalid_input;
            if(op==ReadPad){
                auto sample=b.controls.readPad();
#ifdef TERMINA_SESSION
                PlusMemory memory{b.ram};
                if(MM3D::ClassicSaving::ResumeNoticeArmed())sample={};
                b.hud.notebookInput(memory,sample[1]);
                b.pause.filter(memory,sample,b.presents);
                b.dek.aim.shoulder(memory,sample,b.pause.gameplay && !b.pause.pending(),b.pause.shortcut);
#endif
                std::memcpy(destination,sample.data(),16);
            }else{
                U sample=b.controls.readTouch();
#ifdef TERMINA_SESSION
                sample=MM3D::ClassicSaving::ResumeNoticeArmed()?0:b.pause.touch(PlusMemory{b.ram},sample,b.presents);
#endif
                b.ram.put(r[1],sample&0x7fffffff);b.ram.put(r[1]+4,sample>>31);
            }
            b.ram.put(r[3],1);r[0]=0;return ok;
        }
        case WaitDisplay:{
            if(b.display!=Display::Owned || !b.paceDisplay(r[0]))return host_failure;
            constexpr U registered[]{0x129f3c,0x129f80};
            for(U screen=0;screen<2;screen++){
                if(b.displayCallbacks[screen+2]!=registered[screen])return invalid_input;
                // Run MM's statically compiled wrapper, including its own
                // optional user callback and signed VBlank counter update.
                auto child=c;
                child.r[14]=0xfffffff0;
                auto status=b.requests.executable->run(&child,registered[screen]);
                if(status!=bad_target || child.missing_target!=0xfffffff0 || child.r[13]!=r[13]){
                    printf("Display callback %u failed at %x status=%u svc=%x target=%x\n",
                           screen,child.fault_pc,status,child.svc,child.missing_target);
                    return host_failure;
                }
                c.remaining=child.remaining;
            }
            r[0]=0;return ok;
        }
        case OpenDisplay:
            if(!b.active || r[14]!=0x11b3c4)return invalid_input;
            break;
        case RegisterDisplay:
            if(b.display!=Display::Owned)return invalid_input;
            break;
        case Sleep:case Priority:case OpenInput:case EnableAcceleration:case ReadAcceleration:case EnableMotion:case ResetOrientation:case ReadMotionHistory:case ReadOrientation:case BeginSettings:case EndSettings:case Region:case ReadSettings:case PublishBuffer:case SetSurface:break;
        case InitEvents:
            if(!b.ram.put(0x6b08a4,Events::arbiter))return bad_memory;
            r[0]=0;return ok;
        case CreateEvent:case ThreadIdentity:case ProcessIdentity:{
            if(!b.ram.at(r[0],4))return bad_memory;
            U result{};
            if(op==CreateEvent)result=b.events.create(r[1],id);
            if(op==ThreadIdentity)result=b.events.duplicateThread(r[1],id);
            if(op==ProcessIdentity){
                if(r[1]!=0xffff8001u)result=Events::invalid;
                else id=getpid();
            }
            if(!result)b.ram.put(r[0],id);
            r[0]=result;return ok;
        }
        default:return host_failure;
        }
        return b.deviceRequest(c,0x7b2d30,28)?ok:host_failure;
    }
};
#ifdef TERMINA_SESSION
#include "mm_session.inc"
#else
#include "source_probe.hpp"
#include "check_streams.hpp"
#include "check_transition.hpp"
#include "check_dawn.hpp"
int main(){
    setvbuf(stdout,nullptr,_IOLBF,0);
    if(auto* path=getenv("VERIFY_SAVES"))return port::verifySaves(path);
    if(auto* archive=getenv("VERIFY_AUDIO"))return verifyAudio(archive);
    {
        Context c{};alignas(8) U words[]={5,7};
        c.ram=reinterpret_cast<unsigned char*>(words);c.size=8;
        auto load=[&]{return phone::phone_helper(&c,phone::swap_ex,0x1bc0f9f,0);};
        auto store=[&]{return phone::phone_helper(&c,phone::swap_ex,0x1acef90,0);};
        assert(load()==ok && c.r[0]==5 && c.r[1]==7);
        c.r[0]=8;c.r[1]=9;
        assert(store()==ok && !c.r[14] && words[0]==8 && words[1]==9);
        assert(store()==ok && c.r[14]==1);
        assert(load()==ok);words[1]=10;
        assert(store()==ok && c.r[14]==1 && words[1]==10);
        c.r[12]=4;assert(load()==bad_memory);
    }
    for(int x=-128;x<128;++x)for(int y=-128;y<128;++y){
        Context c{};c.r[2]=U(uint8_t(x))*0x01010101u;c.r[3]=U(uint8_t(y))*0x01010101u;
        c.extra_flags=0x8000000;c.flags=0xf0000000;
        assert(phone::phone_helper(&c,phone::dsp,0x6222ff3,0)==ok);
        int diff=x-y;assert(c.r[2]==U(uint8_t(diff>127?127:diff< -128?-128:diff))*0x01010101u);
        assert(c.extra_flags==0x8000000 && c.flags==0xf0000000);
    }
    auto t=readFile("entries.bin"),code=readFile("arm64.bin"),data=readFile("initial.bin");
    phone::Executable game(t,code);
    {
        auto probePtr=std::make_unique<Boot>();auto& probe=*probePtr;
        Context x{};
        assert(probe.ram.attach(x));
        x.opaque=&probe;x.native_call=Boot::handle;x.scheduled=true;x.remaining=100000;
        constexpr U dst=0x700000;
        auto run=[&](U entry,U a,U b,U count=0,U d=0){
            x.r[0]=a;x.r[1]=b;x.r[2]=count;x.r[3]=d;
            x.r[13]=port::Memory::stackTop-16;
            x.r[14]=0x100010;
            assert(game.run(&x,entry)==timeslice && x.fault_pc==0x100010 && x.svc==port::constructors);
            return x.r[0];
        };
        assert(!run(0x1081d4,0,0) && probe.ram.get(0x6b08a4)==port::Events::arbiter);
        assert(!run(0x1bed60,dst,0));
        U handle=probe.ram.get(dst);
        assert(!probe.events.set(handle,true));
        assert(!run(0x182534,dst+4,dst,1) && probe.ram.get(dst+4)==0);
        assert(run(0x182534,dst+4,dst,1)==port::Events::timeout);
        assert(!run(0x11d8a4,dst,0xffff8000u) && probe.ram.get(dst)!=handle);
        assert(!run(0x12a17c,dst,0xffff8001u) && probe.ram.get(dst)==U(getpid()));
        assert(run(0x12a17c,dst,0)==port::Events::invalid);
        puts("Five ARM64 import checks passed");
        auto enabled=[](const char* k){return std::getenv(k)!=nullptr;};
        if(!enabled("TRACE_APT") && !enabled("TRACE_FS")){
            assert(!run(0x108328,0x7b2d30,0));
            U ready=probe.ram.get(0x7b2d30+28);
            U selected{};
            assert(ready && !probe.events.wait(&ready,1,false,0,selected));
            auto report=port::padSample(0x803,0,0);
            probe.controls.publish(report,port::touchSample(173,90,true));
            assert(!run(0x1c1cb4,0,dst,1,dst+16));
            assert(probe.ram.get(dst+16)==1 && probe.ram.get(dst)==0x803 && probe.ram.get(dst+4)==0x803);
            assert(!run(0x130568,0,dst,1,dst+16));
            assert(probe.ram.get(dst)==(173|(90<<16)) && probe.ram.get(dst+4)==1);
            probe.controls.publish(0,0);
            assert(!run(0x1c1cb4,0,dst,1,dst+16));
            assert(!probe.ram.get(dst) && probe.ram.get(dst+8)==0x803);
            assert(!run(0x130568,0,dst,1,dst+16) && !probe.ram.get(dst+4));
            assert(!run(0x114af0,0,0));
            assert(probe.motion.rotate(0,0,0,1,100));
            assert(probe.motion.rotate(0,0,.5f,.8660254f,20000000));
            assert(run(0x1144ec,0,dst)==1);
            assert(!run(0x121f88,0,dst+128,dst+60,2));
            assert(probe.ram.get(dst+60)==2 && !memcmp(probe.ram.at(dst,60),probe.ram.at(dst+128,60),60));
            assert(!run(0x114760,0,0) && !run(0x1144ec,0,dst));
            assert(!run(0x122a84,0,0));
            probe.motion.accelerate(1,-2,3);
            probe.ram.put(port::Memory::stackTop-16,dst+512);
            probe.ram.put(port::Memory::stackTop-12,dst+520);
            assert(!run(0x130850,0,dst,1,dst+16) && probe.ram.get(dst+16)==1);
            assert(!run(0x130850,0,dst,1,dst+16) && !probe.ram.get(dst+16));
            assert(!run(0x1219dc,0,0) && probe.settingsReaders==1);
            assert(!run(0x1622b0,dst,0) && *probe.ram.at(dst,1)==1);
            assert(!run(0x12dc84,dst,32,0x50005) && probe.ram.get(dst)==std::bit_cast<U>(62.f));
            assert(!run(0x12dc84,dst,1,0xa0002) && *probe.ram.at(dst,1)==probe.language);
            assert(!run(0x12dc84,dst,1,0x70001) && *probe.ram.at(dst,1)==1);
            assert(!run(0x121ab0,0,0) && !probe.settingsReaders);
            puts("ARM64 input, motion and settings checks passed");
        }
        for(const auto& [addr,count]:probe.imports)printf("PROBE %x %u\n",addr,count);
    }
    auto bootPtr=std::make_unique<Boot>();auto& boot=*bootPtr;auto& ram=boot.ram;Context c{};c.opaque=&boot;c.native_call=Boot::handle;
    std::ifstream targets("thumb.txt");
#endif
    boot.requests.executable=&game;
    boot.jokerSound=true;
    if(!ram.attach(c)||data.size()*4>c.size)return 1;
    memcpy(c.ram,data.data(),data.size()*4);
#ifdef TERMINA_DIRECT
#ifdef TERMINA_SESSION
    port::PlusMemory retail{ram};
    if(!port::aimSitesMatch(retail) || !port::dekRetailSites(retail) || !port::priceSitesMatch(retail) || !mm::rumbleSitesMatch(retail))return 3;
    if(!MM3D::MenuPageSwitch::CodeMatches(retail))return 3;
    boot.dek.price=MM3D::Prices::multiplier.load();
    boot.arrival.reset();
    if(!boot.camera.configure(ram,65) || !boot.hud.configure(ram,port::DialogueOptions::clockSize.load(),port::defaultDialoguePercent))return 3;
#else
    if(auto* value=getenv("MM_FOV")){
        char* end=nullptr;
        long degrees=strtol(value,&end,10);
        if(*end || degrees<port::MmCamera::native || degrees>port::MmCamera::maximum ||
           !boot.camera.configure(ram,unsigned(degrees)))return 3;
    }
    if(auto* values=getenv("MM_HUD")){
        unsigned clock,dialogue;
        char extra;
        if(sscanf(values,"%u %u %c",&clock,&dialogue,&extra)!=2 ||
           !boot.hud.configure(ram,clock,dialogue))return 3;
    }
#endif
#endif
    c.uniform_rows=boot.uniforms;
    c.scheduled=true;
#ifdef TERMINA_SESSION
    c.remaining=300000000;
#else
    if(!boot.loadStick(getenv("MM_TEST_STICK")))return 3;
    if(!boot.loadButtons(getenv("MM_TEST_PAD"),boot.buttons) || !boot.loadButtons(getenv("MM_TEST_TOUCH"),boot.touches))return 3;
    c.remaining=getenv("ADVANCE")?300000000:30000000;
#endif
    ram.put(0x1ff80040,port::Memory::heapLimit);
#ifdef TERMINA_SESSION
    // MM3D reads the system page directly at 0x1626e4. Seed both
    // 32-byte records against the same tick origin as service 0x28.
    // An empty page dates every new save to 1900 and selects an empty file.
    {
        auto now=std::chrono::system_clock::now();
        auto seconds=std::chrono::system_clock::to_time_t(now);
        std::tm local{};
        if(!localtime_r(&seconds,&local))return 1;
        int64_t ms=std::chrono::duration_cast<std::chrono::milliseconds>(
            now.time_since_epoch()).count()+(2208988800ll+local.tm_gmtoff)*1000;
        Wide time=port::Platform::calendarTime(ms);
        Wide ticks=port::Platform::clockTicks(std::chrono::duration_cast<std::chrono::nanoseconds>(
            port::Platform::Clock::now()-boot.epoch));
        for(U base:{0x1ff81020u,0x1ff81040u}){
            ram.put(base,U(time));ram.put(base+4,U(time>>32));
            ram.put(base+8,U(ticks));ram.put(base+12,U(ticks>>32));
            ram.put(base+16,268111856);
        }
    }
#endif
    U used=data.size()*4,normal=0,linear=0;
    bool powerOpen=false;
    constexpr U powerHandle=0x03000003;
    bool resource=false;
    StartupThreads tasks;
    U notification{};
    bool connected=false,registered=false; auto& events=boot.events; U pc=phone::base;Status status{};
    static_assert(offsetof(Context,thumb_pages)==360);
    std::array<const U*,4096> pages{};
    std::map<U,std::array<U,2048>> slots;
    // Original text ends at the first synthetic thunk (US executable).
    constexpr U originalWords=(0x61cfb4-phone::base)/4;
    if(data.size()<originalWords || t.size()<=originalWords)return 3;
    game.enableEmergency(boot.emergency,{data.data(),originalWords});
    for(U a,b;targets>>a>>b;){
        if(!(a&1) || a>=0x1000000 || (b&3) || b<0x61cfb4 || (b-phone::base)/4>=t.size())return 3;
        auto& page=slots[a>>12];
        auto& entry=page[(a>>1)&2047];
        if(entry)return 3;
        const U offset=t[(b-phone::base)/4];
        if(offset==~0u)continue;
        entry=offset+1;pages[a>>12]=page.data();
#ifndef _WIN32
        game.indexThumb(a,b);
#endif
    }
    if(!targets.eof() || slots.empty())return 3;
    c.thumb_pages=pages.data();
    if(!boot.live && getenv("MM_CHECK_FORMAT")){
        // The Clock Town transition calls this ARM literal veneer for %s.
        // Exercise the real Thumb formatter and its bounded string writer.
        constexpr U st=0xffffcb8, args=0x700000, source=args+32, out=args+160;
        const char msg[]="clock";
        ram.put(st+4,0x100a3d);
        ram.put(st+8,args+8);
        ram.put(args+8,out);
        ram.put(args+12,out+64);
        ram.put(args,source);
        memcpy(ram.at(source,sizeof(msg)),msg,sizeof(msg));
        c.r[0]=st;c.r[1]=0x73;c.r[2]=args;c.r[13]=0xffffc98;c.r[14]=0x100010;
        auto result=game.run(&c,0x38e958);
        printf("format status=%u pc=%x target=%x lr=%x sp=%x r0=%x count=%u written=%u %.*s\n",result,c.fault_pc,c.missing_target,c.r[14],c.r[13],c.r[0],ram.get(st+32),ram.get(args+8)-out,12,ram.at(out,12));
        for(U at=0x38e940;at<=0x38e970;at+=8){
            U dest=ram.get(at+4);
            if(ram.get(at)!=0xe51ff004 || !(dest&1) || dest>=0x1000000 ||
               !pages[dest>>12] || !pages[dest>>12][(dest>>1)&2047])return 1;
        }
        return result==timeslice && c.fault_pc==0x100010 && c.r[13]==0xffffc98 && c.r[0]==1 &&
               ram.get(st+32)==5 && ram.get(args+8)==out+5 && !memcmp(ram.at(out,5),msg,5)?0:1;
    }
    bool active=false;
    U savedLR=0;
    auto start=std::chrono::steady_clock::now();
    for(unsigned n=0;n<1000;n++){
        if(boot.live && (boot.cancelled || (boot.pump && !boot.pump(boot))))return 0;
        status=game.run(&c,pc);
#ifdef TERMINA_SESSION
        if(boot.titleRequested && status==timeslice)return 0;
#endif
        if(status==timeslice && c.svc==port::PresentFrame && c.fault_pc==0x15bab8 &&
           c.r[14]==0x140b2c && c.remaining && c.remaining<=300000000 &&
           (boot.live || (getenv("ADVANCE") && boot.presents<U(atoi(getenv("ADVANCE"))) && boot.presents%180==0))){
            // Bound startup and service stalls, but allow unlimited presentations.
            if(boot.live)n=0;
            c.remaining=300000000;
            pc=c.r[14];
            continue;
        }
        if(status==timeslice && c.svc==port::constructors && c.fault_pc==0x100010){
            if(!active){
                active=true;savedLR=c.r[14];c.r[13]-=16;
                for(U i=0;i<3;i++)ram.put(c.r[13]+4*i,c.r[4+i]);
                ram.put(c.r[13]+12,0x100014);
            }
            if(boot.ctors==144){
                for(U i=0;i<3;i++)c.r[4+i]=ram.get(c.r[13]+4*i);
                c.r[13]+=16;c.r[14]=savedLR;active=false;pc=0x100014;continue;
            }
            U ptr=0x64aae8+boot.ctors*4;
            pc=ptr+ram.get(ptr);
            c.r[4]=ptr;c.r[5]=0x64ad28;c.r[0]=pc;c.r[14]=0x100010;
            if(pc==0x103271)pc=0x61cff8;else if(pc==0x1032ad || pc==0x103261){
                U dest=ram.get(pc+11);
                if(!ram.put(dest,0)||!ram.put(dest+4,0))return 3;
                pc=0x100010;
            }else if(pc&3){printf("Thumb initializer %x\n",pc);break;}
            ++boot.ctors;continue;
        }
        if(status!=kernel_call)break;
        pc=c.fault_pc+4;auto& r=c.r;
        switch(c.svc){
        case 8:if(tasks.launch(c,pc,ram,events))continue;break;
        case 0x24:if(tasks.wait(c,pc,events))continue;break;
        case 0x28:{
            Wide ns=std::chrono::duration_cast<std::chrono::nanoseconds>(std::chrono::steady_clock::now()-(boot.live?boot.epoch:start)).count();
            Wide ticks=boot.deterministic?boot.nextTick():ns/1000000000*268111856+ns%1000000000*268111856/1000000000;
            r[0]=U(ticks);r[1]=U(ticks>>32);continue;
        }
        case 2:
            if(r[2]<0xe000000 || r[2]>=port::Memory::stackTop)break;
            r[0]=0;r[1]=0xe000000;r[2]=0x2000000;r[3]=3;r[4]=11;r[5]=0;continue;
        case 0x37:
            if(r[1]!=0x02000000)break;
            r[0]=0;r[1]=1;continue;
        case 0x38:
            if(resource || r[1]!=0xffff8001u)break;
            resource=true;r[1]=0x03000002;r[0]=0;continue;
        case 0x3a:
            if(!resource || r[1]!=0x03000002 || r[3]!=1 || !ram.at(r[2],4) ||
                ram.get(r[2])!=1 || !ram.at(r[0],8))break;
            ram.put(r[0],used);ram.put(r[0]+4,0);r[0]=0;continue;
        case 1:
            if(r[0]==0x10003 && !linear && !r[1] && !r[2] && r[4]==3 && r[3] && !(r[3]&4095) &&
               r[3]<=port::Memory::heapLimit-used && ram.resize(true,r[3])){
                used+=r[3];linear=r[3];r[1]=port::Memory::heapStart[1];r[0]=0;continue;
            }
            if(r[0]!=3 || r[1]!=port::Memory::heapStart[0]+normal || r[2] ||
               !r[3] || (r[3]&4095) || r[4]!=3 || r[3]>port::Memory::heapLimit-used ||
               !ram.resize(false,normal+r[3]))break;
            used+=r[3];normal+=r[3];r[0]=0;continue;
        case 0x2d:{
            auto name=ram.at(r[1],5);
            if(connected || !name || memcmp(name,"srv:",5))break;
            connected=true;r[1]=0x03000001;r[0]=0;continue;
        }
        case 0x32:{
            auto p=c.tls+0x80;
            // Offline host power service. Match the full service name and
            // accept only no-argument status queries with known result types.
            if(connected && registered && r[0]==0x03000001 && ram.get(p)==0x50100 &&
               ram.get(p+12)==5 && ram.get(p+4)==0x3a6d7470 && (ram.get(p+8)&255)=='u'){
                if(powerOpen)break;
                powerOpen=true;
                ram.put(p,0x50042);ram.put(p+4,0);ram.put(p+8,0);ram.put(p+12,powerHandle);
                r[0]=0;continue;
            }
            if(powerOpen && r[0]==powerHandle){
                U command=ram.get(p),value=0;
                printf("PTM query %x at %u\n",command,boot.presents);
                if(command==0xb00c2){
                    // GetStepHistory writes one u16 per hour. The host
                    // has no pedometer. Keep the caller's map descriptor.
                    U count=ram.get(p+4),desc=ram.get(p+16),dest=ram.get(p+20);
                    if(!count || count>0x7ffffff || desc!=((count<<5)|12u))break;
                    auto* data=ram.at(dest,2*count);
                    if(!data)break;
                    memset(data,0,2*count);
                    ram.put(p,0xb0042);ram.put(p+4,0);
                    ram.put(p+8,desc);ram.put(p+12,dest);r[0]=0;continue;
                }
                if(command==0x10000 || command==0x20000)value=1;
                else if(command==0x30000)value=5;
                else if(command!=0x40000 && command!=0x50000 && command!=0xc0000)break;
                ram.put(p,command|0x80);ram.put(p+4,0);ram.put(p+8,value);
                r[0]=0;continue;
            }
            if(connected && registered && !notification && r[0]==0x03000001 && ram.get(p)==0x20000){
                if(events.create(0,notification))return 4;
                ram.put(p,0x20042);ram.put(p+4,0);ram.put(p+8,0x10);ram.put(p+12,notification);
                r[0]=0;continue;
            }
            if(!connected || registered || r[0]!=0x03000001 || ram.get(p)!=0x10002 || ram.get(p+4)!=0x20)break;
            registered=true;ram.put(p,0x10040);ram.put(p+4,0);r[0]=0;continue;
        }
        case 0x22:if(tasks.arbiter(c,pc,ram,events))continue;break;
        case 0x21:r[1]=port::Events::arbiter;r[0]=0;continue;
        case 0x17:r[0]=events.create(r[1],r[1]);continue;
        case 0x18:case 0x19:{
            U key=r[0];r[0]=events.set(key,c.svc==0x18);
            if(!r[0] && c.svc==0x18)tasks.signal(key,events);
            continue;
        }
        case 0x23:if(powerOpen && r[0]==powerHandle){powerOpen=false;r[0]=0;continue;}
                  if(resource && r[0]==0x03000002){resource=false;r[0]=0;continue;}r[0]=events.close(r[0]);continue;
        }break;
    }
#ifdef TERMINA_SESSION
    boot.reason="MM3D execution stopped";
    return boot.cancelled ? 0 : int(status==ok?host_failure:status);
}
#else
    if(c.uniform_copies)printf("TRACE 141a34 %llu\n",(unsigned long long)c.uniform_copies);
#ifdef TERMINA_NATIVE_SCENE
    printf("Native scene: %u meshes %u UI %u unknown UI materials %u failed %u frames saved\n",
           boot.graphics.meshes,boot.graphics.interfaces,boot.graphics.ui.uncompiled,boot.graphics.failed,boot.graphics.captures);
    printf("Pattern reads=%u\n",boot.graphics.scene.animationReads);
    printf("Sprite batches=%u quads=%u\n",boot.graphics.sprites.batches,boot.graphics.sprites.sprites);
    printf("Upper-screen feedback reads: %u\n",boot.graphics.ui.historyReads);
#endif
    printf("Submissions=%u UI=%u immediate=%u mesh8=%u mesh16=%u uploads=%u views=%u transfers=%u saves=%u/%u/%u\n",
           boot.presents,boot.totalNodes,boot.totalImmediate,boot.totalU8,boot.totalU16,boot.totalUniforms,boot.totalViews,
           boot.totalCopies,boot.saveMounts,boot.saveCommits,boot.saveCloses);
    for(const auto& [addr,hits]:boot.imports)printf("TRACE %x %u\n",addr,hits);
    U workerResume=tasks.parkedOn(notification);
    auto inWorker=tasks.index();
    printf("VBlank=%llu counters=%u,%u synchronous requests=%u reads=%u\n",
           (unsigned long long)boot.displayTicks,ram.get(0x7b2854),ram.get(0x7b2858),
           boot.requests.completed,boot.delivered);
    printf("Emergency JIT recoveries=%u slots=%u\n",boot.emergency.recoveries,boot.emergency.slots.load());
    if(status!=kernel_call && status!=timeslice)c.svc=0;
    if(getenv("STACK"))for(U i=0;i<24;i++)printf("%x%c",ram.get(c.r[13]+i*4),i%8==7?10:32);
    for(U i=0;i<8;i++)printf("%x%c",ram.get(c.tls+128+i*4),i==7?10:32);
    printf("constructors entered=%u linear=%x\n",boot.ctors,linear);
    printf("worker=%d waiting=%x notification=%x\n",inWorker,workerResume,notification);
    printf("heap=%x r2=%x r3=%x r4=%x\n",normal,c.r[2],c.r[3],c.r[4]);
    printf("started=%d ",boot.started);printf("imports=%u registered=%d ipc=%x\n",boot.hits,registered,ram.get(c.tls+0x80));
    printf("status=%u pc=%x svc=%x target=%x lr=%x sp=%x r0=%x r1=%x remaining=%llu\n",status,c.fault_pc,c.svc,c.missing_target,c.r[14],c.r[13],c.r[0],c.r[1],(unsigned long long)c.remaining);
    if(active || boot.ctors!=144 || !registered || !normal || !linear || !notification ||
       workerResume!=0x114c30 || inWorker)return 1;
    auto requireService=[&](const char* service){
        auto p=c.tls+0x80;
        return status==kernel_call && c.svc==0x32 && c.fault_pc==0x12ec64 &&
               ram.get(p)==0x50100 && ram.get(p+12)==strlen(service) &&
               !memcmp(ram.at(p+4,8),service,strlen(service));
    };
    if(getenv("TRACE_APT"))return boot.started || !requireService("APT:A");
    if(!boot.started)return 1;
    if(getenv("TRACE_FS"))return boot.mounted || !requireService("fs:USER");
    if(!boot.mounted || boot.pack.count()!=6388)return 1;
    if(getenv("TRACE_DSP"))
        return boot.sound.sequence || !requireService("dsp::DSP") || boot.requests.completed!=5;
    constexpr U callbacks[]={0x129fcc,0x129fd0,0x129f3c,0x129f80,0x129fc8,0x129efc,0x1378e4};
    if(memcmp(boot.displayCallbacks,callbacks,sizeof(callbacks))){
        for(auto callback:boot.displayCallbacks)printf("callback %x\n",callback);
        return 1;
    }
    if(!boot.inputReady || !boot.motionEnabled || !ram.get(0x7b2d30+28) ||
       !boot.sound.sequence || !boot.sound.streaming || !boot.sound.changes ||
       boot.displayTicks!=ram.get(0x7b2854) || boot.displayTicks!=ram.get(0x7b2858))return 1;
    if(getenv("TRACE_READY"))return boot.ready || boot.presents!=2 || !requireService("APT:A");
    if(getenv("TRACE_SAVES"))
        return !boot.ready || boot.saveMounts || status!=kernel_call || c.svc!=0x32 ||
               c.fault_pc!=0x12d8e4 || ram.get(c.tls+0x80)!=0x080c00c2 || ram.get(c.tls+0x84)!=4;
    if(status!=timeslice || c.fault_pc!=0x15bab8 || c.svc!=port::PresentFrame ||
       !boot.presents || !c.remaining || c.remaining>300000000)return 1;
    const U requested=getenv("ADVANCE")?U(atoi(getenv("ADVANCE"))):1;
    if(requested!=boot.presents || (boot.reference?c.uniform_copies!=0:c.uniform_copies!=boot.totalUniforms))return 1;
#ifdef TERMINA_DIRECT
    printf("Fog meshes=%u UI=%u tables=%u\n",boot.graphics.scene.fog.used,boot.graphics.ui.fog.used,
           boot.graphics.scene.fog.tables+boot.graphics.ui.fog.tables);
    const auto& post=boot.graphics.post;
    printf("Post planes=%u grouped=%u chains=%u taps=%u unknown=%u\n",
        post.draws,post.handled,post.chains,post.extra,post.unknown);
    if(boot.graphics.sidecar.data && (post.draws!=boot.totalImmediate || post.handled+post.unknown!=post.draws))return 1;
    if(getenv("MM_EXPECT_POST") && (post.unknown || !post.chains || !boot.graphics.scene.fog.used))return 1;
    printf("Mesh bindings=%u selections=%u visible objects=%u\n",boot.graphics.prepared,boot.graphics.selected,boot.graphics.objects);
    if(requested>=23 && (!boot.graphics.meshes || !boot.graphics.interfaces || !boot.graphics.prepared))return 1;
#else
    if(requested>=23 && (!boot.totalU8 || !boot.totalU16))return 1;
#endif
    if(requested>=23 && (!boot.ready || !boot.saveMounts || boot.saveCommits+boot.requests.saveReads!=boot.saveMounts ||
       boot.saveCloses!=boot.saveMounts ||
       !boot.effects[1].settings || !boot.effects[1].notify || !boot.delayState[0] ||
       boot.requests.completed<35 || boot.dataChecked<13106332))return 1;
    printf("Source refreshes=%u releases=%u missing=%u\n",boot.sourceRefreshes,boot.sourceReleases,boot.missingCues);
    printf("Live mixer starts=%u peak=%g\n",boot.sourceStarts,boot.peak);
    printf("Direct cues=%u streams=%u stream stops=%u\n",boot.sound.sequenceStarts,boot.sound.streamStarts,boot.sound.streamStops);
    if(requested>=220 && (boot.peak<1e-6f || boot.sourceStarts+boot.sound.sequenceStarts<2))return 1;
    if(getenv("MM_EXPECT_MENU_AUDIO") && (boot.sound.sequenceStarts<7 || !boot.sound.streamStarts || !boot.sound.streamStops))return 1;
    if(getenv("MM_CHECK_SCORES") && !checkStreams(boot))return 1;
    if(getenv("MM_CHECK_TRANSITION") && !verifyExchange(boot,game,c))return 1;
    if(getenv("MM_CHECK_BANKS") && !checkBanks(boot,game,c))return 1;
    if(requested>=60 && !verifyMetadata(boot,boot.sound,game,c))return 1;
    if(getenv("VERIFY_SOURCES") && !probeSources(boot,game,c))return 1;
    if(getenv("MM_CHECK_DAWN") && !checkDawn(boot,game,c))return 1;
#ifdef TERMINA_DIRECT
    printf("Camera fov=%.0f loads=%u adjusted=%u\n",boot.camera.degrees,boot.camera.loads,boot.camera.adjusted);
    printf("HUD clock=%u draws=%u dialogue=%u draws=%u balanced=%u\n",
           boot.hud.clockPercent,boot.hud.clockDraws,boot.hud.dialoguePercent,boot.hud.messageDraws,
           unsigned(boot.hud.balanced()));
    if(!boot.hud.balanced())return 1;
#endif
    puts("Checked at the native presentation boundary. No GPU output asserted.");
    return 0;
}

#endif
