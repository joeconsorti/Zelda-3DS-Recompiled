#include <array>
// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include <objidl.h>
#include <gdiplus.h>
#include <xinput.h>
#include <windowsx.h>
#include <shellapi.h>
#include <shlobj.h>
#include <cmath>
#include <chrono>
#include <memory>
#include "preferences.hpp"
#include "grove.hpp"
#include "type.hpp"
#include "resource.hpp"
#include "app_icon.hpp"
#include "fullscreen.hpp"
#include <commdlg.h>
namespace desktop {
using namespace Gdiplus;
constexpr DWORD ivory=0xfffff6da,gold=moon?0xffffc683:0xfff0d199,accent=moon?0xffefa1c7:0xff94e5bc;
constexpr DWORD ink=0xff091e1e,card=0xff0a2424,quiet=0xff163934;
struct Gdi {
    ULONG_PTR token{};
    Gdi(){GdiplusStartupInput input;GdiplusStartup(&token,&input,nullptr);}
    ~Gdi(){if(token)GdiplusShutdown(token);}
};
struct Control {Option key;int section,owner;bool group;const wchar_t* title;const wchar_t* hint;};
#include "panel.inc"
static_assert(std::size(controls)==OptionCount);
struct Menu {
    static ULONGLONG milliseconds(){
        using namespace std::chrono;
        return duration_cast<std::chrono::milliseconds>(steady_clock::now().time_since_epoch()).count();
    }
    HWND w{};
    Options prefs;
    bool installed{},done{},play{},inGame{},isPanel{};
    int tab{},selection=k_groundMist;
    ULONGLONG birth{};
    WORD lastPad=0xffff;
    HCURSOR cursor{};
    Grove grove;
    enum {Start=0, Settings, Shuffle, Folder, Textures, Reports, Update, Count};
    static void surface(Graphics& g,RectF r,DWORD fill,DWORD line,float radius,float stroke,bool primary=false){
        float s=stroke*.5f;
        r.Inflate(-s,-s);
        if(r.Width<=0||r.Height<=0)return;
        float d=std::min({radius*2,r.Height,r.Width});
        GraphicsPath path;
        path.AddArc(r.X,r.Y,d,d,180.f,90.f);
        path.AddArc(r.GetRight()-d,r.Y,d,d,270.f,90.f);
        path.AddArc(r.GetRight()-d,r.GetBottom()-d,d,d,0.f,90.f);
        path.AddArc(r.X,r.GetBottom()-d,d,d,90.f,90.f);path.CloseFigure();
        if(primary){
            LinearGradientBrush gradient(r,Color(moon?0xffffd996:0xffffebbd),Color(moon?0xfffe8c68:0xffe3bc7c),LinearGradientModeVertical);
            g.FillPath(&gradient,&path);
        }else if(fill>>24){SolidBrush b{Color(fill)};g.FillPath(&b,&path);}
        if(line>>24){Pen p(Color(line),stroke);g.DrawPath(&p,&path);}
    }
    void exportReport(){
        wchar_t exe[32768]{};GetModuleFileNameW(nullptr,exe,32768);
        auto filename=std::wstring(game)+L"-diagnostics.zip";
        auto src=std::filesystem::path(exe).parent_path()/filename;
        std::error_code ec;
        if(!std::filesystem::is_regular_file(src,ec)){
            MessageBoxW(w,L"Play a session first to create a report.",L"Save report",MB_ICONINFORMATION);return;
        }
        wchar_t out[32768]{};wcscpy(out,filename.c_str());
        OPENFILENAMEW dlg{sizeof(dlg)};dlg.hwndOwner=w;dlg.lpstrFile=out;dlg.nMaxFile=std::size(out);
        dlg.lpstrDefExt=L"zip";dlg.lpstrFilter=L"Session report (*.zip)\0*.zip\0";
        dlg.Flags=OFN_OVERWRITEPROMPT|OFN_NOCHANGEDIR|OFN_PATHMUSTEXIST;
        if(GetSaveFileNameW(&dlg)&&!std::filesystem::equivalent(src,out,ec)&&!CopyFileW(src.c_str(),out,FALSE))
            MessageBoxW(w,L"Could not save report.",L"Save report",MB_ICONERROR);
    }
    static const wchar_t* speedName(int v){return v==2?L"Instant":v==1?L"2×":L"Normal";}
    std::wstring value(int i){
        int v=prefs.v[i];
        if(i==k_interp)return v?L"Maximum":L"Off";
        if(i==k_resolution)return v==1?L"Native · 240p":std::to_wstring(v)+L"× · "+std::to_wstring(v*240)+L"p";
        if(i==k_textRate)return speedName(v);
        if(i==k_grassStyle)return v==2?L"Detailed":L"BOTW Style";
        if(i==k_buttonStyle)return v==2?L"Vanilla":L"Stylized";
        if(i==k_font)return v==1?L"Light":L"Heavy";
        if(i==k_gameLanguage)return std::array{L"System",L"English",L"Français",L"Español"}[v];
        if(i==k_respawn)return std::array{L"Normal",L"Advance 6 hours",L"Moon crash"}[v];
        if(i==k_glowLevel)return std::array{L"⅛ scale",L"¼ scale",L"½ scale"}[v];
        if(i==k_shadowSize)return std::to_wstring(std::array{256,512,768,1024,1536,2048}[v])+L" px";
        if(i==k_damage||i==k_dekScale||i==k_prices)return std::to_wstring(v)+L"×";
        if(i==k_red||i==k_blue||i==k_fairy)return std::to_wstring(v)+L" ♥";
        if(i==k_mistDistance50)return std::to_wstring(fogStep*v);
        if(i==k_accel||i==k_decel)return std::to_wstring(v)+L" ms";
        if(i==k_textboxY)return v?std::to_wstring(std::abs(v))+(v<0?L" up":L" down"):L"Default";
        if(i==k_farDensity)return v?std::to_wstring(std::max(17,v))+L"%":L"Auto";
        if(i==k_range||i==k_farRange)return v?std::to_wstring(std::max(250,v)):L"Auto";
        if(i==k_fov||i==k_cutFov)return std::to_wstring(v)+L"°";
        if(rows[i].high==1)return v?L"On":L"Off";
        return std::to_wstring(v)+L"%";
    }
    #include "panel.inc.hpp"
    #include "launcher.inc.hpp"
};
}
extern "C" __declspec(dllexport) void openSettings(HWND owner){
    desktop::Gdi gd;desktop::Menu menu;menu.run(owner,true);
}
