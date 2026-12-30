// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include <algorithm>
#include <string>
#include <windowsx.h>
namespace desktop {
// Match the file selector's twelve-column alphabetical keyboard. Geometry
// for focus, text and hit-testing shares the same letterboxed transform.
struct NameGrid {
    // Reuse the launcher’s embedded Latin face, scoped to name entry.
    HANDLE fontResource{};
    NameGrid(){
        auto exe=GetModuleHandleW(nullptr);
        auto res=FindResourceW(exe,MAKEINTRESOURCEW(205),MAKEINTRESOURCEW(10));
        if(!res)return;
        if(auto bytes=LockResource(LoadResource(exe,res))){
            DWORD faces=0;
            fontResource=AddFontMemResourceEx(bytes,SizeofResource(exe,res),nullptr,&faces);
        }
    }
    NameGrid(const NameGrid&)=delete;
    NameGrid& operator=(const NameGrid&)=delete;
    ~NameGrid(){if(fontResource)RemoveFontMemResourceEx(fontResource);}
    std::string value="Link";
    bool replace=true,caps=true,symbols=false;
    int focus=0,down=-1;
    static constexpr char regular[]="ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789-.,!'?+/";
    static constexpr char extra[]="!\"#$%&'()*+,-./:;<=>?@[\\]^_`{|}~0123456789 A";
    static_assert(sizeof(regular)==45 && sizeof(extra)==45);
    static RECT key(int i){
        int x=i%12,y=i/12;
        int l=26+x*34,t=74+y*34;
        if(i>=48){l=26+136*(i-48);t=216;return {l,t,l+132,t+34};}
        return {l,t,l+32,t+32};
    }
    std::wstring label(int i)const{
        if(i>=44){
            const wchar_t* commands[]={caps?L"abc":L"ABC",symbols?L"A-Z":L"#+=",L"Del",L"OK",L"Backspace",L"Space",L"Continue"};
            return commands[i-44];
        }
        char c=(symbols?extra:regular)[i];
        if(!caps && c>='A'&&c<='Z')c+='a'-'A';
        return std::wstring(1,wchar_t(c));
    }
    void type(char c){
        if(replace)value.clear();
        replace=false;
        if(value.size()<8){value+=c;if(value.size()==1)caps=false;}
    }
    bool valid()const{return value.find_first_not_of(' ')!=std::string::npos;}
    void action(HWND w,int i){
        if(i==47||i==50){if(valid())ShowWindow(w,SW_HIDE);}
        else if(i==44)caps=!caps;
        else if(i==45)symbols=!symbols;
        else if(i==46||i==48){if(replace)value.clear();else if(!value.empty())value.pop_back();replace=false;}
        else if(i==49)type(' ');
        else if(i>=0&&i<44)type(char(label(i)[0]));
        InvalidateRect(w,nullptr,FALSE);
    }
    void move(HWND w,int dx,int dy){
        if(dx)focus=focus>=48?48+(focus-48+dx+3)%3:focus/12*12+(focus%12+dx+12)%12;
        if(dy)focus=focus>=48?(focus-48)*4+2+(dy<0?36:0):
            (focus<12&&dy<0)||(focus>=36&&dy>0)?48+focus%12/4:focus+dy*12;
        InvalidateRect(w,nullptr,FALSE);
    }
    static RECT scale(RECT r,RECT client){
        const float s=std::min(client.right/456.f,client.bottom/266.f);
        const float x=(client.right-456*s)/2,y=(client.bottom-266*s)/2;
        return {LONG(x+r.left*s),LONG(y+r.top*s),LONG(x+r.right*s),LONG(y+r.bottom*s)};
    }
    int hit(HWND w,int x,int y)const{
        RECT c;GetClientRect(w,&c);
        for(int i=0;i<51;++i){auto r=scale(key(i),c);if(PtInRect(&r,{x,y}))return i;}
        return -1;
    }
    void paint(HWND w){
        PAINTSTRUCT ps{};auto win=BeginPaint(w,&ps);
        RECT c;GetClientRect(w,&c);
        auto dc=CreateCompatibleDC(win);
        auto bitmap=CreateCompatibleBitmap(win,c.right,c.bottom);
        auto prev=SelectObject(dc,bitmap);
        const float s=std::min(c.right/456.f,c.bottom/266.f);
        auto fill=[&](RECT box,COLORREF color){
            auto brush=CreateSolidBrush(color);FillRect(dc,&box,brush);DeleteObject(brush);
        };
        fill(c,RGB(21,14,23));
        for(int y=0;y<266;++y)fill(scale({0,y,456,y+1},c),RGB(61-y/9,39-y/13,43-y/14));
        SetBkMode(dc,TRANSPARENT);
        auto text=[&](RECT r,const std::wstring& msg,int height,COLORREF color){
            auto font=CreateFontW(-std::max(1,int(height*s)),0,0,0,fontResource?FW_NORMAL:FW_SEMIBOLD,0,0,0,DEFAULT_CHARSET,
                OUT_DEFAULT_PRECIS,CLIP_DEFAULT_PRECIS,CLEARTYPE_QUALITY,DEFAULT_PITCH,fontResource?L"RocknRoll One":L"Segoe UI");
            auto old=SelectObject(dc,font);
            constexpr UINT format=DT_SINGLELINE|DT_CENTER|DT_VCENTER|DT_NOPREFIX;
            auto shadow=r;OffsetRect(&shadow,1,2);SetTextColor(dc,0);
            DrawTextW(dc,msg.c_str(),-1,&shadow,format);
            SetTextColor(dc,color);DrawTextW(dc,msg.c_str(),-1,&r,format);
            SelectObject(dc,old);DeleteObject(font);
        };
        auto gold=RGB(255,222,147);
        text(scale({0,7,456,29},c),L"Enter your name",17,gold);
        for(int k=0;k<8;k++){
            int x=112+29*k;
            fill(scale({x,59,x+26,60},c),replace||k==int(value.size())?gold:RGB(138,104,83));
            if(k<int(value.size()))text(scale({x,29,x+26,58},c),std::wstring(1,wchar_t(value[k])),23,RGB(255,248,222));
        }
        fill(scale({24,66,432,67},c),RGB(148,101,63));
        for(int i=0;i<51;++i){
            RECT r=scale(key(i),c);
            if(i==focus || i>=48){
                auto brush=CreateSolidBrush(i==focus?RGB(122,67,34):RGB(65,42,41));
                auto border=CreatePen(PS_SOLID,std::max(1,int(s)),i==focus?gold:RGB(137,93,65));
                auto ob=SelectObject(dc,brush),op=SelectObject(dc,border);
                RoundRect(dc,r.left,r.top,r.right,r.bottom,int(9*s),int(9*s));
                SelectObject(dc,ob);SelectObject(dc,op);DeleteObject(brush);DeleteObject(border);
            }
            text(r,label(i),i<44?16:i<48?10:13,i==focus?RGB(255,245,113):RGB(244,230,206));
        }
        BitBlt(win,0,0,c.right,c.bottom,dc,0,0,SRCCOPY);
        SelectObject(dc,prev);DeleteObject(bitmap);DeleteDC(dc);EndPaint(w,&ps);
    }
    static LRESULT CALLBACK proc(HWND w,UINT msg,WPARAM k,LPARAM l){
        if(msg==WM_NCCREATE)SetWindowLongPtrW(w,GWLP_USERDATA,LONG_PTR(((CREATESTRUCTW*)l)->lpCreateParams));
        auto p=reinterpret_cast<NameGrid*>(GetWindowLongPtrW(w,GWLP_USERDATA));
        if(!p)return DefWindowProcW(w,msg,k,l);
        switch(msg){
        case WM_ERASEBKGND:return 1;
        case WM_PAINT:p->paint(w);return 0;
        case WM_CLOSE:
            if(!p->valid())p->value="Link";
            ShowWindow(w,SW_HIDE);return 0;
        case WM_KEYDOWN:
            if(k==VK_LEFT||k==VK_RIGHT)p->move(w,k==VK_LEFT?-1:1,0);
            if(k==VK_UP||k==VK_DOWN)p->move(w,0,k==VK_UP?-1:1);
            if(k==VK_DELETE)p->action(w,48);
            return 0;
        case WM_CHAR:
            if(k==13)p->action(w,50);
            else if(k==8)p->action(w,48);
            else if(k>=32&&k<=126){p->type(char(k));InvalidateRect(w,nullptr,FALSE);}
            return 0;
        case WM_LBUTTONDOWN:case WM_LBUTTONUP:case WM_MOUSEMOVE:{
            int i=p->hit(w,GET_X_LPARAM(l),GET_Y_LPARAM(l));
            if(i>=0&&p->focus!=i){p->focus=i;InvalidateRect(w,nullptr,FALSE);}
            if(msg==WM_LBUTTONDOWN)p->down=i;
            if(msg==WM_LBUTTONUP){if(i>=0&&i==p->down)p->action(w,i);p->down=-1;}
            return 0;}
        }
        return DefWindowProcW(w,msg,k,l);
    }
};
inline std::string playerName(HWND owner){
    if(!owner)return "Link";
    WNDCLASSW wc{};wc.hInstance=GetModuleHandleW(nullptr);
    wc.lpfnWndProc=NameGrid::proc;wc.lpszClassName=L"TerminaNameGrid";
    wc.hCursor=LoadCursor(nullptr,IDC_ARROW);RegisterClassW(&wc);
    RECT r;GetClientRect(owner,&r);POINT p{};ClientToScreen(owner,&p);
    NameGrid grid;
    auto box=CreateWindowExW(0,wc.lpszClassName,L"Enter your name",WS_POPUP,
        p.x,p.y,r.right,r.bottom,owner,nullptr,wc.hInstance,&grid);
    if(!box)return "Link";
    EnableWindow(owner,FALSE);ShowWindow(box,SW_SHOW);SetFocus(box);
    WORD held=0xffff;
    while(IsWindowVisible(box)&&IsWindow(owner)){
        MSG m{};
        while(PeekMessageW(&m,nullptr,0,0,PM_REMOVE)){
            if(m.message==WM_QUIT){PostQuitMessage(int(m.wParam));ShowWindow(box,SW_HIDE);break;}
            TranslateMessage(&m);DispatchMessageW(&m);
        }
        XINPUT_STATE s{};
        if(GetForegroundWindow()==box && XInputGetState(0,&s)==ERROR_SUCCESS){
            WORD b=s.Gamepad.wButtons;
            if(std::abs(int(s.Gamepad.sThumbLX))>17000)b|=s.Gamepad.sThumbLX<0?4:8;
            if(std::abs(int(s.Gamepad.sThumbLY))>17000)b|=s.Gamepad.sThumbLY<0?2:1;
            WORD press=b&~held;held=b;
            if(press&15)grid.move(box,!!(press&8)-!!(press&4),!!(press&2)-!!(press&1));
            if(press&XINPUT_GAMEPAD_A)grid.action(box,grid.focus);
            if(press&XINPUT_GAMEPAD_B)grid.action(box,48);
            if(press&XINPUT_GAMEPAD_START)grid.action(box,50);
        }
        MsgWaitForMultipleObjects(0,nullptr,FALSE,16,QS_ALLINPUT);
    }
    EnableWindow(owner,TRUE);DestroyWindow(box);SetForegroundWindow(owner);
    return grid.valid()?grid.value:"Link";
}
}
