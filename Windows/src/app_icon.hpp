// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include <windows.h>

namespace desktop {
// Both the launcher and play.dll use the application's one shell icon group.
// Own the two images per window so a DPI change never reuses a cached size.
struct AppIcons {
    HICON small{}, large{};
    AppIcons() = default;
    AppIcons(const AppIcons&) = delete;
    AppIcons& operator=(const AppIcons&) = delete;
    ~AppIcons(){
        if(small)DestroyIcon(small);
        if(large)DestroyIcon(large);
    }
    static HICON classIcon(){
        return LoadIconW(GetModuleHandleW(nullptr),MAKEINTRESOURCEW(1));
    }
    void apply(HWND window,UINT dpi=0){
        using Dpi=UINT(WINAPI*)(HWND);
        using Metrics=int(WINAPI*)(int,UINT);
        static auto query=(Dpi)GetProcAddress(GetModuleHandleW(L"user32.dll"),"GetDpiForWindow");
        static auto metrics=(Metrics)GetProcAddress(GetModuleHandleW(L"user32.dll"),"GetSystemMetricsForDpi");
        if(!dpi && query)dpi=query(window);
        auto size=[&](int key){return dpi && metrics?metrics(key,dpi):GetSystemMetrics(key);};
        auto install=[&](HICON& slot,WPARAM kind,int x,int y){
            auto image=(HICON)LoadImageW(GetModuleHandleW(nullptr),MAKEINTRESOURCEW(1),
                                       IMAGE_ICON,size(x),size(y),0);
            if(!image)return;
            SendMessageW(window,WM_SETICON,kind,(LPARAM)image);
            if(slot)DestroyIcon(slot);
            slot=image;
        };
        install(large,ICON_BIG,SM_CXICON,SM_CYICON);
        install(small,ICON_SMALL,SM_CXSMICON,SM_CYSMICON);
    }
};
}
