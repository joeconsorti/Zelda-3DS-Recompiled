// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include <algorithm>
#include "bindings.hpp"
#include <string>
#include <filesystem>
namespace desktop {
#ifdef TERMINA_BOOT
constexpr bool moon=true;
constexpr auto game=L"MM3D";
#else
constexpr bool moon=false;
constexpr auto game=L"OOT3D";
#endif
inline std::filesystem::path home(){
    auto p=_wgetenv(L"LOCALAPPDATA");
    return std::filesystem::path(p?p:L".")/L"Recompiled"/game;
}
// Each title takes a snapshot of the legacy shared profile on first use.
// Publish the copy only after it is complete. Never modify the shared file,
// even if another launcher wins the migration race.
inline std::filesystem::path profilePath(){
    return home()/L"desktop.ini";
}
inline bool ensureProfile(){
    const auto path=profilePath();
    std::error_code ec;
    std::filesystem::create_directories(home(),ec);
    if(ec)return false;
    if(std::filesystem::exists(path,ec))return true;
    const auto legacy=home().parent_path()/L"desktop.ini";
    if(!std::filesystem::exists(legacy,ec))return !ec;
    auto temp=home()/(L"desktop."+std::to_wstring(GetCurrentProcessId())+L"."+
                      std::to_wstring(GetCurrentThreadId())+L".tmp");
    if(!CopyFileW(legacy.c_str(),temp.c_str(),FALSE))return false;
    SetFileAttributesW(temp.c_str(),FILE_ATTRIBUTE_NORMAL);
    if(MoveFileW(temp.c_str(),path.c_str()))return true;
    DeleteFileW(temp.c_str());
    return std::filesystem::exists(path,ec);
}
inline bool ignoreContact(UINT message,WPARAM key){
#ifdef WM_POINTERDOWN
    if(message==WM_POINTERDOWN||message==WM_POINTERUPDATE||message==WM_POINTERUP){
        POINTER_INPUT_TYPE kind{};
        if(GetPointerType(GET_POINTERID_WPARAM(key),&kind)&&kind==PT_TOUCH)return true;
    }
#endif
    return message>=WM_MOUSEFIRST&&message<=WM_MOUSELAST&&
           (GetMessageExtraInfo()&0xffffff80u)==0xff515780u;
}
struct Row {const wchar_t* key;const wchar_t* label;int base,low,high,step,tab,page;bool local;};
#include "rows.inc"
static_assert(std::size(rows)==OptionCount);
struct Options {
    BindingMap mapping;
    int binding(bool pad,int action)const{
        if(auto custom=mapping.custom[pad][action])return custom;
        int i=action;
        if(pad){
            if(v[k_swap] && (i==8||i==9||i==12||i==13))i=21-i; // RB/RT and LB/LT
            return BindingMap::pads[i];
        }
        if(v[k_arrowMove]){
            if(i>=4&&i<=7)i+=10;else if(i>=14&&i<=17)i-=10;
        }
        if(v[k_mouseSwap]&&(i==21||i==22))i=43-i;
        if(i==9&&v[k_jump])return VK_MENU;
        return BindingMap::keys[i];
    }
    void bind(bool pad,int i,int code){
        if(!BindingMap::valid(pad,code))return;
        int old=binding(pad,i);
        if(code)for(int j=0;j<(pad?BindingMap::padCount:BindingMap::keyCount);++j)
            if(i!=j && binding(pad,j)==code && (pad||j!=23||v[k_jump]))mapping.custom[pad][j]=old;
        mapping.custom[pad][i]=code;
    }
    int v[OptionCount]{},original[OptionCount]{};
    int operator[](Option i)const{return v[i];}
    static bool cameraSetting(int i){
        return rows[i].tab==3 && (rows[i].page==18 || rows[i].page==19) ||
               i==k_orbitDistance || i==k_cutFov;
    }
    static const wchar_t* section(int i){
        return rows[i].local || (moon && cameraSetting(i)) ? game : L"Settings";
    }
    Options(){
        const bool ready=ensureProfile();
        const auto path=ready?profilePath():home().parent_path()/L"desktop.ini";
        mapping.persist(path.c_str(),false);
        // Migrate only MM's camera. An existing OOT profile and all other
        // user options survive. Subsequent MM edits are never reset.
        if(ready && moon && !GetPrivateProfileIntW(game,L"directCameraVersion",0,path.c_str())){
            bool ok=true;
            for(int i=0;i<OptionCount;++i)if(cameraSetting(i)){
                const int initial=i==k_collision?1:rows[i].base;
                if(!WritePrivateProfileStringW(game,rows[i].key,std::to_wstring(initial).c_str(),path.c_str()))ok=false;
            }
            if(ok)WritePrivateProfileStringW(game,L"directCameraVersion",L"1",path.c_str());
        }
        for(int i=0;i<OptionCount;++i){
            auto& r=rows[i];
            int initial=i==k_enhanced?int(GetPrivateProfileIntW(L"Settings",rows[k_resolution].key,rows[k_resolution].base,path.c_str())>1):r.base;
            // Honor explicit pre-split values until a per-game reset or edit.
            if(r.local)initial=int(GetPrivateProfileIntW(L"Settings",r.key,initial,path.c_str()));
            if(i==k_touch||i==k_labels||i==k_haptic||i==k_dual||i==k_screenShortcut){original[i]=v[i]=0;continue;}
            original[i]=v[i]=std::clamp(int(GetPrivateProfileIntW(section(i),r.key,initial,path.c_str())),r.low,r.high);
        }
    }
    bool save(){
        if(!ensureProfile())return false;
        const auto path=profilePath();
        if(!mapping.persist(path.c_str(),true))return false;
        // Preserve settings changed by another instance of this title.
        for(int i=0;i<OptionCount;++i){
            if(v[i]==original[i])continue;
            if(!WritePrivateProfileStringW(section(i),rows[i].key,std::to_wstring(v[i]).c_str(),path.c_str()))return false;
            original[i]=v[i];
        }
        return true;
    }
};
}

#include "layout.hpp"
