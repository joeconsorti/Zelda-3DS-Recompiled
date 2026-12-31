// SPDX-License-Identifier: GPL-2.0-or-later
// Private ARM64 smoke test. The second argument must be the trusted local
// compiler output, independent of the installation under test.
#include "../mm_session.hpp"
#include "../mm_atlas.hpp"
#include "../mm_classic.hpp"
#include "mm3d/rumble.h"
#include "../mm_overlay.hpp"
#include "mm3d/camera_distance.h"
#include "mm3d/camera_response.h"
#include "../port/presentation.hpp"
#include <fstream>
#include <map>
#include <iostream>
#include <cassert>
#include <cstdlib>
using namespace saria;
using namespace saria::port;
// MM_INSTANT_MENU_TEST uses the saved swamp route. Each entry expects
// the requested live page on the very next submitted game update.
// Closing during a slide and reopening Gear without a prior Items photo
// are important here. Gear -> Masks must keep the new photo alive.
struct MenuStep { U after,button;Frame::Page destination; };
constexpr MenuStep immediateMenu[]={
    {665,8,Frame::Items},{671,8,Frame::None},{677,8,Frame::Items},
    {684,512,Frame::Masks},{689,2,Frame::None},{697,8,Frame::Masks},
    {710,512,Frame::Gear},{720,8,Frame::None},{728,8,Frame::Gear},
    {747,256,Frame::Masks},{754,256,Frame::Items},{761,256,Frame::Map},
    {769,8,Frame::None},{775,8,Frame::Map},{790,512,Frame::Items},{799,2,Frame::None}
};
struct Test {
    std::string trusted,out;
    unsigned frame{},end{},pumps{},skips{},pulses{},burst{};
    bool hidden{},storyStarted{},storyReturned{};
    U pad{},touch{};
    std::map<U,U> buttons,touches;
    std::map<U,std::pair<float,float>> stick;
    float x{},y{};
    Presentation display;
    SceneFade expectedFade;
    unsigned nameFrames{};
    bool appletReturned{};
    Frame motionSource;
    float panOrigin{},heightOrigin{};
    static bool verify(void* arg,const char* name,const void* data,size_t size){
        auto& t=*static_cast<Test*>(arg);
        std::ifstream f(t.trusted+"/"+name,std::ios::ate|std::ios::binary);
        if(!f || f.tellg()!=std::streamoff(size))return false;
        f.seekg(0);
        char buf[16384];
        for(size_t i=0;i<size;i+=sizeof(buf)){
            size_t n=std::min(size-i,sizeof(buf));
            if(!f.read(buf,n) || memcmp(buf,static_cast<const char*>(data)+i,n))return false;
        }
        return true;
    }
    void write(const Frame& f){
        std::ofstream save(out+"/frame-"+std::to_string(frame)+".bin",std::ios::binary);
        const auto vec=[&](auto& v){
            U n=v.size();save.write((const char*)&n,4);
            if(n)save.write((const char*)v.data(),n*sizeof(v[0]));
        };
        save.write("MMFRAME2",8);
        U effects=f.upperClear|U(f.glowRequested);
        save.write((const char*)&effects,4);
        vec(f.draws);vec(f.pixels);vec(f.vertices);vec(f.indices);
        U n=f.meshes.size();save.write((const char*)&n,4);
        for(auto& g:f.meshes){vec(g->vertices);vec(g->indices);}
        save.close();assert(save);
        if(f.dekPage)std::ofstream(out+"/frame-"+std::to_string(frame)+".bin.page")<<f.dekPage;
    }
    static bool present(Platform& p,const Frame& f){
        auto& t=*static_cast<Test*>(p.owner);
        const U n=++t.frame;
        if(getenv("MM_EMPTY_SLOT") && n>=410 && n<510){
            assert(f.dekPage!=Frame::FilePrompt);
            if(n==480)assert(!f.dekPage && f.draws.size()>20);
        }
        // Host-only entrance fixture on the private completed-save copy.
        // Let stock Play_Init build the scene and camera, with no position
        // changes, switches or writes to any saved file.
        const bool memoryScene=std::getenv("MM_MEMORY_TEST")!=nullptr;
        const bool maskStory=std::getenv("MM_MASK_STORY")!=nullptr;
        if(n==573 && (memoryScene || maskStory)){
            assert(p.ram.get(0x7786f0)==0xd8b0);
            // SPOT00 setup 3 starts Zelda's memory. Setup 9, spawn 1
            // enters the Salesman's warning with a pending score. Spawn 2
            // goes straight to the legend and misses the loading regression.
            if(!p.ram.put(0x7786f0,maskStory?0x1c10:0x1c00))return false;
            if(!p.ram.put(0x7751f4,maskStory?0xfff8:0xfff2))return false;
        }
        if(maskStory && n>=580){
            const U play=p.ram.get(p.ram.get(0x72f5c0)+0x16c);
            const U entrance=p.ram.get(0x7786f0);
            if(play && (p.ram.get(play+0x13c)&65535)==0x402){
                if(entrance==0x1c10 && p.ram.get(0x7cb49c+0x504)==0x01000004)
                    t.storyStarted=true;
                if(entrance==0xc060 && t.storyStarted)t.storyReturned=true;
            }
            if(n==t.end && !t.storyReturned){
                fprintf(stderr,"Salesman regression: started=%d entrance=%x frame=%u\n",
                        int(t.storyStarted),entrance,n);
                return false;
            }
        }
        if(memoryScene && n>=600 && n%30==0){
            fprintf(stderr,"Memory frame %u draws %zu\n",n,f.draws.size());
            for(auto& e:f.images)if(e.width>=200 && e.height>=200)
                fprintf(stderr,"Image %x %ux%u %x %x\n",e.source,e.width,e.height,e.format,e.offset);
        }
        const bool snow=std::getenv("MM_SNOW_TEST")!=nullptr;
        if(snow && n==573){
            assert(p.ram.get(0x7786f0)==0xd8b0);
            if(!p.ram.put(0x7786f0,0xb200))return false;
        }
        if(snow && n>=600){
            sessionOrbit(p,true,n>=670 && n<725?.84f:0,0);
            if(!(n%10)){
                U play=p.ram.get(p.ram.get(0x72f5c0)+0x16c),cam=play+0x408;
                fprintf(stderr,"Snow %u scene=%x setting=%x mode=%u x=%f z=%f\n",n,p.ram.get(play+0x148)&65535,
                    p.ram.get(cam+0x154)>>16,p.ram.get(cam+0x158)&65535,
                    std::bit_cast<float>(p.ram.get(cam+0x5c)),std::bit_cast<float>(p.ram.get(cam+0x64)));
            }
        }
        // Isolate the field from changes in menu input or gate dialogue.
        // Only the private runner selects the entrance. Capture real feet
        // alongside the original frame dump for the Vulkan timing check.
        const bool fieldFixture=std::getenv("MM_FIELD_FIXTURE")!=nullptr;
        if(n==573 && fieldFixture){
            if(p.ram.get(0x7786f0)!=0xd8b0 || !p.ram.put(0x7786f0,0x5400))return false;
        }
        if(fieldFixture && (n==665 || n==742 || n==t.end)){
            const U play=p.ram.get(p.ram.get(0x72f5c0)+0x16c);
            const U actor=p.ram.get(play+0x20dc);
            const U scene=p.ram.get(play+0x148)&65535;
            if(scene!=0x2d || !actor || actor!=p.ram.get(play+0x4ac))return false;
            std::ofstream meta(t.out+"/frame-"+std::to_string(n)+".bin.mist");
            meta.precision(9);
            meta<<scene<<" "<<actor;
            for(U i=0;i<3;i++)meta<<" "<<std::bit_cast<float>(p.ram.get(actor+0x24+4*i));
            meta<<" "<<(p.ram.get(0x7751d8+0x20)&65535)<<"\n";
            if(!meta)return false;
        }
        if(n==573 && std::getenv("MM_NORTH_TEST")){
            assert(p.ram.get(0x7786f0)==0xd8b0);
            if(!p.ram.put(0x7786f0,0xd620))return false;
        }
        if(n==665 && std::getenv("MM_OWL_FIXTURE")){
            // Only in the private replay directory, after native load. Simulate a
            // previous cycle and matching owl, without editing the imported file.
            ClassicStore store{0,p.saves};
            ClassicStore::Bytes snapshot;
            assert(store.native(snapshot) && snapshot[ClassicStore::owl]);
            auto cycle=snapshot;
            cycle[ClassicStore::owl]=0;
            auto sum=ClassicStore::checksum(cycle);
            cycle[ClassicStore::crc]=sum;cycle[ClassicStore::crc+1]=sum>>8;
            ClassicStore::Bytes data={'C','S',1,0};
            data.insert(data.end(),cycle.begin(),cycle.end());
            data.insert(data.end(),snapshot.begin(),snapshot.end());
            assert(store.commit(data));
        }
        const bool field=fieldFixture || std::getenv("MM_FIELD_TEST")!=nullptr;
        if(field)sessionOrbit(p,true,0,0);
        const bool orbit=std::getenv("MM_ORBIT_TEST") && n>=665;
        if(orbit){
            sessionOrbit(p,true,n<717?.85f:0,n>=717 && n<740?-.75f:0);
            if(n%10==0){
                U play=p.ram.get(p.ram.get(0x72f5c0)+0x16c),cam=play+0x408;
                U mode=p.ram.get(cam+0x158)&65535,axes=p.ram.get(0x72a004);
                const auto eye=[&](U offset){return std::bit_cast<float>(p.ram.get(cam+offset));};
                if(n==670)t.panOrigin=eye(0x5c);
                if(n==710){assert(mode==31 && int16_t(axes)>0 && std::abs(eye(0x5c)-t.panOrigin)>20);}
                if(n==720)t.heightOrigin=eye(0x60);
                if(n==740){assert(mode==31 && int16_t(axes>>16)>0 && std::abs(eye(0x60)-t.heightOrigin)>5);}
                if(n==750)assert(!axes);
                if(n==790)assert(!mode);
                printf("orbit %u stick %08x setting %u mode %u eye %.2f %.2f %.2f\n",n,p.ram.get(0x72a004),p.ram.get(cam+0x154)>>16,p.ram.get(cam+0x158)&65535,
                    std::bit_cast<float>(p.ram.get(cam+0x5c)),std::bit_cast<float>(p.ram.get(cam+0x60)),std::bit_cast<float>(p.ram.get(cam+0x64)));
                fflush(stdout);
            }
        }
        const bool street=std::getenv("MM_STREET_TEST") && n>=665;
        if(street)sessionOrbit(p,true,n>=730 && n<795?.89f:0,0);
        const bool square=std::getenv("MM_SQUARE_TEST") && n>=665;
        if(square)sessionOrbit(p,true,n<710?.91f:0,0);
        const bool strip=orbit && n>=677 && n<=716 && std::getenv("MM_CAPTURE_PAN");
        const bool action=std::getenv("MM_SHORTCUT_TEST") && n>=709 && n<=1424 && (n-709)%65==0;
        const bool fieldSample=field && (n==742 || n==1353 || (n>=1566 && n<=1569) ||
            (n>=1709 && n<=1711) || (n>=1736 && n<=1738));
        const bool pages=std::getenv("MM_PAGE_TEST")!=nullptr;
        const bool unified=std::getenv("MM_UNIFIED_TABS")!=nullptr;
        const bool unifiedSample=unified && n>=705 && n<=1205 && (n-705)%50==0;
        const bool pageSample=pages && !unified && n>=705 && n<=1855 && (n-705)%50==0;
        const bool cycle=std::getenv("MM_TIME_TEST")!=nullptr;
        const bool verifyCycle=std::getenv("MM_CYCLE_RELOAD")!=nullptr;
        if((cycle || verifyCycle || getenv("MM_DEKU_STREET")) && n%30==0 && n>=330){
            auto base=0x7751d8u;
            auto owner=p.ram.get(0x72f5c0);
            auto play=p.ram.get(owner+0x16c);
            printf("Runtime frame=%u day=%u time=%04x form=%u entrance=%x state=%x page=%u oca=%x\n",
                n,p.ram.get(base+0x14),p.ram.get(base+0x20)&65535,(p.ram.get(base+0x24)>>16)&255,
                p.ram.get(base+0x3518),p.ram.get(play+0x13c)&65535,U(f.dekPage),p.ram.get(play+0x8364)>>16);
            fflush(stdout);
        }
        const char* every=getenv("MM_FRAME_STEP");
        const unsigned interval=every && atoi(every)>0?unsigned(atoi(every)):0;
        const bool repeat=interval && n>=(getenv("MM_RETURN_PAGES")?390:660) && n%interval==0;
        if(const char* script=getenv("MM_INPUT_STREAM");script && n>=670 && n%10==0){
            std::ifstream file(script);unsigned when,key,duration;
            while(file>>std::dec>>when>>duration>>std::hex>>key){
                if(when>=n){t.buttons[when]=key;t.buttons[when+duration]=0;}
            }
        }
        const bool walk=std::getenv("MM_WALK_TEST") && n>=665;
        const bool sample=(std::getenv("MM_FILE_TEST") && n>=45 && n<=320 && n%10==0) || ((std::getenv("MM_BOOK_TEST")||std::getenv("MM_OWL_TEST")) && n>=665 && n%25==0) || (walk && (n==701 || n==740 || n==789 || (n>=826 && n%20==0))) || (square && (n%10==0||n==706||n==713)) || pageSample || fieldSample || strip || action || (orbit && (n==685||n==686||n==687||n==716||n==740)) ||
            n==1 || n==220 || n==380 || n==320 || n==665 || n==t.end || (n<=64 && std::getenv("MM_CAPTURE_START"));
        // Contiguous source frames for the construction-square replay. Keep
        // the rest sparse to avoid materializing hundreds of scene copies.
        const bool squareWalk=getenv("MM_DEKU_WINDOW") && n>=1000 && n<=1005;
        const bool flightWindow=getenv("MM_FLIGHT_WINDOW") &&
            ((n>=886 && n<=895) || (n>=908 && n<=930) || (n>=943 && n<=947));
        if(getenv("MM_FLIGHT_WINDOW") && n>=880 && n<=950){
            for(const auto& d:f.draws)if(!d.screen)
                printf("Mesh %u %u %u %u %d %.2f %.2f %.2f\n",n,d.params.texel,d.count,
                       d.params.flags>>28,int(d.screen),d.params.model[0][3],d.params.model[1][3],d.params.model[2][3]);
        }
        const bool capture=unifiedSample || flightWindow || repeat || sample || squareWalk || (street && n%12==0);
        const bool captureUpper=getenv("MM_CAPTURE_UPPER")!=nullptr;
        if(!captureUpper && capture)t.write(f);
        if(n>=665 && sample && (std::getenv("MM_BOOK_TEST")||std::getenv("MM_OWL_TEST")))
            printf("Native page %u=%u owner=%x flags=%x\n",n,U(f.dekPage),p.ram.get(0x72f5c4),
                   p.ram.get(0x6f6b44+0x1c));
        MmOverlay::Layout layout;layout.touch=true;
        layout.compact=std::getenv("MM_ATLAS_TEST")!=nullptr;
        const bool audit=getenv("MM_DISPLAY_AUDIT")!=nullptr;
        const auto countScreen=[&](U screen){
            return unsigned(std::count_if(f.draws.begin(),f.draws.end(),[&](const Draw& d){return d.screen==screen;}));
        };
        assert(f.mainFinished || f.draws.empty());
        assert(!countScreen(1) && !countScreen(2));
        const auto upper=audit?countScreen(0):0,lower=audit?countScreen(1):0;
        auto beginCompose=std::chrono::steady_clock::now();
        auto stats=MmOverlay::compose(p.frame,layout);
        if(layout.compact){
            auto state=MmAtlas::capture(PlusMemory{p.ram},f.dekPage==Frame::Map,stats.gameplay);
            auto mode=state[MmAtlas::Screen];
            if(mode || f.dekPage==Frame::Map){
                assert(MmAtlas::coversFrame(state,true));
                assert(!MmAtlas::coversFrame(state,false));
                printf("Atlas %u page=%u mode=%d owls=%d cursor=%d\n",n,unsigned(f.dekPage),mode,state[MmAtlas::Owls],state[MmAtlas::Cursor]);
            }
            if(n==665){
                assert((stats.compactHud&15)==13);
                bool gem=false,digits=false;
                for(const auto& d:f.draws)if(d.marker==Frame::hudBL &&
                    d.params.model[0][0]==.7f && d.params.model[1][3]==168){
                    gem|=d.params.width==512 && d.params.height==256;
                    digits|=d.params.width==128 && d.params.height==128;
                }
                assert(gem && digits);
            }
            if(std::getenv("MM_INSTANT_MENU_TEST")){
                if(n==762 || n==776)assert(mode==MmAtlas::Browse);
                if(n==770 || n==791)assert(!mode);
            }else{
                // Use soaring.route. All pad movements from frame 1006 onward
                // are removed below, so only the custom map can select and fly.
                if(n==1030){
                    assert(mode==MmAtlas::Fly && state[MmAtlas::Cursor]==4);
                    sessionMapCommand(p,(MmAtlas::Fly<<8)|7);
                }
                if(n==1070){
                    assert(mode==MmAtlas::Question && state[MmAtlas::Choice]==0 && state[MmAtlas::Cursor]==7);
                    sessionMapCommand(p,(MmAtlas::Question<<8)|14);
                }
                if(n==1100)assert(!mode);
            }
        }
        if(n==665 && (getenv("MM_RIGHT_TEST") || getenv("MM_FORMS"))){
            // Count only the instrument quad and its mask copies. The number
            // of X/Y/I/II assignments varies independently across save files.
            auto icons=std::count_if(f.draws.begin(),f.draws.end(),[&](const Draw& d){
                if(d.screen || d.marker!=Frame::faceOverlay || d.count!=6 ||
                   d.params.width!=512 || d.params.height!=512)return false;
                auto b=MmOverlay::bounds(&f.vertices[d.first]);
                return b.x==28 && b.y==212 && b.w==42 && b.h==42;
            });
            assert(icons==1+__builtin_popcount(f.ownedForms&7));
        }
        if(getenv("MM_FORMS")){
            if(n==665)assert(f.ownedForms==7);
            // Check after each transformation animation. A successful start
            // alone misses forced reversion when the mask isn't equipped.
            if(n==930 || n==1190 || n==1420){
                const U form=(p.ram.get(0x7751fc)>>16)&255;
                assert(stats.gameplay && form==(n==930?3u:n==1190?1u:2u));
            }
        }
        if(getenv("MM_RIGHT_TEST")){
            if(n==665)assert(!f.tatl);
            if(n==720)assert(f.dekPage==Frame::Instrument);
        }
        assert(!countScreen(1) && !countScreen(2));
        bool held=sessionMenuHold(p);
        t.hidden=held;t.burst=0;
        if(audit){
            unsigned budget=0;
            if(!p.waitDisplay)while(sessionHiddenPulse(p))++budget;
            assert(budget<=2 && (!budget || held));
            if(budget)printf("Hidden %u %u %llu\n",n,budget,static_cast<unsigned long long>(p.displayTicks));
            auto elapsed=std::chrono::duration_cast<std::chrono::microseconds>(std::chrono::steady_clock::now()-beginCompose).count();
            printf("View %u %x %x %x %u %u %u %u %u %u %u %u %u %lld\n",n,p.ram.get(0x72f5c4),
                p.ram.get(0x72f5c8),p.ram.get(0x72f5cc),unsigned(f.dekPage),unsigned(f.pausePage),stats.gameplay,
                upper,lower,countScreen(0),countScreen(1),held,f.startupPrompt,static_cast<long long>(elapsed));
        }
        if(pages && n>=660 && n<1855 && std::getenv("MM_TRACE_PAGE")){
            U current=p.ram.get(0x72f5c4);
            printf("Pg %u %x %x %x %u %u %u\n",n,current,p.ram.get(0x72f5c8),p.ram.get(current+0x9c)>>24,p.frame.pausePage,stats.gameplay,held);
        }
        if(std::getenv("MM_INSTANT_MENU_TEST")){
            for(auto step:immediateMenu)if(n==step.after+1){
                std::cout<<"Menu input "<<step.after<<" target "<<step.destination
                         <<" next update "<<n<<" page "<<f.pausePage<<std::endl;
                assert(!held && f.pausePage==step.destination && !f.draws.empty());
                assert(step.destination?stats.panel:stats.gameplay);
            }
        }
        if(unifiedSample){
            constexpr Frame::Page route[]={Frame::Items,Frame::Masks,Frame::Gear,Frame::Map,
                Frame::Gear,Frame::Masks,Frame::Map,Frame::Items,Frame::Map,Frame::Masks,Frame::Items};
            const auto i=(n-705)/50;
            auto state=MmAtlas::capture(PlusMemory{p.ram},f.dekPage==Frame::Map,1);
            if(captureUpper)
                std::ofstream(t.out+"/frame-"+std::to_string(n)+".bin.clock")
                    <<state[MmAtlas::Day]<<" "<<state[MmAtlas::Minute];
            std::cout<<"Unified "<<n<<" actual "<<f.pausePage<<" expected "<<route[i]<<" state";
            for(int field:state)std::cout<<" "<<field;
            std::cout<<std::endl;
            assert(!held && f.pausePage==route[i] && stats.panel);
            if(i+1<std::size(route)){
                if(route[i]==Frame::Map){
                    assert(state[MmAtlas::Screen]==MmAtlas::Browse);
                    sessionMapCommand(p,0x110+route[i+1]);
                }else sessionMenuTab(p,route[i+1]);
            }
        }
        if(pageSample){
            constexpr Frame::Page route[]={Frame::Items,Frame::Masks,Frame::Gear,Frame::Masks,
                Frame::Items,Frame::Map,Frame::Map,Frame::Items,Frame::Masks,Frame::Gear,Frame::None,
                Frame::Gear,Frame::None,Frame::Masks,Frame::Gear,
                Frame::Masks,Frame::None,Frame::Masks,Frame::Items,Frame::Gear,
                Frame::Items,Frame::Masks,Frame::Gear,Frame::None};
            const auto target=route[(n-705)/50];
            std::cout<<"Page "<<n<<" actual "<<p.frame.pausePage<<" expected "<<target
                     <<" owner "<<std::hex<<p.ram.get(0x72f5c4)<<std::dec<<" gameplay "<<stats.gameplay<<std::endl;
            assert(!held && p.frame.pausePage==target && (target?stats.panel:stats.gameplay));
            assert(p.frame.pauseTabs==(target && target!=Frame::Map));
        }
        if(pages && n>=1565 && n<=1765 && (n-1565)%50==0){
            constexpr Frame::Page tabs[]={Frame::Items,Frame::Gear,Frame::Items,Frame::Masks,Frame::Gear};
            sessionMenuTab(p,tabs[(n-1565)/50]);
        }
        if(n==320 && std::getenv("MM_RESUME_TEST")){
            ClassicStore store{0,p.saves};
            ClassicStore::Bytes state,slot;
            assert(store.load(state) && state.size()==4+2*store.size && store.native(slot));
            assert(store.same(slot,ClassicStore::View(state).last(store.size)));
            puts("File preview preserved the owl suspension");
        }
        if(n==320 && std::getenv("MM_ORBIT_TEST"))assert(stats.panel && !stats.gameplay);
        if(orbit && n==686)t.motionSource=p.frame;
        if(orbit && n==687){
            // Use the session's actual mesh ownership with no file restore.
            Interpolator m;
            assert(m.prepare(t.motionSource,p.frame));
            const auto& mid=m.at(.5f);
            unsigned count=0,advanced=0;
            for(size_t i=0;i<p.frame.draws.size();++i){
                const auto& d=p.frame.draws[i];
                if(d.screen || !(d.params.flags&1))continue;
                auto matrix=[&](const Frame& f)->const void*{
                    if(!d.bones)return f.draws[i].params.model;
                    return f.pixels.data()+d.palette;
                };
                ++count;
                advanced+=std::memcmp(matrix(mid),matrix(p.frame),48)!=0;
            }
            std::cout<<"Live midpoint "<<advanced<<"/"<<count<<std::endl;
            assert(count>80 && count==advanced);
            t.motionSource={};
        }
        if(captureUpper && !held && (capture || n==23 || n==36 || n==461 || n==576 ||
                                    n==581 || n==664 || n==669 || n==670 || n==676 || n==695)){
            t.write(f);
            std::ofstream(t.out+"/frame-"+std::to_string(n)+".bin.upper")
                <<f.panelFrom<<" "<<f.gameplay<<" "<<f.pauseTabs<<" "<<f.startupPrompt;
        }
        // A guarded fade or name prompt consumes the input without
        // publishing another frame. Check the real empty-file route too.
        if(p.frame.namePrompt)++t.nameFrames;
        const bool fadeHold=!held && t.expectedFade.suppress(p.frame);
        if(!held){
            const auto accepted=t.display.submit(p.frame,p.displayTicks);
            assert(accepted);
        }
        auto next=t.display.next(int64_t(n)*33333333,8333333,false);
        assert(held || (!next.generated && bool(next.frame)==!fadeHold));
        if(next.frame)assert(next.frame->singleScreenReady() && !next.frame->namePrompt);
        if(sample)std::cout<<"Presented "<<n<<" draws "<<(next.frame?next.frame->draws.size():0)<<" map "<<stats.map
                           <<" status "<<stats.status<<" items "<<stats.items<<std::endl;
        if(n==665 && !fieldFixture && !snow && !memoryScene && !maskStory && !verifyCycle && !getenv("MM_EMPTY_SLOT"))assert(stats.map && stats.items && (layout.compact || stats.status));
        if(n==150){t.display.invalidate();t.expectedFade={};trimSession(p);}
        if(n==165)assert(sessionFov(p,55));
        if(n==185)assert(sessionFov(p,65));
        if(t.buttons.count(n))t.pad=t.buttons.at(n);
        if(t.touches.count(n))t.touch=t.touches.at(n);
        if(t.stick.count(n)){auto pos=t.stick.at(n);t.x=pos.first;t.y=pos.second;}
        if(maskStory && n>=574){
            p.controls.publish(padSample(n%20<4?1:0,0,0),0);
        }else if(n>=665 && std::getenv("MM_BOOK_TEST")){

            U mask=n==665?4:n==740?128:n==790?2048:n==865?128:n==900?2:n==970?2:0;
            p.controls.publish(padSample(mask,0,0),0);
        }else if(n>=370 && std::getenv("MM_RETURN_PAGES")){
            // Allow the idle update and conversation to run before advancing.
            p.controls.publish(padSample(n>=543 && n<790 && (n-543)%60<4?1:0,0,0),0);
        }else if(n>=665 && std::getenv("MM_OWL_TEST")){
            // After the first A, advance all five DekUI explanation
            // pages, highlight Yes and accept. The file is an isolated copy.
            U mask=n>=682&&n<686?1:0;
            if(n>=725 && n<1150){
                if((n-725)%40<4)mask=1;
                if((n-725)%40>=28 && (n-725)%40<31)mask=64;
            }
            p.controls.publish(padSample(mask,0,n>=665&&n<677?-1:0),0);
        }else if(street)p.controls.publish(padSample(0,0,n<730?1:n>=795&&n<=850?-1:0),0);
        else if(square)p.controls.publish(padSample(0,0,n>=729&&n<840?-1:0),0);
        else if(orbit || t.buttons.count(n)||t.touches.count(n)||t.stick.count(n))
            p.controls.publish(orbit?padSample(n==760?512:0,0,0):padSample(t.pad,t.x,t.y),orbit?0:t.touch);
        if(n==t.end)p.cancelled=true;
        return true;
    }
};
int main(int argc,char** argv){
    if(argc!=6)return 1;
    Test t;
    t.trusted=argv[2];t.out=argv[1];t.end=std::stoul(argv[4]);
    std::string route=argv[3];
    auto load=[&](const char* key,auto& m){
        std::ifstream file(route+"/"+key);U n,v;
        while(file>>std::dec>>n>>std::hex>>v)m[n]=v;
        assert(file.eof() && !m.empty());
    };
    load("pad",t.buttons);load("touch",t.touches);
    std::ifstream stick(route+"/stick");U n;float x,y;
    while(stick>>n>>x>>y)t.stick[n]={x,y};
#ifdef MM_PICKUP_REPLAY
    if(!getenv("MM_SKIP_PICKUP")){
    t.stick.erase(t.stick.lower_bound(665),t.stick.end());
    t.touches.erase(t.touches.lower_bound(665),t.touches.end());
    t.buttons.erase(t.buttons.lower_bound(665),t.buttons.end());
    t.stick[712]={0,1};t.buttons[718]=1;t.buttons[780]=0;t.stick[798]={0,0};
    }
#endif
    if(std::getenv("MM_ATLAS_TEST") && !std::getenv("MM_INSTANT_MENU_TEST")){
        assert(t.end>=1100);
        t.buttons.erase(t.buttons.lower_bound(1006),t.buttons.end());
    }
    if(std::getenv("MM_INSTANT_MENU_TEST")){
        assert(t.end>=800);
        t.buttons.erase(t.buttons.lower_bound(665),t.buttons.end());
        t.touches.erase(t.touches.lower_bound(665),t.touches.end());
        t.stick.erase(t.stick.lower_bound(665),t.stick.end());
        for(auto step:immediateMenu){
            t.buttons[step.after]=step.button;
            t.buttons[step.after+3]=0;
        }
    }
    if(std::getenv("MM_FORMS")){
        assert(t.end>=1420);
        t.touches.erase(t.touches.lower_bound(665),t.touches.end());
        t.buttons.erase(t.buttons.lower_bound(665),t.buttons.end());
        t.stick.erase(t.stick.lower_bound(665),t.stick.end());
        for(U i=0;i<3;i++){
            U j=680+260*i;
            t.buttons[j]=128u>>i; // Down, Up, Left
            t.buttons[j+3]=0;
        }
    }
    if(std::getenv("MM_SNOW_TEST")){
        t.touches.erase(t.touches.lower_bound(665),t.touches.end());
        t.buttons.erase(t.buttons.lower_bound(665),t.buttons.end());
    }
    if(std::getenv("MM_RIGHT_TEST")){
        t.touches.erase(665);t.touches.erase(670);
        t.buttons[665]=0x10;t.buttons[670]=0;
    }
    if(std::getenv("MM_WALK_TEST")){
        // Replace the ocarina touch in swamp.route with Restoration ZR+A.
        t.touches.erase(665);t.touches.erase(670);
        t.buttons[665]=0x2001;t.buttons[670]=0;
    }
    if(std::getenv("MM_SHORTCUT_TEST")){
        assert(!std::getenv("MM_ORBIT_TEST"));
        t.buttons.erase(t.buttons.lower_bound(665),t.buttons.end());
        t.touches.erase(t.touches.lower_bound(665),t.touches.end());
        t.stick.erase(t.stick.lower_bound(665),t.stick.end());
        constexpr int taps[][2]={{107,224},{160,220},{213,224},{28,120},{28,212},{28,28}};
        for(U i=0;i<std::size(taps);++i){
            U k=665+130*i;
            t.touches[k]=touchSample(taps[i][0],taps[i][1],true);
            t.touches[k+4]=0;t.buttons[k+65]=2;t.buttons[k+69]=0;
        }
    }
    if(std::getenv("MM_UNIFIED_TABS")){
        assert(t.end>=1205);
        t.buttons.erase(t.buttons.lower_bound(665),t.buttons.end());
        t.touches.erase(t.touches.lower_bound(665),t.touches.end());
        t.stick.erase(t.stick.lower_bound(665),t.stick.end());
        t.buttons[665]=8;t.buttons[669]=0;
    }else if(std::getenv("MM_PAGE_TEST")){
        assert(!std::getenv("MM_ORBIT_TEST") && !std::getenv("MM_SHORTCUT_TEST"));
        t.buttons.erase(t.buttons.lower_bound(665),t.buttons.end());
        t.touches.erase(t.touches.lower_bound(665),t.touches.end());
        t.stick.erase(t.stick.lower_bound(665),t.stick.end());
        // Start must open Items with no synthetic contact from the test.
        t.buttons[665]=8;t.buttons[669]=0;
        t.buttons[715]=512;t.buttons[719]=0;
        // L, R, R, R, zoom, L, L, L, close. Cross both outer boundaries
        // twice and check the real game's page on every switch.
        constexpr U presses[]={512,256,256,256,1024,512,512,512,2,8,8,0,512,256,2,8};
        t.buttons[1815]=2;t.buttons[1819]=0;
        // Recall Gear, close, select a mask with A, use L, then return
        // to Masks, close and verify the remembered page changed.
        t.touches[1315]=touchSample(107,224,true);t.touches[1319]=0;
        t.buttons[1348]=1;t.buttons[1352]=0;
        for(U i=0;i<std::size(presses);++i){
            const U k=765+i*50;
            t.buttons[k]=presses[i];t.buttons[k+4]=0;
        }
    }
    auto app=openSession(argv[1],Test::verify,&t);
    if(std::string(argv[5])=="reject")return app?2:0;
    if(!app)return 3;
    app->owner=&t;app->present=Test::present;
    if(getenv("MM_PACE_CHECK"))app->waitDisplay=[](Platform& p){
        auto& t=*static_cast<Test*>(p.owner);
        ++t.pulses;
        if(sessionHiddenPulse(p)){
            assert(t.hidden && ++t.burst<=2);
            ++t.skips;
            printf("Fast %u %u\n",t.frame,t.burst);
        }
        // Count waits at the same call boundary as Android. Do not impose a
        // particular phone's refresh rate on a CPU-only host.
        return !p.cancelled;
    };
    app->pump=[](Platform& p){++static_cast<Test*>(p.owner)->pumps;return !p.cancelled;};
    assert(sessionScene(*app).data && sessionScene(*app).data!=app->assets.data);
    app->epoch=Platform::Clock::now();
    MM3D::CameraDistance::form_percent[1]=-17;
    MM3D::CameraDistance::form_percent[2]=-17;
    if(std::getenv("MM_DEK_CAMERA_TEST")){
        MM3D::CameraDistance::multiplier=1.15f;
        MM3D::CameraResponse::Apply({1.25f,.1f,.25f});
    }
    if(getenv("MM_RUMBLE_TEST"))MM3D::Rumble::enabled=true;
    if(getenv("MM_TIME_TEST") || getenv("MM_CYCLE_RELOAD") || std::getenv("MM_OWL_TEST") || std::getenv("MM_RESUME_TEST"))MM3D::ClassicSaving::enabled=true;
    RequestName name=nullptr;
    if(getenv("MM_EMPTY_SLOT")){
        // The new, private test directory has no existing save. Use the
        // same name dialog return path as the Android activity.
        name=[](Platform& p,std::string& result){
            auto& test=*static_cast<Test*>(p.owner);
            assert(test.nameFrames && !test.appletReturned);
            test.display.invalidate();
            test.appletReturned=true;
            result="Test";
            puts("Name accepted");
            return true;
        };
        t.buttons.clear();t.touches.clear();t.stick.clear();
        for(auto tick:{35,115,256,350}){
            t.buttons[tick]=tick<200?8:1;t.buttons[tick+4]=0;
        }
        // No accessory response. The virtual second stick is always present.
    }
    Status rc=playSession(*app,name);
    if(getenv("MM_PACE_CHECK"))printf("Waits %u bypassed %u\n",t.pulses,t.skips);
    if(rc==ok && (getenv("MM_OWL_TEST") || getenv("MM_RESUME_TEST"))){
        bool suspend=getenv("MM_OWL_TEST");
        ClassicStore store{0,app->saves};
        ClassicStore::Bytes state,slot;
        assert(store.load(state) && store.native(slot));
        assert(state.size()==4+(1+suspend)*store.size);
        assert(store.same(slot,ClassicStore::View(state).last(store.size)));
        assert(suspend==app->titleRequested && !app->emergency.recoveries);
        printf("Classic slot 0 verified, title request=%d bytes=%zu frame=%u\n",suspend,state.size(),unsigned(t.frame));
        if(suspend)return 0;
    }
    if(rc!=ok && getenv("MM_CALL_TRACE")){
        const auto& regs=app->main.r;
        printf("Stopped registers");
        for(U i=0;i<15;++i)printf(" r%u=%x",i,regs[i]);
        printf("\n");
        for(U i=0;i<1024 && app->ram.at(regs[13]+i,4);i+=4){
            U w=app->ram.get(regs[13]+i);
            if(w>=0x100004 && w<0x620000 && !(w&3))
                printf("Return candidate sp+%x=%x previous=%x\n",i,w,app->ram.get(w-4));
        }
    }
    std::cerr<<"Stopped rc="<<rc<<" frames="<<t.frame<<" pumps="<<t.pumps<<" pc="<<std::hex<<app->main.fault_pc
             <<" svc="<<app->main.svc<<" reason="<<app->reason<<" recoveries="<<app->emergency.recoveries<<std::endl;
    return rc!=ok || t.frame!=t.end || t.pumps<t.end || app->emergency.recoveries;
}
