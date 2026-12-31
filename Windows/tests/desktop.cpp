// SPDX-License-Identifier: GPL-2.0-or-later
// Link with the same RCDATA resources and import libraries as the launcher.
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <cassert>
#include <vector>
#include "menu.hpp"
#include "artwork.hpp"
#include "status_bar.hpp"
using namespace desktop;
int main(){
    Gdi gdi;
    Options cfg;
    for(int i=0;i<OptionCount;i++){
        assert(rows[i].base>=rows[i].low&&rows[i].base<=rows[i].high);
        cfg.v[i]=rows[i].base;
        for(int j=0;j<i;++j)assert(wcscmp(rows[i].key,rows[j].key));
    }
    assert(cfg[k_interp]==1&&cfg[k_fxaa]==0&&cfg[k_textboxSize]==80);
    HWND game=CreateWindowW(L"STATIC",L"Fixture",WS_POPUP,0,0,960,540,nullptr,nullptr,GetModuleHandle(nullptr),nullptr);
    assert(game);
    static_assert(rows[k_fov].low==(moon?45:52)&&rows[k_fov].high==(moon?70:77));
    for(auto dim:{POINT{1280,720},POINT{960,720},POINT{1680,720},POINT{720,1280},
                  POINT{720,720},POINT{1152,720},POINT{1440,720},POINT{2560,720}}){
        int w=dim.x,h=dim.y;
        for(bool expand:{true,false}){
            float span=TerminaScreen::span(w,h,expand);
            assert(span>=320&&span<=240.f*32/9);
            float fit=TerminaScreen::fit(w,h,expand,TerminaScreen::GEAR);
            assert(fit>0&&span*fit<=w+.01f&&240*fit<=h+.01f);
            for(auto index:{0,1,2,3})
                assert(TerminaScreen::tabAt(index*136+68,32)==TerminaScreen::GEAR+index);
            int center=ScreenMap::chart(w,h,expand,w/2,h/2);
            assert((center&65535)==213&&(center>>16)==120);
            for(bool save:{true,false}){
                int m=ScreenMap::menu(w,h,expand,w/2,h/2,save);
                assert(m==center);
                assert(ScreenMap::menu(w,h,expand,-1,-1,save)==-1);
            }
            if(w<h)assert(ScreenMap::pause(w,h,expand,true,w/2,0)==-1);
        }
        auto lower=ScreenMap::lower(w,h,false,true,w/2,h/2);
        assert(std::abs((lower&65535)-160)<=1&&std::abs((lower>>16)-120)<=1);
        assert(ScreenMap::lower(w,h,false,false,0,0)==-1);
    }
    Gesture pinch;
    pinch.update(1,{20,20},0);pinch.update(2,{40,20},40);
    assert(pinch.factor==1&&pinch.moved&&pinch.from.x==40);
    pinch.update(2,{60,20},80);assert(pinch.factor==2);
    pinch.update(1,{100,20},0);assert(pinch.from.x==100&&pinch.factor==1&&pinch.moved);
    pinch.update(0,{},0);assert(!pinch.moved);
    ChartPress press;POINT p{300,200};
    assert(!press.sample(true,true,false,p,6));
    assert(press.sample(false,true,false,p,6));
    assert(!press.sample(true,true,true,p,6));
    assert(!press.sample(false,true,false,p,6));
    assert(!press.sample(true,true,false,p,6));
    p.x+=20;
    assert(!press.sample(true,true,false,p,6));
    assert(!press.sample(false,true,false,p,6));
    assert(press.sample(true,false,false,p,6)); // tabs act immediately
    displayBar(game,4,L"Output 120",L"Interp 90");
    displayBar(game,-1,L"",L"");displayBar(nullptr,-1,L"",L"");
    Menu menu;
    menu.w=game;menu.prefs=cfg;
    for(auto dpi:{96,120,144,168,192,288})
        for(auto w:{480,546,720,1120,1440,1920,2560,3840,5120})
        for(auto h:{360,495,710,960,1080,1440,2160})
        for(bool ready:{false,true}){
            auto layout=Menu::layout(w,h,dpi,ready);
            assert(layout.scale>0);
            RECT r;
            assert(!IntersectRect(&r,&layout.art,&layout.pane));
            for(int i=0;i<Menu::Count;i++){
                auto a=layout.box[i];
                auto region=i==Menu::Update?layout.art:layout.pane;
                assert(IntersectRect(&r,&a,&region)&&EqualRect(&r,&a));
                for(auto b:layout.box)assert(EqualRect(&a,&b)||!IntersectRect(&r,&a,&b));
            }
        }
    {
        Menu app;app.installed=true;
        WNDCLASSW wc{};wc.hInstance=GetModuleHandleW(nullptr);wc.lpfnWndProc=Menu::proc;
        wc.lpszClassName=L"LauncherTest";RegisterClassW(&wc);
        auto win=CreateWindowW(wc.lpszClassName,L"Resize test",WS_POPUP|WS_CLIPCHILDREN,
                               0,0,960,540,nullptr,nullptr,wc.hInstance,&app);
        assert(win);
        for(POINT sz: {POINT{960,540},POINT{480,850},POINT{2560,720},POINT{640,640},POINT{1280,720}}){
            SetWindowPos(win,nullptr,0,0,sz.x,sz.y,SWP_NOACTIVATE|SWP_NOZORDER);
            for(int i=0;i<Menu::Count;++i){
                auto r=app.view.box[i];
                auto button=ChildWindowFromPoint(win,{(r.left+r.right)/2,(r.top+r.bottom)/2});
                assert(button==app.buttons[i]);
                RECT actual;GetWindowRect(button,&actual);
                MapWindowPoints(nullptr,win,(POINT*)&actual,2);
                assert(EqualRect(&actual,&r));
            }
        }
        auto start=app.buttons[Menu::Start];
        SendMessageW(start,WM_LBUTTONUP,0,MAKELPARAM(25,22));assert(!app.play);
        SendMessageW(start,WM_LBUTTONDOWN,MK_LBUTTON,MAKELPARAM(25,22));
        SendMessageW(start,WM_LBUTTONUP,0,MAKELPARAM(25,300));assert(!app.play);
        SendMessageW(start,WM_LBUTTONDOWN,MK_LBUTTON,MAKELPARAM(25,22));ReleaseCapture();
        SendMessageW(start,WM_LBUTTONUP,0,MAKELPARAM(25,22));assert(!app.play);
        app.key(VK_DOWN);assert(app.focus==Menu::Settings);
        app.key(VK_UP);assert(app.focus==Menu::Start);
        app.key(VK_UP);assert(app.focus==Menu::Update);
        app.key(VK_DOWN);assert(app.focus==Menu::Start);
        SendMessageW(start,BM_CLICK,0,0);assert(app.done&&app.play);
        DestroyWindow(win);
    }
    unsigned seen=0;bool visited[OptionCount]{};
    for(int t=0;t<Menu::Sections;t++){
        menu.section(t);
        for(auto& c:controls)if(c.group&&c.section==t)menu.expanded[c.key]=true;
        menu.rebuild();
        assert(!menu.order.empty());
        for(int i:menu.order){
            ++seen;
            assert(!visited[i]&&menu.visible(i)&&!menu.value(i).empty());visited[i]=true;
            menu.selection=i;
            if(rows[i].high==1){
                menu.change(1);
                assert(menu.prefs.v[i]!=rows[i].base);
            }else{
                menu.prefs.v[i]=rows[i].low;
                menu.change(100000);
                assert(menu.prefs.v[i]==rows[i].high);
                menu.change(-100000);
                assert(menu.prefs.v[i]==rows[i].low);
            }
            menu.reset(i);
            assert(menu.prefs.v[i]==rows[i].base);
        }
    }
    assert(seen>60);
    for(auto key:{k_touch,k_dual,k_size,k_gap,k_opacity,k_labels,k_haptic,k_pad,k_floating,k_screenShortcut,k_aimMouse})
        assert(!visited[key]);
    for(auto key:{k_moveZone,k_lookZone,k_triggerLevel,k_swap,k_mouseSpeed,k_arrowMove,k_mouseSwap,k_rumble})
        assert(visited[key]);
    assert(cfg[k_mistDensity]==(moon?25:65)&&cfg[k_fairy]==(moon?10:20));
    assert(cfg[k_collision]==!moon&&cfg[k_dash]&&!cfg[k_jump]);
    assert(cfg[k_orbit]&&cfg[k_enhanced]&&cfg[k_extended]);
    assert(cfg[k_glowStrength]==(moon?46:100)&&cfg[k_glowThreshold]==(moon?77:65));
    menu.section(1);
    assert(menu.order.at(0)==k_mouseSpeed&&menu.order.at(1)==k_arrowMove&&menu.order.at(2)==k_mouseSwap);
    menu.section(4);
    assert(menu.order.at(0)==k_textRate && menu.order.at(1)==k_dash && menu.order.at(2)==k_jump);
    for(int i=0;i<3;i++){
        menu.prefs.v[k_textRate]=i;
        assert(menu.value(k_textRate)==Menu::speedName(i));
    }
    menu.reset(k_textRate);
    assert(menu.prefs[k_textRate]==0);
#ifdef TERMINA_BOOT
    Atlas atlas;
    int a[Atlas::Count]{};
    a[Atlas::Hud]=9;a[Atlas::Capacity]=80;a[Atlas::Life]=60;a[Atlas::Day]=2;
    a[Atlas::MagicMax]=48;a[Atlas::Magic]=25;a[Atlas::Minute]=635;
    assert(atlas.update(game,a,cfg.v,nullptr,0,true)==-1);
    auto save=[&](const char* name){
        FILE* f=fopen(name,"wb");fprintf(f,"%d %d\n",atlas.w,atlas.h);
        fwrite(atlas.memory,4,atlas.w*atlas.h,f);fclose(f);
    };
    save("hud.raw");
    for(int mode=1;mode<=3;mode++){
        a[Atlas::Mode]=mode;a[Atlas::Maps]=63;a[Atlas::Owls]=17;
        a[Atlas::Cursor]=4;a[Atlas::Hud]=0;
        assert(atlas.update(game,a,cfg.v,nullptr,0,true)==-1);
        save(mode==1?"browse.raw":mode==2?"fly.raw":"confirm.raw");
    }
    assert(atlas.sheet&&atlas.sheet->image);
    assert(MapPixels::blend(0xff000000,0xffffffff,128)==0xff808080);
    assert(MapPixels::tap(.5,10).weight==0&&MapPixels::tap(120,10).first==9);
    WCHAR temp[MAX_PATH],ini[MAX_PATH];
    assert(GetTempPathW(MAX_PATH,temp)&&GetTempFileNameW(temp,L"pin",0,ini));
    atlas.pinFile=ini;
    atlas.loadPins(0);atlas.filter=1;a[Atlas::Mode]=1;
    atlas.pin(0,.4f,{0,0,1000,500});
    assert(atlas.filter==0&&atlas.visible(a,atlas.focus));
    atlas.loadPins(1);assert(!atlas.visible(a,atlas.focus));
    atlas.loadPins(0);assert(atlas.point(atlas.focus).X==0&&atlas.point(atlas.focus).Y==.4f);
    atlas.pin(.02f,.4f,{0,0,1000,500});
    atlas.loadPins(0);assert(atlas.pins[0].X<0);
    DeleteFileW(ini);
    atlas.magnify(2,{.6f,.4f});
    assert(std::abs(atlas.cx-.55f)<.0001f&&std::abs(atlas.cy-.45f)<.0001f);
#else
    std::vector<unsigned> pixels(1920*1080);
    assert(loadPaper(pixels.data(),1920,1080));
    assert(pixels.front()!=pixels[pixels.size()/2]);
#endif
    // Exercise the real owner/child message loop in both entry paths.
    // Close without saving to leave the caller's settings untouched.
    for(bool inGame:{false,true}){
        menu.section(0);
        static bool checked;
        checked=false;
        auto id=SetTimer(nullptr,0,30,[](HWND,UINT,UINT_PTR id,DWORD){
            using Dialog=Menu::SettingsWindow;
            HWND w=GetActiveWindow();
            auto list=GetDlgItem(w,Dialog::List);
            assert(list);
            KillTimer(nullptr,id);
            auto& dlg=*(Dialog*)GetWindowLongPtrW(w,GWLP_USERDATA);
            assert(!IsWindowEnabled(dlg.owner));
            assert(bool(GetDlgItem(w,Dialog::Exit))==dlg.menu.inGame);
            auto count=SendMessageW(list,LB_GETCOUNT,0,0);
            assert(count>9);
            dlg.key(VK_RETURN);
            assert(SendMessageW(list,LB_GETCOUNT,0,0)>count);
            dlg.key(VK_DOWN);
            assert(dlg.menu.selection==k_mistCoverage);
            RECT r{};GetClientRect(list,&r);
            auto xy=MAKELPARAM(r.right-dlg.px(89),dlg.row*3/2);
            SendMessageW(list,WM_LBUTTONDOWN,MK_LBUTTON,xy);
            SendMessageW(list,WM_LBUTTONUP,0,xy);
            assert(dlg.menu.prefs[k_mistCoverage]==rows[k_mistCoverage].high);
            dlg.key(VK_HOME);
            assert(dlg.menu.prefs[k_mistCoverage]==rows[k_mistCoverage].base);
            SendMessageW(list,WM_MOUSEWHEEL,MAKEWPARAM(0,-WHEEL_DELTA),0);
            assert(SendMessageW(list,LB_GETTOPINDEX,0,0)>0);
            for(int n=0;n<60;n++){
                SendMessageW(list,WM_VSCROLL,(n/10)%2?SB_LINEUP:SB_LINEDOWN,0);
                UpdateWindow(list);
            }
            for(int t=1;t<=Menu::Sections;t++){
                SendMessageW(w,WM_COMMAND,Dialog::Section+t%Menu::Sections,0);
                assert(dlg.menu.tab==t%Menu::Sections);
                assert(SendMessageW(list,LB_GETCOUNT,0,0)==int(dlg.menu.order.size()));
            }
            dlg.section(4);
            assert(dlg.menu.selection==k_textRate);
            GetClientRect(list,&r);
            for(int rate:{1,2,0}){
                auto choice=dlg.speedRect(r.right,dlg.row,rate);
                auto xy=MAKELPARAM((choice.left+choice.right)/2,dlg.row/2);
                SendMessageW(list,WM_LBUTTONDOWN,MK_LBUTTON,xy);
                SendMessageW(list,WM_LBUTTONUP,0,xy);
                assert(dlg.menu.prefs[k_textRate]==rate);
            }
            dlg.key(VK_RIGHT);assert(dlg.menu.prefs[k_textRate]==1);
            dlg.key(VK_RIGHT);assert(dlg.menu.prefs[k_textRate]==2);
            dlg.key(VK_HOME);assert(dlg.menu.prefs[k_textRate]==0);
            checked=true;
            dlg.closed=true;
        });
        assert(id);
        if(inGame)menu.run(game,true);else menu.choose(Menu::Settings);
        assert(checked&&IsWindowEnabled(game)&&!menu.isPanel);
    }
    DestroyWindow(game);
    printf("%u controls verified\n",seen);
}
