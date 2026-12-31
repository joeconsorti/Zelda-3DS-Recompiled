// SPDX-License-Identifier: GPL-2.0-or-later
#include "backend.hpp"
#include "app_icon.hpp"
#include "fullscreen.hpp"
#include <sstream>
#include "scene_batch.hpp"
#include <cstdio>
#include <xinput.h>
#include "mouse.h"
#include "sound.hpp"
#include <openssl/sha.h>
#include "name.hpp"
#include <fstream>
#include <filesystem>
#include "port/platform.hpp"
#include "port/render/device.hpp"
#include "port/render/item_rings.hpp"
#ifdef TERMINA_BOOT
#include "fresh_bindings.hpp"
#include "display_start.hpp"
#include "mm_session.hpp"
#include "mm_overlay.hpp"
#include "mm_atlas.hpp"
#include "mm_map_owl.hpp"
#include "mm_inventory_skin.hpp"
#include "mm_hd.hpp"
#else
#include "offline/module.hpp"
#include "port/plus_presentation.hpp"
#include "oot3d/orbit_camera.h"
#endif
namespace saria {
static thread_local win64::Program* program;
static thread_local const char* initial;
extern "C" bool saria_initialize(unsigned char* ram,U size){
    if(!initial||size<4567040)return false;
    std::memcpy(ram,initial,4567040);return true;
}
extern "C" Status saria_start(Context* c,U pc){
#ifndef TERMINA_BOOT
    c->scheduled=!c->service;
    c->svc=0;
#endif
    return program->run(*c,pc);
}
}
using namespace saria;
using namespace saria::port;
#include "heartbeat.hpp"

static DWORD windowThread;
extern "C" void winPumpPipeline(){
    if(GetCurrentThreadId()!=windowThread)return;
    MSG msg;
    while(PeekMessageW(&msg,nullptr,0,0,PM_REMOVE)){
        if(msg.message==WM_QUIT){PostQuitMessage(int(msg.wParam));break;}
        TranslateMessage(&msg);DispatchMessageW(&msg);
    }
    beat.pump=GetTickCount64();
}

