// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#ifdef TERMINA_BOOT
#include <windowsx.h>
#include "oot3d/name_host.h"
namespace desktop {
struct NameGrid : saria::naming::Grid {
    NameGrid(){
        auto exe=GetModuleHandleW(nullptr);
        auto res=FindResourceW(exe,MAKEINTRESOURCEW(205),MAKEINTRESOURCEW(10));
        if(res)if(auto* data=LockResource(LoadResource(exe,res)))
            init(static_cast<const unsigned char*>(data),SizeofResource(exe,res));
    }
    bool submitted=false;
    void send(HWND box,int op,int a=0,int b=0){
        auto old=keyboard.view.focus;
        if(event(op,a,b)){
            submitted=true;
            ShowWindow(box,SW_HIDE);
        }else if(op!=2 || old!=keyboard.view.focus)InvalidateRect(box,nullptr,FALSE);
    }
    void paint(HWND box){
        PAINTSTRUCT ps{};
        auto dc=BeginPaint(box,&ps);
        RECT r{};GetClientRect(box,&r);
        if(r.right>0 && r.bottom>0){
            float f=std::min({1.f,1920.f/r.right,1080.f/r.bottom});
            resize(std::max(1,int(r.right*f)),std::max(1,int(r.bottom*f)));
            draw();
            BITMAPINFO info{};
            auto& header=info.bmiHeader;
            header.biSize=sizeof(header);header.biWidth=w;header.biHeight=-h;
            header.biPlanes=1;header.biBitCount=32;header.biCompression=BI_RGB;
            StretchDIBits(dc,0,0,r.right,r.bottom,0,0,w,h,pixels.data(),&info,DIB_RGB_COLORS,SRCCOPY);
        }
        EndPaint(box,&ps);
    }
    static LRESULT CALLBACK proc(HWND box,UINT msg,WPARAM k,LPARAM l){
        if(msg==WM_NCCREATE)SetWindowLongPtrW(box,GWLP_USERDATA,
            reinterpret_cast<LONG_PTR>(reinterpret_cast<CREATESTRUCTW*>(l)->lpCreateParams));
        auto* p=reinterpret_cast<NameGrid*>(GetWindowLongPtrW(box,GWLP_USERDATA));
        if(p)switch(msg){
        case WM_ERASEBKGND:return 1;
        case WM_PAINT:p->paint(box);return 0;
        case WM_CLOSE:ShowWindow(box,SW_HIDE);return 0;
        case WM_KEYDOWN:
            if(k==VK_LEFT||k==VK_RIGHT)p->send(box,4,k==VK_LEFT?-1:1);
            if(k==VK_UP||k==VK_DOWN)p->send(box,5,k==VK_UP?-1:1);
            if(k==VK_DELETE)p->send(box,9);
            if(k==VK_TAB)p->send(box,10);
            if(k==VK_ESCAPE)ShowWindow(box,SW_HIDE);
            return 0;
        case WM_CHAR:
            if(k==13)p->send(box,8);
            else if(k==8)p->send(box,9);
            else if(k>=32)p->send(box,7,int(k));
            return 0;
        case WM_LBUTTONDOWN:case WM_LBUTTONUP:case WM_MOUSEMOVE:{
            RECT r{};GetClientRect(box,&r);
            if(msg==WM_LBUTTONDOWN)SetCapture(box);
            if(msg==WM_LBUTTONUP)ReleaseCapture();
            if(r.right&&r.bottom)p->send(box,msg==WM_LBUTTONDOWN?1:msg==WM_LBUTTONUP?3:2,
                GET_X_LPARAM(l)*p->w/r.right,GET_Y_LPARAM(l)*p->h/r.bottom);
            return 0;}
        }
        return DefWindowProcW(box,msg,k,l);
    }
};
inline std::string playerName(HWND owner){
    if(!owner)return "Link";
    WNDCLASSW wc{};wc.hInstance=GetModuleHandleW(nullptr);
    wc.lpfnWndProc=NameGrid::proc;wc.lpszClassName=L"TerminaNameGrid";
    wc.hCursor=LoadCursor(nullptr,IDC_ARROW);RegisterClassW(&wc);
    RECT r;GetClientRect(owner,&r);POINT p{};ClientToScreen(owner,&p);
    NameGrid grid;
    if(!grid.ready)return {};
    auto box=CreateWindowExW(0,wc.lpszClassName,L"Enter your name",WS_POPUP,
        p.x,p.y,r.right,r.bottom,owner,nullptr,wc.hInstance,&grid);
    if(!box)return {};
    EnableWindow(owner,FALSE);
    ShowWindow(box,SW_SHOW);
    RedrawWindow(box,nullptr,nullptr,RDW_INVALIDATE|RDW_UPDATENOW|RDW_NOERASE);
    SetFocus(box);
    WORD held=0xffff;
    while(IsWindowVisible(box)&&IsWindow(owner)){
        MSG m{};
        while(PeekMessageW(&m,nullptr,0,0,PM_REMOVE)){
            if(m.message==WM_QUIT){PostQuitMessage(int(m.wParam));ShowWindow(box,SW_HIDE);break;}
            TranslateMessage(&m);DispatchMessageW(&m);
        }
        RECT client{};POINT origin{};
        GetClientRect(owner,&client);ClientToScreen(owner,&origin);
        if(!EqualRect(&client,&r)||p.x!=origin.x||p.y!=origin.y){
            r=client;p=origin;
            SetWindowPos(box,nullptr,p.x,p.y,r.right,r.bottom,SWP_NOZORDER|SWP_NOACTIVATE);
            InvalidateRect(box,nullptr,FALSE);
        }
        XINPUT_STATE s{};
        if(GetForegroundWindow()==box && XInputGetState(0,&s)==ERROR_SUCCESS){
            WORD b=s.Gamepad.wButtons;
            if(std::abs(int(s.Gamepad.sThumbLX))>17000)b|=s.Gamepad.sThumbLX<0?4:8;
            if(std::abs(int(s.Gamepad.sThumbLY))>17000)b|=s.Gamepad.sThumbLY<0?2:1;
            WORD press=b&~held;held=b;
            if(press&12)grid.send(box,4,(press&8)?1:-1);
            if(press&3)grid.send(box,5,(press&2)?1:-1);
            if(press&(XINPUT_GAMEPAD_LEFT_SHOULDER|XINPUT_GAMEPAD_RIGHT_SHOULDER))grid.send(box,10);
            if(press&XINPUT_GAMEPAD_A)grid.send(box,6);
            if(press&XINPUT_GAMEPAD_B)grid.send(box,9);
            if(press&XINPUT_GAMEPAD_START)grid.send(box,8);
        }
        MsgWaitForMultipleObjects(0,nullptr,FALSE,16,QS_ALLINPUT);
    }
    EnableWindow(owner,TRUE);DestroyWindow(box);SetForegroundWindow(owner);
    return grid.submitted?grid.result():"";
}
}

#endif
