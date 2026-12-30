// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include <windows.h>

namespace desktop {
struct Fullscreen {
    WINDOWPLACEMENT saved{sizeof(WINDOWPLACEMENT)};
    LONG_PTR style{};
    void toggle(HWND window){
        constexpr UINT flags=SWP_NOZORDER|SWP_NOOWNERZORDER|SWP_FRAMECHANGED|SWP_NOACTIVATE;
        if(style){
            SetWindowLongPtrW(window,GWL_STYLE,style);
            SetWindowPlacement(window,&saved);
            SetWindowPos(window,nullptr,0,0,0,0,flags|SWP_NOMOVE|SWP_NOSIZE);
            style=0;
            return;
        }
        MONITORINFO info{sizeof(info)};
        if(!GetMonitorInfoW(MonitorFromWindow(window,MONITOR_DEFAULTTONEAREST),&info) ||
           !GetWindowPlacement(window,&saved))return;
        style=GetWindowLongPtrW(window,GWL_STYLE);
        if(IsZoomed(window))ShowWindow(window,SW_RESTORE);
        SetWindowLongPtrW(window,GWL_STYLE,(style&~(WS_OVERLAPPEDWINDOW|WS_MAXIMIZE))|WS_POPUP);
        const RECT& r=info.rcMonitor;
        SetWindowPos(window,nullptr,r.left,r.top,r.right-r.left,r.bottom-r.top,flags);
    }
};
}
