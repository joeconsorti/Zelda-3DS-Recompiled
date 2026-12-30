// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
namespace desktop {
// The small overlay is independent of the Vulkan swapchain and only repaints
// when a metric, visibility, or the window geometry changes.
struct StatusBar {
    HWND w{},parent{};
    int left{},right{},held=-1;
    ULONGLONG since{};
    RECT last{};
    std::wstring before;
    static LRESULT CALLBACK procedure(HWND window,UINT msg,WPARAM k,LPARAM v){
        if(ignoreContact(msg,k))return 0;
        if(msg==WM_NCCREATE)SetWindowLongPtrW(window,GWLP_USERDATA,(LONG_PTR)((CREATESTRUCTW*)v)->lpCreateParams);
        auto p=(StatusBar*)GetWindowLongPtrW(window,GWLP_USERDATA);
        if(p){
            int x=GET_X_LPARAM(v),zone=x<p->left?0:x<p->right?1:2;
            switch(msg){
            case WM_NCHITTEST:{
                // During mouse look this owned window must not restore a
                // cursor or intercept attacks when the pointer reaches it.
                RECT clip{},client{};
                if(GetForegroundWindow()==p->parent&&GetClipCursor(&clip)&&GetClientRect(p->parent,&client)){
                    MapWindowPoints(p->parent,nullptr,reinterpret_cast<POINT*>(&client),2);
                    if(EqualRect(&client,&clip))return HTTRANSPARENT;
                }
                break;
            }
            case WM_MOUSEACTIVATE:return MA_NOACTIVATE;
            case WM_LBUTTONDOWN:p->held=zone;p->since=GetTickCount64();SetCapture(window);return 0;
            case WM_LBUTTONUP:{
                RECT r{};GetClientRect(window,&r);
                if(zone==p->held&&PtInRect(&r,{x,GET_Y_LPARAM(v)})){
                    if(zone==1&&GetTickCount64()-p->since>=450)zone=3;
                    PostMessageW(p->parent,WM_APP+77,zone,0);
                }
                p->held=-1;ReleaseCapture();return 0;}
            case WM_CAPTURECHANGED:p->held=-1;break;
            }
        }
        return DefWindowProcW(window,msg,k,v);
    }
    ~StatusBar(){if(w)DestroyWindow(w);}
    void draw(HWND owner,int flags,const wchar_t* first,const wchar_t* second){
        RECT client{};GetClientRect(owner,&client);
        if(!owner||client.right<64||client.bottom<64||flags<0||IsIconic(owner)){
            if(w&&IsWindowVisible(w))ShowWindow(w,SW_HIDE);
            before.clear();return;
        }
        bool screen=flags&1,lower=flags&2,meter=flags&4;
        POINT at{};ClientToScreen(owner,&at);
        RECT cur{at.x,at.y,client.right,client.bottom};
        std::wstring stamp=std::to_wstring(flags)+first+second;
        if(EqualRect(&last,&cur)&&before==stamp)return;
        if(!w){
            parent=owner;
            WNDCLASSW wc{};wc.hInstance=GetModuleHandleW(nullptr);wc.lpfnWndProc=procedure;
            wc.lpszClassName=L"RecompiledDisplayBar";
            wc.hCursor=(HCURSOR)LoadImageW(wc.hInstance,MAKEINTRESOURCEW(101),IMAGE_CURSOR,0,0,LR_DEFAULTSIZE|LR_SHARED);
            RegisterClassW(&wc);
            w=CreateWindowExW(WS_EX_NOACTIVATE|WS_EX_TOOLWINDOW|WS_EX_LAYERED,wc.lpszClassName,L"",WS_POPUP,
                0,0,1,1,owner,nullptr,wc.hInstance,this);
            if(!w)return;
        }
        float unit=std::min(1.65f,std::min(client.right,client.bottom)/900.f);
        auto dp=[&](float n){return int(std::round(n*unit));};
        left=screen?dp(74):0;
        right=left+(meter?dp(flags&8?302:186):0);
        int width=right+dp(82),height=dp(44);
        at.x+=(client.right-width)/2;at.y+=dp(4);
        BITMAPINFO info{};info.bmiHeader={sizeof(BITMAPINFOHEADER),width,-height,1,32,BI_RGB};
        HDC dc=CreateCompatibleDC(nullptr);
        if(!dc)return;
        BYTE* pixels=nullptr;
        auto bmp=CreateDIBSection(dc,&info,DIB_RGB_COLORS,(void**)&pixels,nullptr,0);
        if(!bmp){DeleteDC(dc);return;}
        auto old=SelectObject(dc,bmp);
        {
            Bitmap image(width,height,width*4,PixelFormat32bppPARGB,pixels);
            Graphics g(&image);g.Clear(Color(0u));g.SetSmoothingMode(SmoothingModeAntiAlias);
            const auto& font=Face::get(204);
            if(screen){
                RectF box(0,unit,float(left),42*unit);
                Menu::surface(g,box,0xb6092523,0xafe5d6a2,22*unit,unit);
                font.draw(g,lower?L"Game":L"Screen",box,13*unit,ivory);
            }
            if(meter){
                RectF box(float(left),unit,float(right-left),42*unit);
                SolidBrush bg(Color(0xb0000000));g.FillRectangle(&bg,box);
                box.Inflate(-4*unit,-4*unit);
                if(*second)box.Height*=.5f;
                font.draw(g,first,box,12*unit,0xffffffff);
                if(*second){
                    box.Y+=box.Height;
                    font.draw(g,second,box,12*unit,0xffffffff);
                }
            }
            RectF button(float(right),0,width-right,height);
            SolidBrush bg(Color(0xd018302f));g.FillRectangle(&bg,button);
            font.draw(g,L"Save ZIP",button,13*unit,0xffb6ffed);
        }
        POINT zero{};SIZE size{width,height};BLENDFUNCTION blend{AC_SRC_OVER,0,255,AC_SRC_ALPHA};
        if(UpdateLayeredWindow(w,nullptr,&at,&size,dc,&zero,0,&blend,ULW_ALPHA)){
            if(!IsWindowVisible(w))ShowWindow(w,SW_SHOWNOACTIVATE);
            before=stamp;last=cur;
        }
        SelectObject(dc,old);DeleteObject(bmp);DeleteDC(dc);
    }
};
extern "C" __declspec(dllexport) void displayBar(HWND parent,int flags,const wchar_t* first,const wchar_t* second){
    static std::unique_ptr<StatusBar> bar;
    if(!parent){bar.reset();return;}
    if(!bar)bar=std::make_unique<StatusBar>();
    bar->draw(parent,flags,first,second);
}
extern "C" __declspec(dllexport) void saveReport(HWND parent){
    Menu menu;menu.w=parent;menu.exportReport();
}
}
