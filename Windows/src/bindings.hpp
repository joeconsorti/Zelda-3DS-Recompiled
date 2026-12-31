// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include <array>
#include <string>
#include <algorithm>

namespace desktop {
// Action numbers 0..13 match the guest button mask. Extra keyboard
// shortcuts remain distinct so changing a mouse button won't lose Q.
struct BindingMap {
    static constexpr int keyCount=26,padCount=15;
    static constexpr int keys[keyCount]={
        'E','Q',VK_OEM_3,VK_ESCAPE,VK_RIGHT,VK_LEFT,VK_UP,VK_DOWN,VK_SHIFT,VK_SPACE,
        '2','3','1','4','D','A','W','S',VK_TAB,VK_RETURN,VK_BACK,VK_LBUTTON,VK_RBUTTON,VK_SPACE,'C',VK_CONTROL};
    static constexpr int pads[padCount]={
        4096,8192,32,16,8,4,1,2,512,256,16384,32768,65536,131072,128};
    static constexpr const wchar_t* names[keyCount]={
        L"A   Interact / confirm",L"B   Sword / cancel",L"Select",L"Start",L"D-pad right",L"D-pad left",
        L"D-pad up",L"D-pad down",L"R   Shield",L"L   Target",L"X   Item",L"Y   Item",
        L"Item I",L"Item II",L"Move right",L"Move left",L"Move forward",L"Move backward",L"View / shortcut",
        L"Confirm (alternate)",L"Cancel (alternate)",L"Sword (alternate)",L"Target (alternate)",
        L"Jump (when enabled)",L"ZL   Pictograph",L"ZR   Modifier"};
    int custom[2][keyCount]{},previous[2][keyCount]{};
    static bool valid(bool pad,int value){
        if(!value)return true;
        if(pad)return value==64||std::find(pads,pads+padCount,value)!=pads+padCount;
        return value>0 && value<255 && value!=VK_F1 && value!=VK_F2 && value!=VK_F11 &&
               value!=VK_LWIN && value!=VK_RWIN;
    }
    bool persist(const wchar_t* path,bool save){
        for(int p=0;p<2;p++)for(int i=0;i<(p?padCount:keyCount);i++){
            auto section=p?L"Gamepad bindings":L"Keyboard bindings";
            auto key=std::to_wstring(i);
            auto &v=custom[p][i],&old=previous[p][i];
            if(save){
                if(old==v)continue;
                if(!WritePrivateProfileStringW(section,key.c_str(),std::to_wstring(v).c_str(),path))return false;
            }else{
                int code=GetPrivateProfileIntW(section,key.c_str(),0,path);
                v=valid(p,code)?code:0;
            }
            old=v;
        }
        return true;
    }
    static std::wstring display(bool pad,int key){
        if(pad){
            constexpr const wchar_t* text[]={L"A",L"B",L"Back",L"Start",L"D-pad right",L"D-pad left",
                L"D-pad up",L"D-pad down",L"RB",L"LB",L"X",L"Y",L"LT",L"RT",L"R3"};
            for(int i=0;i<padCount;i++)if(pads[i]==key)return text[i];
            return L"L3";
        }
        switch(key){
        case VK_LBUTTON:return L"Left mouse";
        case VK_RBUTTON:return L"Right mouse";
        case VK_MBUTTON:return L"Middle mouse";
        case VK_XBUTTON1:return L"Mouse 4";
        case VK_XBUTTON2:return L"Mouse 5";
        case VK_LMENU:case VK_MENU:return L"Alt";
        default:break;
        }
        auto code=MapVirtualKeyW(key,MAPVK_VK_TO_VSC)<<16;
        if(key>=VK_PRIOR&&key<=VK_DOWN)code|=1<<24;
        wchar_t name[64]{};
        if(GetKeyNameTextW(code,name,64))return name;
        return L"Key "+std::to_wstring(key);
    }
};
}