// Keep Win32 dispatch on the window owner while the driver builds a new
// pipeline. Wait for completion before any referenced state can be reused.
extern "C" VkResult winPipeline(VkDevice device,VkPipelineCache cache,VkGraphicsPipelineCreateInfo info,
                               VkPipeline* out,const char* pass,uint32_t id){
    ++beat.pipelineJobs;beat.compiling=pass;beat.pipelineId=id;
    auto start=GetTickCount64();
    if(beat.vendor==0x8086)info.flags|=VK_PIPELINE_CREATE_DISABLE_OPTIMIZATION_BIT;
    auto build=[&]{return vkCreateGraphicsPipelines(device,cache,1,&info,nullptr,out);};
    VkResult result;
    if(pcCompilerWorker || GetCurrentThreadId()!=windowThread)result=build();
    else try{
        auto job=std::async(std::launch::async,build);
        while(job.wait_for(std::chrono::milliseconds(12))!=std::future_status::ready){
            winPumpPipeline();
        }
        result=job.get();
    }catch(const std::system_error&){result=build();}
    U ms=U(GetTickCount64()-start);
    if(getenv("PORT_TRACE_GPU"))fprintf(stderr,"frame %u %s %u %u ms status=%d\n",beat.frames.load(),pass,id,ms,int(result));
    auto old=beat.longestMs.load();
    while(old<ms && !beat.longestMs.compare_exchange_weak(old,ms)){}
    --beat.pipelineJobs;++beat.pipelineCount;
    return result;
}
#include "preferences.hpp"
#include "oot3d/hud_layout.h"
#ifndef TERMINA_BOOT
#include "port/plus_pointer.hpp"
#include "port/textures.hpp"
#include "port/render/pause_art.hpp"
#include "oot3d/dpad_assets.h"
#endif
#include "tuning.hpp"
#include "sensors.hpp"
#include "display.hpp"
namespace {
thread_local std::string sessionReport;
#ifdef TERMINA_BOOT
InventorySkin panels{DekText::mapTitle};
#endif
struct Desktop {
    desktop::AppIcons icons;
    desktop::Fullscreen fullscreen;
    HWND window{};
    int wheel{};
    WORD motor{};
    DWORD monitorAt{},lastGame{},lastDisplay{},lastInterpolated{};
    void vibration(WORD value){
        if(motor!=value){
            XINPUT_VIBRATION cmd{value,WORD(value/2)};
            XInputSetState(0,&cmd);motor=value;
        }
    }
    static constexpr const wchar_t* gameTitle=desktop::moon?
        L"Majora’s Mask 3D Recompiled   |   F2 Settings":L"Ocarina of Time 3D Recompiled   |   F2 Settings";
    #include "status.inc.hpp"
    bool active{},closing{},cameraMode=true;
    U frames{},limit{},captureWidth{},captureHeight{};
    int dx{},dy{};
    bool drawer{},padCombo{},suppressButtons{};
    desktop::Options options;
    bool promotedMouse=false;
    desktop::ChartPress chartPress;
    POINT chartPrevious{};
    Wide soundTick{};
    float fractionX{},fractionY{};
    desktop::Sound sound;
    HCURSOR pointer{};
    ULONGLONG nextPadCheck{};
    bool timerActive{};
    bool overClient(POINT& p)const{
        RECT r{};
        return active && window && GetCursorPos(&p) && WindowFromPoint(p)==window &&
               ScreenToClient(window,&p) && GetClientRect(window,&r) && PtInRect(&r,p);
    }
    std::unique_ptr<Device> gpu;
    Screen screen;
    FrameTimer gameTimer;
#ifdef TERMINA_BOOT
    desktop::MmCadence cadence;
#endif
    bool test{},skipGpu{},benchmark{};
    std::chrono::steady_clock::time_point benchmarkStart;
    std::vector<long long> frameTimes;
    void benchmarkFrame(){
        using namespace std::chrono;
        auto now=steady_clock::now();
        frameTimes.push_back(duration_cast<microseconds>(now-benchmarkStart).count());
        benchmarkStart=now;
        if(frames!=limit)return;
        fprintf(stderr,"CPU_FRAME_US");
        for(auto t:frameTimes)fprintf(stderr," %lld",t);
        fprintf(stderr,"\n");
    }
    void finish(){vibration(0);screen.stop();sound.close();}
    struct Guard {Desktop& owner;~Guard(){owner.finish();}};
    std::chrono::steady_clock::time_point next{};
#ifdef TERMINA_BOOT
    using AtlasDisplay=int(*)(HWND,const int*,const int*,const int*,int,bool,unsigned,const desktop::Gesture*);
    AtlasDisplay atlas{};
    MapOwl::Pixels owl{};
    bool haveOwl{},decodingAttempted{},refreshAtlas{},atlasOpen{},atlasFailed{};
    U command{},mapKeys{};
    MmOverlay::Layout hud;
    InventorySkin& inventory=panels;
    bool questLayout{};
    DekText text;
    desktop::Sensors sensors;
    bool inMenu{};
    #include "menu_input.inc.hpp"
#endif
    void updateHUD(int width,int height){
        if(width<=0||height<=0)return;
        float span=options[desktop::k_expand]?Device::gameSpan(width,height,true):
                   240.f*16/9;
        OOT3D::HUD::nativeSpan.store(span,std::memory_order_relaxed);
    }
    bool locked{},playing{},lastPad{};
    desktop::ResumeMouse resumeMouse;
    void captureMouse(bool enable,bool reposition=false){
        enable=enable&&window&&active&&GetForegroundWindow()==window&&!IsIconic(window);
        if(enable==locked&&!reposition)return;
        RECT area{};
        if(enable&&GetClientRect(window,&area)&&area.right>0&&area.bottom>0){
            MapWindowPoints(window,nullptr,reinterpret_cast<POINT*>(&area),2);
            if(ClipCursor(&area)){locked=true;SetCursor(nullptr);return;}
        }
        if(locked){
            ClipCursor(nullptr);locked=false;
            SetCursor(pointer);dx=dy=0;fractionX=fractionY=0;
        }
    }
    static LRESULT CALLBACK procedure(HWND w,UINT m,WPARAM k,LPARAM v){
        auto self=(Desktop*)GetWindowLongPtrW(w,GWLP_USERDATA);
        if(m==WM_NCCREATE){
            self=(Desktop*)((CREATESTRUCTW*)v)->lpCreateParams;
            SetWindowLongPtrW(w,GWLP_USERDATA,(LONG_PTR)self);
        }
        if(m!=WM_LBUTTONDOWN&&m!=WM_RBUTTONDOWN&&desktop::ignoreContact(m,k))return 0;
        if(self)switch(m){
        case WM_APP+77:self->actionBar=int(k);return 0;
        case WM_CLOSE:self->closing=true;return 0;
        case WM_SETFOCUS:beat.focused=true;self->active=true;break;
        case WM_MOVE:if(self->locked)self->captureMouse(true,true);self->monitorAt=0;break;
        case WM_DPICHANGED:self->icons.apply(w,LOWORD(k));break;
        case WM_SIZE:if(self->locked)self->captureMouse(k!=SIZE_MINIMIZED,true);self->monitorAt=0;self->updateHUD(LOWORD(v),HIWORD(v));beat.width=LOWORD(v);beat.height=HIWORD(v);self->screen.resize=true;break;
        case WM_DISPLAYCHANGE:case WM_EXITSIZEMOVE:self->screen.monitor(w);break;
        case WM_SYSCOMMAND:if((k&0xfff0)==0x1020){self->drawer=true;return 0;}break;
        case WM_LBUTTONDOWN:case WM_RBUTTONDOWN:
            self->promotedMouse=desktop::ignoreContact(m,k);
            if(self->promotedMouse)return 0;
            break;
        case WM_LBUTTONUP:case WM_RBUTTONUP:self->promotedMouse=false;break;
        case WM_MOUSEWHEEL:self->wheel+=GET_WHEEL_DELTA_WPARAM(k);return 0;
        case WM_CANCELMODE:case WM_ENTERSIZEMOVE:case WM_DESTROY:
            self->captureMouse(false);break;
        case WM_KILLFOCUS:
            self->resumeMouse={};
            self->captureMouse(false);
#ifdef TERMINA_BOOT
            self->sensors.pause();
#endif
            self->promotedMouse=false;self->chartPress={};self->vibration(0);beat.focused=false;self->active=false;self->dx=self->dy=0;break;
        case WM_SETCURSOR:
            if(LOWORD(v)==HTCLIENT){SetCursor(self->locked?nullptr:self->pointer);return TRUE;}
            break;
        case WM_KEYDOWN:
            if(k==VK_F11){
                if(!(v&(1u<<30))){self->fullscreen.toggle(w);self->screen.monitor(w);}
                return 0;
            }
            if(k==VK_ESCAPE||k==VK_OEM_3||k==VK_F2)self->captureMouse(false);
            if(k==VK_F2&&!(v&(1u<<30))){self->drawer=true;return 0;}
            if(k==VK_F1&&!(v&(1u<<30))){self->cameraMode=!self->cameraMode;if(!self->cameraMode)self->captureMouse(false);self->dx=self->dy=0;}
            break;
        case WM_INPUT:{
            RAWINPUT r{};UINT size=sizeof(r);
            POINT pos{};
            if(self->cameraMode && (self->locked||self->overClient(pos)) &&
               GetRawInputData((HRAWINPUT)v,RID_INPUT,&r,&size,sizeof(RAWINPUTHEADER))==sizeof(r)
               &&r.header.dwType==RIM_TYPEMOUSE && !(r.data.mouse.usFlags&MOUSE_MOVE_ABSOLUTE)){
                self->dx+=r.data.mouse.lLastX;self->dy+=r.data.mouse.lLastY;
            }
            break;
        }}
        return DefWindowProcW(w,m,k,v);
    }
    ~Desktop(){
        captureMouse(false);
        finish();gpu.reset();
#ifdef TERMINA_BOOT
        if(atlas)atlas(nullptr,nullptr,nullptr,nullptr,0,false,0,nullptr);
#endif
        if(bar)bar(nullptr,-1,nullptr,nullptr);
        if(window)DestroyWindow(window);
        if(timerActive)timeEndPeriod(1);
    }
    void configure(Platform& app){
        using Labels=ItemRings::Bindings;
        for(bool pad:{false,true}){
            ItemRings::Captions text{};
            constexpr int actions[]={12,10,11,13,0,1};
            auto key=[&](int i){
                int k=options.binding(pad,i);
                if(pad){
                    const char* labels[]={"A","B","SEL","ST","DR","DL","DU","DD","RB","LB","X","Y","LT","RT","R3"};
                    for(int n=0;n<15;++n)if(k==desktop::BindingMap::pads[n])return std::string(labels[n]);
                    return std::string("L3");
                }
                if(k==VK_LBUTTON)return std::string("LMB");
                if(k==VK_RBUTTON)return std::string("RMB");
                if(k==VK_MBUTTON)return std::string("MMB");
                if(k==VK_XBUTTON1||k==VK_XBUTTON2)return std::string(k==VK_XBUTTON1?"M4":"M5");
                if(k==VK_OEM_3)return std::string("GRV");
                std::string out;
                for(auto c:desktop::BindingMap::display(false,k)){
                    if(c>='a'&&c<='z')c-=32;
                    if((c>='A'&&c<='Z')||(c>='0'&&c<='9'))out+=char(c);
                    if(out.size()==4)break;
                }
                return out.empty()?"K"+std::to_string(k):out;
            };
            for(int i=0;i<6;++i){
                int n=actions[i];
                if(!pad&&i==5 && !options.mapping.custom[0][1])n=21;
                auto label=pad&&desktop::moon&&(i==0||i==3)?key(13)+"+"+key(i==0?10:11):key(n);
                std::snprintf(text[i].data(),8,"%.6s",label.c_str());
            }
            ItemRings::setLabels(pad?Labels::Pad:Labels::Keyboard,text);
            ItemRings::setLabels(pad?Labels::ShoulderSwap:Labels::MouseSwapped,text);
        }
        using namespace desktop;
        desktopTuning(app,options);
        if(window){
            bar=(Bar)GetProcAddress(GetModuleHandleW(nullptr),"displayBar");

            RECT bounds{};GetClientRect(window,&bounds);updateHUD(bounds.right,bounds.bottom);
        }
        if(window)SetWindowTextW(window,gameTitle);
        monitorAt=0;
#ifdef TERMINA_BOOT
        if(window)sensors.start();
        if(window)atlas=(AtlasDisplay)GetProcAddress(GetModuleHandleW(nullptr),"displayAtlas");
        refreshAtlas=true;
        hud.atlas=options[k_atlas];
        hud.vanilla=options[k_buttonStyle]==2;
        hud.actions=options[k_actionPrompts]!=0;
        hud.setMap(options[k_mapSize],options[k_minimap]?options[k_mapOpacity]:0);
#else
        OOT3D::HUD::vanillaButtons.store(options[k_buttonStyle]==2,std::memory_order_relaxed);
        OOT3D::HUD::actionPrompts.store(options[k_actionPrompts]!=0,std::memory_order_relaxed);
        OOT3D::Rumble::running=true;
#endif
        app.audio.mixer.setOutputLevel(options[k_mute]?0.f:options[k_volume]*.01f);
#ifndef TERMINA_BOOT
        app.audio.mixer.setEchoLevel(options[k_echoVolume]*.01f);
#endif
    }
    void graphics(Platform& app){
        if(!skipGpu){
            gpu=std::make_unique<Device>();
            beat.stage="vulkan-init";
            gpu->progress=&beat.step;
            gpu->renderLog=&beat.events;
#ifndef TERMINA_BOOT
            gpu->view=Device::View::Game;
            gpu->widescreen=true;
#endif
            U testWidth=0;
            if(test){
                // Offscreen regression checks use a 3x grid at the requested aspect.
                if(auto arg=getenv("PORT_COMPARE_WIDTH")){
                    testWidth=std::clamp(std::atoi(arg),960,2560);
                    options.v[desktop::k_expand]=1;
                    updateHUD(testWidth,720);
                }
#ifdef TERMINA_BOOT
                captureWidth=testWidth?testWidth:getenv("PORT_HD")?1280:854;
                captureHeight=(testWidth||getenv("PORT_HD"))?720:480;
                gpu->readbackSize(captureWidth,captureHeight);
#else
                gpu->captureSize(testWidth?testWidth/3.f:240.f*16/9,(testWidth||getenv("PORT_HD"))?3:2);
                captureWidth=gpu->outputSize().width;captureHeight=gpu->outputSize().height;
#endif
            }
            using namespace desktop;
            desktopPicture(*gpu,options);
            if(!window){gpu->expand=testWidth!=0;gpu->resolution=0;}
            gpu->pipelineStore.path="../win64-vulkan.cache";
            const bool initialized=gpu->init(window,UINT32_MAX,true);
            if(!initialized)throw std::runtime_error("Vulkan 1.1 initialization failed");
            beat.cacheBytes=gpu->loadedBytes;
            beat.stage="bind-assets";
#ifdef TERMINA_BOOT
            gpu->bindPack(sessionScene(app),&app.mods);
#else
            gpu->bindPack(app.assets,&app.mods);
#endif
            if(window)screen.run(*gpu,window,options[desktop::k_interp]);
        }
    }
    void start(Platform& app){
        if(auto n=getenv("PORT_TEST_FRAMES"))limit=std::strtoul(n,nullptr,10);
        test=limit && !getenv("PORT_WINDOW");
        skipGpu=test&&getenv("PORT_CPU_ONLY");
        timerActive=timeBeginPeriod(1)==TIMERR_NOERROR;
        beat.stage="create-window";
        if(!test){
            SetProcessDPIAware();windowThread=GetCurrentThreadId();
            WNDCLASSW wc{};wc.hInstance=GetModuleHandleW(nullptr);wc.lpfnWndProc=procedure;
            wc.lpszClassName=L"Recompiled";pointer=(HCURSOR)LoadImageW(wc.hInstance,MAKEINTRESOURCEW(101),IMAGE_CURSOR,
                GetSystemMetrics(SM_CXCURSOR),GetSystemMetrics(SM_CYCURSOR),LR_SHARED);
            if(!pointer)pointer=LoadCursor(nullptr,IDC_ARROW);
            wc.hCursor=pointer;wc.hIcon=desktop::AppIcons::classIcon();
            RegisterClassW(&wc);
            auto style=WS_OVERLAPPEDWINDOW;
            int width=std::min(1280,std::min(GetSystemMetrics(SM_CXSCREEN)-64,(GetSystemMetrics(SM_CYSCREEN)-100)*16/9));
            RECT rc{0,0,width,width*9/16};AdjustWindowRect(&rc,style,FALSE);
            window=CreateWindowW(wc.lpszClassName,gameTitle,
                style,CW_USEDEFAULT,CW_USEDEFAULT,rc.right-rc.left,rc.bottom-rc.top,nullptr,nullptr,wc.hInstance,this);
            if(!window)throw std::runtime_error("Window creation failed");
            icons.apply(window);
            RAWINPUTDEVICE mouse{1,2,0,window};
            if(!RegisterRawInputDevices(&mouse,1,sizeof(mouse)))throw std::runtime_error("Mouse registration failed");
            AppendMenuW(GetSystemMenu(window,FALSE),MF_STRING,0x1020,L"Settings\tF2");
            ShowWindow(window,SW_SHOW);UpdateWindow(window);screen.resize=false;
            beat.stage="audio-open";
            sound.open();
            beat.sound=sound.available();
        }
        // Match Android's session locale. Opening settings mid-session
        // must not change the language of an already loaded resource pack.
        auto locale=PRIMARYLANGID(GetUserDefaultUILanguage());
        app.language=locale==LANG_FRENCH?2:locale==LANG_SPANISH?5:1;
#ifdef TERMINA_BOOT
        if(int explicitChoice=options[desktop::k_gameLanguage])
            app.language=explicitChoice==3?5:explicitChoice;
#endif
        configure(app);
        graphics(app);
#ifndef TERMINA_BOOT
        using Paper=hyrule::Paper;
        using Load=bool(*)(U*,int,int);
        auto load=(Load)GetProcAddress(GetModuleHandleW(nullptr),"loadPaper");
        if(load&&!hyrule::artwork.load()){
            std::vector<U> pixels(Paper::width*Paper::height);
            if(load(pixels.data(),Paper::width,Paper::height))
                hyrule::artwork.store(Paper::decode([&](int pos,U* dest,int count){
                    std::copy_n(pixels.data()+pos,count,dest);return true;
                }));
        }
        sound.start(app.audio.mixer);
#endif
        // Test harness only. Never touch VBlank or audio timing in a window.
        benchmark=skipGpu && getenv("PORT_BENCHMARK");
        if(benchmark){
            app.waitDisplay=[](Platform&){return true;};
            frameTimes.reserve(std::min<U>(limit,100000));
            benchmarkStart=std::chrono::steady_clock::now();
        }
        fprintf(stderr,"Live session initialized\n");
        program->diagnostics=&beat.events;
        beat.stage="game-loop";
        app.owner=this;
        if(window)app.waitDisplay=[](Platform& p){
            constexpr auto tick=std::chrono::nanoseconds(16666667);
            auto now=Platform::Clock::now();
#ifdef TERMINA_BOOT
            auto& cadence=static_cast<Desktop*>(p.owner)->cadence;
            p.nextDisplay=cadence.deadline(p.nextDisplay,now,tick);
#else
            if(now>p.nextDisplay+tick)p.nextDisplay=now;
#endif
            static_cast<Desktop*>(p.owner)->gameTimer.until(p.nextDisplay);
#ifdef TERMINA_BOOT
            beat.timing.waited(Platform::Clock::now()-now);
#endif
            p.nextDisplay+=tick;
            return !p.cancelled;
        };
        app.pump=[](Platform& p){return static_cast<Desktop*>(p.owner)->poll(p);};
        app.present=[](Platform& p,const Frame&){return static_cast<Desktop*>(p.owner)->present(p);};
    }
    void settings(Platform& app){
        drawer=false;dx=dy=0;
        using Open=void(*)(HWND);
        auto open=(Open)GetProcAddress(GetModuleHandleW(nullptr),"openSettings");
        if(!open || !window)return;
        beat.stage="settings";
        vibration(0);sound.suspend(true);screen.stop();
        chartPress={};
#ifdef TERMINA_BOOT
        sensors.pause();
        if(atlas)atlas(window,nullptr,nullptr,nullptr,0,false,0,nullptr);
#endif
        const bool mousePlayer=!lastPad;
        hideBar();open(window);
        // Do not let dialog movement, button releases or a stale orbit target
        // become the first camera sample after the modal message loop.
        dx=dy=wheel=0;fractionX=fractionY=0;desktop::mouse={};
        drawer=false;suppressButtons=true;promotedMouse=false;
        active=window==GetFocus() && window==GetForegroundWindow();
        beat.focused=active;
        resumeMouse.closed(mousePlayer,cameraMode);
        auto before=options;options=desktop::Options();configure(app);
        bool change=false;
        for(int i=0;i<desktop::OptionCount;++i)
            if(desktop::rows[i].tab==1 || i==desktop::k_enhanced || i==desktop::k_resolution || i==desktop::k_expand)
                change|=options.v[i]!=before.v[i];
        if(change){
            gpu->savePipelines();gpu.reset();
            graphics(app);
        }else screen.run(*gpu,window,options[desktop::k_interp]);
        sound.suspend(false);beat.stage="game-loop";
    }
    bool poll(Platform& app){
        beat.pump.store(GetTickCount64(),std::memory_order_relaxed);
        MSG m;
        while(PeekMessageW(&m,nullptr,0,0,PM_REMOVE)){
            if(m.message==WM_QUIT)closing=true;
            TranslateMessage(&m);DispatchMessageW(&m);
        }
        if(closing){app.cancelled=true;return false;}
        if(screen.failed){
            // One bounded retry. Keep the game, saves and input session live.
            if(beat.restarts.load() || !window){app.cancelled=true;return false;}
            ++beat.restarts;
            beat.stage="graphics-recovery";
            sound.suspend(true);
            screen.stop();
            gpu.reset();
            if(closing){app.cancelled=true;return false;}
            screen.failed=false;
            screen.resize=false;
            graphics(app);
            sound.suspend(false);
            beat.stage="game-loop";
        }
        if(actionBar>=0)toolbar(app);
        if(drawer && window){
#ifdef TERMINA_BOOT
            beat.timing.reset();
#endif
            captureMouse(false);settings(app);
        }
        if(window && IsIconic(window)){
#ifdef TERMINA_BOOT
            beat.timing.reset();
            sensors.pause();
#endif
            sound.suspend(true);screen.sleeping=true;
            beat.minimized=true;
            while(IsIconic(window)&&!closing){
                if(!PeekMessageW(&m,nullptr,0,0,PM_REMOVE))WaitMessage();
                else{TranslateMessage(&m);DispatchMessageW(&m);}
            }
            beat.minimized=false;screen.sleeping=false;sound.suspend(false);
            if(closing){app.cancelled=true;return false;}
        }
        return true;
    }
    void input(Platform& app){
        U scripted=0;
        const bool script=limit && getenv("PORT_PAD");
        if(script){
            std::ifstream f("pad");U at,keys;
            while(f>>at>>std::hex>>keys>>std::dec)if(at<=frames)scripted=keys;
        }
        const bool moves=script&&getenv("PORT_MOVE");
        const bool outside=script&&getenv("PORT_FOREST");
        auto key=[&](int k){
            if(outside && k=='A')return frames>=600&&frames<655;
            if(outside && k=='W')return frames>=655&&frames<728;
            if(promotedMouse&&(k==VK_LBUTTON||k==VK_RBUTTON))return false;
            if(!script)return active&&bool(GetAsyncKeyState(k)&0x8000);
            if(k==VK_ESCAPE)return bool(scripted&8)||(moves&&frames>=745&&frames<749);
            if(k==VK_TAB)return bool(scripted&0x40000);
            if(k==VK_RETURN)return bool(scripted&1);
            if(k==VK_UP)return bool(scripted&64);
            return k=='W' && moves && frames>=695 && frames<732;
        };
        POINT mouse{};
        const bool inside=overClient(mouse)||locked;
        if(!inside)dx=dy=0;
        bool mapPointer=false;
#ifdef TERMINA_BOOT
        sensors.process(app,active,options[desktop::k_directGyro]);
        inMenu=app.frame.dekPage!=Frame::None;
        mapPointer=atlasOpen||inMenu;
#else
        U page=menuPage();
        mapPointer=page||hyrule::displayed.load();
#endif
        auto pressed=[&](int i){
            int code=script?desktop::BindingMap::keys[i]:options.binding(false,i);
            if(code<=VK_XBUTTON2 && (!inside||!cameraMode||mapPointer))return false;
            return key(code);
        };
        U b=0;
        float x=int(pressed(14))-int(pressed(15)),y=int(pressed(17))-int(pressed(16)),rx=0,ry=0;
        for(int i=0;i<14;i++)if(pressed(i))b|=1u<<i;
        const bool manual=playing&&options[desktop::k_jump]&&pressed(23);
        if(manual)b|=1024;
        if(pressed(19))b|=1;
        if(pressed(20)||pressed(21))b|=2;
        if(pressed(22))b|=512;
#ifdef TERMINA_BOOT
        if(pressed(12))b=(b&~4096u)|0x2400;
        if(pressed(13))b=(b&~8192u)|0x2800;
        if(pressed(24))b|=4096;
        if(pressed(25))b|=8192;
#endif
        if(pressed(18))b|=0x40000;
        if(script)b|=scripted&0x3fffu;
        XINPUT_STATE s{};
        const auto now=GetTickCount64();
        const bool connected=active && now>=nextPadCheck && XInputGetState(0,&s)==ERROR_SUCCESS;
        if(active && now>=nextPadCheck)nextPadCheck=connected?0:now+1000;
        beat.controller=connected;
        WORD power=0;
        if(connected && options[desktop::k_rumble]){
#ifdef TERMINA_BOOT
            power=MM3D::Rumble::Sample();
#else
            power=OOT3D::Rumble::Sample();
#endif
        }
        vibration(power);
        const bool keyboardInput=b||x||y||dx||dy;
        if(!connected||keyboardInput)lastPad=false;
        if(connected){
            auto& pad=s.Gamepad;
            const auto keyboard=b;b=0;
            constexpr WORD combo=XINPUT_GAMEPAD_LEFT_THUMB|XINPUT_GAMEPAD_RIGHT_THUMB;
            bool both=(pad.wButtons&combo)==combo;
            if(both&&!padCombo)drawer=true;
            padCombo=both;
            if(both)pad.wButtons&=~combo;
            int threshold=255*options[desktop::k_triggerLevel]/100;
            const int physical=pad.wButtons|(pad.bLeftTrigger>threshold?65536:0)|
                              (pad.bRightTrigger>threshold?131072:0);
            for(int i=0;i<14;i++)if(physical&options.binding(true,i))b|=1u<<i;
            if(physical&options.binding(true,14))b|=0x40000;
            const bool padButtons=b!=0;
            b|=keyboard;
            auto filter=[](float& a,float& b,int percent){
                float length=std::hypot(a,b),dead=percent*.01f;
                float gain=length<=dead?0.f:(std::min(1.f,length)-dead)/((1.f-dead)*length);
                a*=gain;b*=gain;
            };
            if(!x&&!y){
                x=pad.sThumbLX/32768.f;y=-pad.sThumbLY/32768.f;
                filter(x,y,options[desktop::k_moveZone]);
            }
            rx=pad.sThumbRX/32768.f;ry=pad.sThumbRY/32768.f;
            filter(rx,ry,options[desktop::k_lookZone]);
            if(!keyboardInput&&(padButtons||rx||ry||x||y))lastPad=true;
        }
        using Bind=ItemRings::Bindings;
        ItemRings::bindings=lastPad?(options[desktop::k_swap]?Bind::ShoulderSwap:Bind::Pad):
            (options[desktop::k_mouseSwap]?Bind::MouseSwapped:Bind::Keyboard);
        // Space has a dedicated jump binding. Do not consume keyboard slot 2
        // as a manual jump just because it shares X with the gamepad.
        const bool jump=options[desktop::k_jump] && (!pressed(10)||manual);
#ifdef TERMINA_BOOT
        MmPause::manualJump=jump;
#else
        OOT3D::GroundJump::enabled=jump;
#endif
#ifdef TERMINA_BOOT
        namespace aim=MM3D::FirstPersonAim;
        const auto aimAge=std::chrono::duration_cast<std::chrono::microseconds>(
            std::chrono::steady_clock::now().time_since_epoch()).count()-aim::last_aim_us.load();
        const bool aiming=aimAge>=0 && aimAge<150000;
#else
        PlusMemory aimMemory{app.ram};
        const bool aiming=OOT3D::Camera::FirstPersonView(aimMemory,app.ram.get(0x5043e0)+0x188);
#endif
        if(window){
            const bool gameplay=(playing||aiming)&&!mapPointer&&cameraMode&&(aiming||options[desktop::k_orbit])&&
                !drawer&&!app.frame.menu&&!app.frame.title;
            const bool padLook=rx!=0||ry!=0;
            const bool resume=resumeMouse.request(gameplay,active&&!IsIconic(window),padLook,suppressButtons);
            const bool manualLook=inside&&(locked||dx||dy||key(VK_LBUTTON)||key(VK_RBUTTON));
            captureMouse(gameplay&&!padLook&&!suppressButtons&&!(b&12)&&(resume||manualLook));
            if(locked)resumeMouse.pending=false;
            if(!locked)dx=dy=0;
        }
        if(moves && frames>=660 && frames<735){
            if(frames<690){dx=12;dy=1;}
            if(frames>=708 && frames<723)rx=-.7f;
        }

#ifndef TERMINA_BOOT
        if(outside && frames>=600 && frames%10==0){
            PlusMemory m{app.ram};
            U play=app.ram.get(0x5043e0),cam=play+0x364;
            fprintf(stderr,"frame %u allowed %d setting %x mode %x previous %d %d\n",frames,
                OOT3D::OrbitCamera::Allowed(m,cam),app.ram.get(cam+0x188),app.ram.get(cam+0x18c),desktop::mouse.x,desktop::mouse.y);
        }
        if(outside && frames>=850 && frames<890){dx=10;dy=-2;}
#endif
        U touch=b&0x40000?touchSample(160,177,true):0;
        if(suppressButtons){
            // Only wait for menu dismissal inputs, never held movement,
            // targeting or shoulder buttons.
            suppressButtons=(b&15)!=0 || touch!=0;
            b=touch=0;
        }
#ifndef TERMINA_BOOT
        bool tapped=inside&&key(VK_LBUTTON);
        POINT pos=mouse;
        if(page&&window&&hyrule::displayed.load()&&active&&!suppressButtons){
            RECT r{};GetClientRect(window,&r);
            float span=desktop::TerminaScreen::span(r.right,r.bottom,options[desktop::k_expand]);
            float unit=std::max(240.f/std::max(1L,r.bottom),span/std::max(1L,r.right));
            auto point=[&](float x,float y){return hyrule::State::logical(120.f*16/9+(x-r.right*.5f)*unit,120+(y-r.bottom*.5f)*unit,span);};
            auto to=point(pos.x,pos.y);
            if(wheel&&inside)hyrule::view.gesture(to,to,std::pow(1.25f,wheel/120.f));
            if(!inside&&key(VK_LBUTTON))chartPress={};
            // A released mouse uses client pixels, independent of raw camera input.
            bool down=tapped;
            if(down&&!chartPress.down)chartPrevious=mouse;
            tapped=chartPress.sample(down,hyrule::State::inside(to,0),false,
                                     pos,3*hyrule::State::scale(span)/unit);
            if(down&&chartPress.tracking&&chartPress.dragged){
                if(chartPrevious.x!=mouse.x||chartPrevious.y!=mouse.y)
                    hyrule::view.gesture(point(chartPrevious.x,chartPrevious.y),to,1.f);
                chartPrevious=mouse;
            }
            dx=dy=0;
        }else chartPress={};
        U shoulder=0,tab=0,point=0;
        if(page&&window&&tapped){
            RECT r{};GetClientRect(window,&r);
            int w=r.right,h=r.bottom;bool ex=options[desktop::k_expand];
            using Kind=OOT3D::AndroidPointer::Menu;
            Kind which=Kind(page&255);
            using desktop::ScreenMap;
            int coords=hyrule::displayed.load()?ScreenMap::chart(w,h,ex,pos.x,pos.y):
                which==Kind::Pause?ScreenMap::pause(w,h,ex,page&0x300,pos.x,pos.y):
                ScreenMap::menu(w,h,ex,pos.x,pos.y,which==Kind::Save);
            if(coords>=0){
                int u=coords&65535,v=coords>>16;
                shoulder=menuShoulder(page,u,v);tab=menuTab(page,u,v);
                if(!shoulder&&!tab)if(auto at=menuPointer(u,v,240.f*16/9))
                    point=touchSample(int((*at)[0]*320),int((*at)[1]*240),true);
            }else tapped=false;
        }
        // OrbitCamera already applies both controller inversion flags.
        wheel=0;
#endif
        auto scale=[&](int value,float& fraction,bool invert){
            const float v=value*(invert?-1.f:1.f)*options[desktop::k_mouseSpeed]*.01f+fraction;
            int result=int(std::round(v));fraction=v-result;return result;
        };
        dx=scale(dx,fractionX,desktop::moon && options[desktop::k_flipX]);
        dy=scale(dy,fractionY,desktop::moon && !options[desktop::k_flipY]);
#ifdef TERMINA_BOOT
        mapKeys=0;
        if(atlasOpen){
            // Consume atlas controls once. Native buttons continue to handle L/R.
            mapKeys=b&(1|2|8|240|1024|2048|4096|8192);
            if(pressed(12))mapKeys=(mapKeys&~0x3c00u)|4096;
            if(pressed(13))mapKeys=(mapKeys&~0x3c00u)|8192;
            if(std::abs(x)>.5f&&std::abs(x)>std::abs(y))mapKeys|=x>0?16:32;
            else if(std::abs(y)>.5f)mapKeys|=y>0?128:64;
            auto stick=[](float n)->U{return std::abs(n)>.18f?U(std::lround(n*127))&255:0;};
            mapKeys|=(stick(rx)<<16)|(stick(ry)<<24);
            b&=~(1|2|8|240|1024|2048|4096|8192);
            x=y=rx=ry=0;
        }
        if(command){
            unsigned action=command&255;
            if(action>=17&&action<=19){
                if(MmAtlas::mode(PlusMemory{app.ram},MmAtlas::owner(PlusMemory{app.ram}))==MmAtlas::Browse)
                    sessionMenuTab(app,action-16);
            }else b|=MmAtlas::request(PlusMemory{app.ram},command);
            command=0;
        }
        if(atlasOpen)dx=dy=0;
#endif
#ifdef TERMINA_BOOT
        menuPoint(app,mouse,!suppressButtons&&inside&&key(VK_LBUTTON),b,touch);
#else
        if(page&&window&&!touch&&!suppressButtons)
            app.controls.menuInput(padSample(b&0x3fff,x,y,0.f),page,point,tapped,shoulder,tab);
        else
#endif
        app.controls.publish(padSample(b&0x3fff,x,y,0.f),touch);
        desktop::mouse.sample(aiming?0:dx,aiming?0:dy,rx!=0||ry!=0||!locked||aiming);
#ifdef TERMINA_BOOT
        // The ordinary and magnified native aim hooks consume each mouse
        // sample once. Leave the orbit accumulator empty during aiming.
        aim::mouse_enabled=true;
        aim::mouse_sensitivity=1.f; // already scaled above
        aim::mouse.Capture(aiming && locked);
        if(aiming && locked)aim::mouse.Move(dx,-dy);
        sessionOrbit(app,options[desktop::k_orbit],
                     options[desktop::k_flipX]?-rx:rx,options[desktop::k_flipY]?ry:-ry);
#else
        AimInput::clear();
        if(aiming && locked)AimInput::move(dx,dy);
        OOT3D::OrbitCamera::stick_x=rx;OOT3D::OrbitCamera::stick_y=ry;
#endif
        dx=dy=0;
    }
    bool mistEnabled{};
#include "port/mist_capture.inc"
    bool present(Platform& app){
#ifdef TERMINA_BOOT
        cadence.presented();
        const auto composeStart=desktop::MmTiming::Clock::now();
#endif
        beat.stage="messages";
        if(!poll(app))return false;
        beat.stage="input";
        input(app);
        beat.stage="compose";
        auto& f=app.frame;
        mistEnabled=gpu && (gpu->features&Device::Mist);
        f.mist=captureMist(app);
#ifdef TERMINA_BOOT
        const PlusMemory mem{app.ram};
        auto state=MmAtlas::capture(mem,f.dekPage==Frame::Map,1);
        if(!options[desktop::k_atlas])state[MmAtlas::Screen]=0;
        int hearts=state[MmAtlas::Hearts];
        hud.twoHeartRows=hearts>160 && hearts<=320;
        hud.compact=atlas&&!atlasFailed&&state[MmAtlas::Hud]&&hearts>=48&&hearts<=320&&!(hearts%16);
        auto status=MmOverlay::compose(f,hud);
        state[MmAtlas::Hud]=int(status.compactHud);
        if(status.compactHud&&(hud.touchControls||hud.touch))state[MmAtlas::Hud]|=16;
        atlasOpen=false;
        if(atlas){
            if(state[MmAtlas::Screen]&&!decodingAttempted){
                haveOwl=MapOwl::load(app.assets,app.language,owl);
                decodingAttempted=true;
            }
            const int action=atlas(window,state.data(),options.v,haveOwl?owl.data():nullptr,wheel,refreshAtlas,mapKeys,nullptr);
            refreshAtlas=false;
            atlasOpen=action!=-2 && state[MmAtlas::Screen];
            if(action==-2 && (status.compactHud&9))atlasFailed=true;
            if(action>=0&&atlasOpen)command=(state[MmAtlas::Screen]<<8)|action;
        }
        wheel=0;
        if(InventorySkin::supported(f.dekPage)&&(f.dekPage!=Frame::Map||MmAtlas::localMap(mem))){
            int day=mem.Read(MmAtlas::save+0x14).value_or(1);
            int minutes=int((mem.Read(MmAtlas::save+0x20).value_or(0)&65535)*1440/65536);
            const bool styled=inventory.apply(f,day,minutes);
            if(styled && f.dekPage==Frame::Map)f.pauseTabs=true;
            if(styled && f.dekPage==Frame::Gear && !questLayout && mem.Read(0x5a58d4)==InventorySkin::gearLinks){
                constexpr U bytes=4*InventorySkin::gearCount;
                if(auto links=app.ram.at(InventorySkin::gearLinks,bytes)){
                    InventorySkin::placeQuestLinks({links,bytes});
                    questLayout=true;
                }
            }
        }
        playing=!atlasOpen&&!f.menu&&!f.title&&!f.dekPage &&
            (status.gameplay || (playing && MmAtlas::gameContext(mem)));
        text.apply(f);
#else
        app.stylePause();
        U play=app.ram.get(0x5043e0);
        playing=play&&app.ram.at(play,0x108)&&(app.ram.get(play+0x100)&255)==3&&!menuPage()&&!hyrule::displayed.load();
        if(!sound.available()){
            float scratch[1600];
            auto ticks=std::min<Wide>(app.displayTicks-soundTick,4);
            for(Wide i=0;i<ticks;++i)app.audio.mixer.render(scratch,800);
            soundTick=app.displayTicks;
        }
#endif
        if(!playing||f.menu||f.title)captureMouse(false);
        beat.audioFrames=sound.submitted.load();beat.audioDrops=sound.lost.load();
        ++frames;fps();
        beat.frames=frames;
        beat.lastFrame=GetTickCount64();
        beat.draws=U(f.draws.size());
        if(limit && (frames<4||frames%30==0))fprintf(stderr,"frame %u draws %zu\n",frames,f.draws.size());
        if(limit&&frames%60==0){
#ifdef TERMINA_BOOT
            fprintf(stderr,"MM page %u HUD %d title %d menu %d\n",U(f.dekPage),state[MmAtlas::Hud],int(f.title),int(f.menu));
#else
            U play=app.ram.get(0x5043e0);fprintf(stderr,"OOT play %x scene %x title %d menu %d\n",play,play&&app.ram.at(play,0x108)?app.ram.get(play+0x104)&65535:0,int(f.title),int(f.menu));
#endif
        }
        
#ifdef TERMINA_BOOT
        const bool hold=atlasOpen||sessionMenuHold(app);
        const auto handoff=desktop::MmTiming::Clock::now();
#else
        const bool hold=false;
#endif
        if(gpu && (!hold || frames==limit) && (!test||frames==limit||(getenv("PORT_STEPS")&&frames%120==0))){
            if(window){
                screen.submit(f,app.displayTicks);
            }else{
            beat.stage="render";
            if(!gpu->render(f)&&!gpu->needsSurface()){fprintf(stderr,"GPU submission failed at %u\n",frames);return false;}
            ++beat.renders;
            beat.step=Device::Step::Posted;
            if(test){
                std::ofstream shot("capture"+std::to_string(frames)+".raw",std::ios::binary);
                shot.write((char*)gpu->pixels(),captureWidth*captureHeight*4);
            }
        }
        }
        beat.stage="game-loop";
#ifdef TERMINA_BOOT
        if(window)beat.timing.finish(composeStart,handoff,desktop::MmTiming::Clock::now());
#endif
        if(benchmark)benchmarkFrame();
        if(limit&&frames>=limit){app.cancelled=true;return false;}
        return true;
    }
};

int runGame(const char* pins){
    // prepare.py keeps imported data and mods next to each isolated save bank.
    unsigned seed{};
    const auto bank=std::filesystem::current_path().filename().wstring();
    if(bank.starts_with(L"random-")){
        if(bank.size()<8 || bank.size()>16 || bank.find_first_not_of(L"0123456789",7)!=bank.npos)
            throw std::runtime_error("Invalid randomizer folder");
        seed=unsigned(std::stoul(bank.substr(7)));
        if(!seed)throw std::runtime_error("Invalid randomizer seed");
    }
    auto d=std::make_unique<Desktop>();
#ifdef TERMINA_BOOT
    auto app=openSession(".",[](void* raw,const char* name,const void* data,size_t bytes){
        constexpr const char* files[]{"entries.bin","arm64.bin","initial.bin","thumb.txt"};
        unsigned char digest[32];
        for(size_t i=0;i<4;i++)if(!strcmp(files[i],name))
            return SHA256(static_cast<const unsigned char*>(data),bytes,digest) &&
                   !memcmp(digest,static_cast<const char*>(raw)+32*i,32);
        return false;
    },const_cast<char*>(pins),seed);
    if(!app)throw std::runtime_error("Session load failed");
    Desktop::Guard guard{*d};
    d->start(*app);
    auto status=playSession(*app,[](Platform& p,std::string& name){
        beat.stage="name-dialog";
        auto* host=static_cast<Desktop*>(p.owner);
        host->captureMouse(false);
        host->screen.beginNameEntry();
        name=desktop::playerName(host->window);
        host->dx=host->dy=0;
        beat.stage="game-loop";
        return true;
    });
#else
    auto app=std::make_unique<Platform>();
    int fd=_open("../data/assets.pack",O_RDONLY|O_BINARY);
    auto bytes=_filelengthi64(fd);
    auto pack=mmap(nullptr,bytes,PROT_READ,MAP_PRIVATE,fd,0);_close(fd);
    if(pack==MAP_FAILED||!saria_open_assets(&app->assets,pack,bytes)||!app->saves.openDirectory(".")||!app->initialize())
        throw std::runtime_error("Game load failed");
    app->mods.mount(".",app->assets,app->assets,false);
    app->mods.shuffle.init(app->assets,false,seed);
    Desktop::Guard guard{*d};
    d->start(*app);
    app->epoch=Platform::Clock::now();
    auto status=app->run(app->main,Memory::base,~Wide{});
#endif
    d->finish();
    beat.stage="graphics-shutdown";
    if(d->gpu && beat.pipelineCount)d->gpu->savePipelines();
    d->gpu.reset();
    beat.stage="audio-shutdown";
    if(!d->closing && !(d->limit&&d->frames>=d->limit))fprintf(stderr,"End status %u at %08x service %x target %x LR %x frames %u (%s)\n",U(status),app->main.fault_pc,app->main.svc,app->main.missing_target,app->main.r[14],d->frames,app->reason);
    app->audio.close();
    const bool ok=!d->screen.failed && (d->closing||(d->limit&&d->frames>=d->limit)||app->exitRequested);
    char summary[512];
    if(ok)snprintf(summary,sizeof summary,"Closed normally after %u frames",d->frames);
    else if(d->screen.failed)snprintf(summary,sizeof summary,"Graphics submission failed after %u frames",d->frames);
    else snprintf(summary,sizeof summary,"Game stopped after %u frames at %08x (%s), status %u, service %x, target %x",
        d->frames,app->main.fault_pc,app->reason,U(status),app->main.svc,app->main.missing_target);
    sessionReport=std::string(summary)+"\n"+app->renderLog.snapshot()+beat.events.snapshot();
    beat.stage=ok?"closing":"session-failed";
    return ok;
}
}
void desktop::audio(void* owner,const float* samples){
    if(owner)static_cast<Desktop*>(owner)->sound.push(samples);
}
extern "C" __declspec(dllexport) int play(const char* image,size_t bytes,const char* compiled,
                                           size_t size,const char* mapping,const char* pins) try {
    sessionReport="Game input validation failed.";
#ifdef TERMINA_BOOT
    if(!pins||bytes!=5967872 || size!=5396932)return 0;
#else
    if(bytes!=4567040 || size!=3971496)return 0;
#endif
    std::vector<U> text(size/4);
    std::memcpy(text.data(),compiled,size);
    beat.stage="compile-game";
    win64::plan.assign(text.size(),{});
    std::unordered_map<U,U> redirects;
    U literals=0;
#ifdef TERMINA_BOOT
    std::istringstream input(mapping);
    U a,b;
    while(input>>a>>b){
        if(!(a&1) || a>=0x1000000 || (b&3) || b<0x61cfb4 ||
           (b-phone::base)/4>=text.size() || !redirects.emplace(a,b).second)return 0;
    }
    if(!input.eof() || redirects.empty())return 0;
    phone::GameOptions opts{};
    opts.flat_image=true;
    opts.flat_literal_count=&literals;
    opts.native_import=port::freshLookup;
    opts.uniform_import=port::SetUniforms;
    opts.native_site=port::freshSite;
    opts.redirect_site=port::freshRedirect;
    port::nativeDisplay(text);
    auto module=phone::compile_game(text,opts);
#else
    U linked=0;
    auto module=buildModule(text,literals,linked);
#endif
    beat.stage="link-x64";
    win64::Program program(text,module,redirects);
    std::printf("Win64, %u mapped slots, %llu native bytes\n",module.count,
                (unsigned long long)program.bytes());
    if(module.count !=
#ifdef TERMINA_BOOT
        1321531u
#else
        976294u
#endif
    )return 0;
    saria::program=&program;
    saria::initial=image;
    beat.stage="load-session";
    return runGame(pins);
} catch(const std::exception& e){sessionReport=e.what();fprintf(stderr,"Launch failed %s\n",e.what());return 0;}

extern "C" __declspec(dllexport) const char* report(){return sessionReport.c_str();}
#ifdef TERMINA_BOOT
extern "C" __declspec(dllexport) int panel(U page,const char* bytes,size_t length) try {
    if(!bytes || length!=InventorySkin::width*InventorySkin::height*4 || !InventorySkin::supported(page))return 0;
    panels.install(page,{reinterpret_cast<const int32_t*>(bytes),length/4});
    return 1;
}catch(...){return 0;}
#endif
