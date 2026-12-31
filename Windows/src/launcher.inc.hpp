// SPDX-License-Identifier: GPL-2.0-or-later
// Part of Menu. Each action is a real, named Win32 button. Only the artwork
// animates. Nothing here depends on an Android display scale or a paint event
// having happened before the user can interact.
static int windowDpi(HWND h){
    using Query=UINT (WINAPI*)(HWND);
    static auto query=(Query)GetProcAddress(GetModuleHandleW(L"user32.dll"),"GetDpiForWindow");
    if(query && h)if(UINT value=query(h))return int(value);
    HDC dc=GetDC(h);int value=GetDeviceCaps(dc,LOGPIXELSX);ReleaseDC(h,dc);
    return value>0?value:96;
}
struct LauncherDpi {
    using Set=HANDLE (WINAPI*)(HANDLE);
    Set set=(Set)GetProcAddress(GetModuleHandleW(L"user32.dll"),"SetThreadDpiAwarenessContext");
    HANDLE old=set?set(HANDLE(INT_PTR(-4))):nullptr; // per-monitor v2, scoped to the launcher
    ~LauncherDpi(){if(old)set(old);}
};
static constexpr DWORD paper=moon?0xff190f2b:0xff081f23;
static constexpr int FirstButton=101;
AppIcons windowIcons;
Fullscreen fullscreen;
HWND buttons[Count]{};
int focus=Start;
HWND tracked{};
bool nav=false,modal=false,dragging=false;
std::vector<wchar_t> selectedFile;
unsigned seed{};
static INT_PTR CALLBACK seedProc(HWND d,UINT msg,WPARAM w,LPARAM user){
    if(msg==WM_INITDIALOG){
        SetWindowLongPtrW(d,GWLP_USERDATA,user);
        auto n=GetPrivateProfileIntW(game,L"ChestSeed",1,profilePath().c_str());
        SendDlgItemMessageW(d,602,EM_SETLIMITTEXT,9,0);
        SetDlgItemInt(d,602,n,FALSE);
        SendDlgItemMessageW(d,602,EM_SETSEL,0,-1);
        return TRUE;
    }
    if(msg==WM_COMMAND){
        switch(LOWORD(w)){
        case IDCANCEL:EndDialog(d,0);return TRUE;
        case 603:SetDlgItemInt(d,602,1+unsigned(GetTickCount64()%999999999),FALSE);return TRUE;
        case IDOK:{
            BOOL ok{};
            unsigned n=GetDlgItemInt(d,602,&ok,FALSE);
            if(!ok||!n||n>999999999){MessageBeep(MB_ICONWARNING);return TRUE;}
            *reinterpret_cast<unsigned*>(GetWindowLongPtrW(d,GWLP_USERDATA))=n;
            if(ensureProfile())WritePrivateProfileStringW(game,L"ChestSeed",std::to_wstring(n).c_str(),profilePath().c_str());
            EndDialog(d,IDOK);return TRUE;
        }}
    }
    return FALSE;
}
#include "update.inc.hpp"
const wchar_t* caption(int id)const{
    if(id==Update)return update.label.c_str();
    const wchar_t* labels[]={installed?L"Start game":L"Choose game file",L"Settings",L"Randomizer",
                             L"Open save folder",L"Textures & mods",L"Save report"};
    return labels[id];
}
static int wide(RECT r){return r.right-r.left;}
static int high(RECT r){return r.bottom-r.top;}
struct Layout {
    RECT art{},pane{},box[Count]{};
    float scale{};
    int center{},top{};
    bool stacked{};
    int px(float n)const{return int(std::round(n*scale));}
};
static Layout layout(int width,int height,int dpi,bool ready){
    Layout l;
    // Keep the controls comfortably sized on ultrawide displays. Stack the
    // picture above them in portrait. Derive every edge in client pixels.
    const int smaller=std::min(width,height);
    float preferred=std::max(dpi/96.f,std::min(smaller/630.f,2.5f));
    l.stacked=height>width || (width<610 && height>=530);
    if(l.stacked){
        int split=std::clamp(height-int(487*preferred),height*32/100,height*57/100);
        l.art={0,0,width,split};l.pane={0,split,width,height};
    }else{
        int split=std::clamp(int(478*preferred),width*32/100,width*(width<650?62:53)/100);
        l.pane={0,0,split,height};l.art={split,0,width,height};
    }
    const int total=ready?346:400;
    l.scale=std::min({preferred,wide(l.pane)/424.f,high(l.pane)/float(total+30)});
    l.center=(l.pane.left+l.pane.right)/2;
    l.top=l.pane.top+(high(l.pane)-l.px(total))/2;
    int x=l.center-l.px(159),y=l.top+l.px(116),right=l.center+l.px(159);
    l.box[Start]={x,y,right,y+l.px(56)};
    l.box[Settings]={x,y+l.px(68),x+l.px(154),y+l.px(120)};
    l.box[Shuffle]={x+l.px(164),y+l.px(68),right,y+l.px(120)};
    for(int i=0;i<3;++i)
        l.box[Folder+i]={x+l.px(i*110),y+l.px(150),x+l.px(i*110+98),y+l.px(230)};
    // The artwork occupies the upper panel in portrait and the right panel
    // in landscape. Stay inside it even at the minimum client size.
    int margin=l.px(12),end=l.art.right-margin,base=l.art.bottom-margin;
    l.box[Update]={std::max<int>(l.art.left+margin,end-l.px(218)),base-l.px(38),end,base};
    return l;
}
Layout view;
void arrange(){
    RECT r{};GetClientRect(w,&r);
    if(!r.right||!r.bottom)return;
    view=layout(r.right,r.bottom,windowDpi(w),installed);
    auto batch=BeginDeferWindowPos(Count);
    constexpr UINT flags=SWP_NOACTIVATE|SWP_NOZORDER|SWP_NOCOPYBITS;
    for(int i=0;batch&&i<Count;i++){
        RECT b=view.box[i];
        batch=DeferWindowPos(batch,buttons[i],nullptr,b.left,b.top,wide(b),high(b),flags);
    }
    if(!batch||!EndDeferWindowPos(batch)){
        for(int i=0;i<Count;i++){
            RECT b=view.box[i];
            SetWindowPos(buttons[i],nullptr,b.left,b.top,wide(b),high(b),flags);
        }
    }
    RedrawWindow(w,nullptr,nullptr,RDW_INVALIDATE|RDW_ALLCHILDREN|RDW_NOERASE);
}
// A top-down BGRA buffer with an explicit pixel extent. DrawImage(image,x,y)
// uses physical DPI, so a bitmap may otherwise extend beyond its hit targets.
struct Surface {
    int width=0,height=0;
    std::vector<DWORD> pixels;
    BITMAPINFO info{};
    void size(int x,int y){
        if(width==x&&height==y)return;
        width=x;height=y;pixels.resize(size_t(x)*y);
        auto& h=info.bmiHeader;h.biSize=sizeof(h);h.biWidth=x;h.biHeight=-y;
        h.biPlanes=1;h.biBitCount=32;h.biCompression=BI_RGB;
    }
    template<class Draw> void render(Draw draw){
        Bitmap image(width,height,4*width,PixelFormat32bppPARGB,(BYTE*)pixels.data());
        Graphics g(&image);g.SetPageUnit(UnitPixel);g.SetSmoothingMode(SmoothingModeAntiAlias);
        draw(g);
    }
    void blit(HDC dc,int x,int y)const{
        SetDIBitsToDevice(dc,x,y,width,height,0,0,0,height,pixels.data(),&info,DIB_RGB_COLORS);
    }
};
Surface panel,buttonImage,filteredButton,sky,frame;
bool frameReady=false;
void artwork(HDC dc,RECT r,float time){
    constexpr int sw=1600,sh=640;
    if(!sky.width){
        grove.resize(sw,sh);
        sky.size(sw,sh);frame.size(sw,sh);
        sky.render([&](Graphics& g){g.DrawImage(grove.scene.get(),0,0,sw,sh);});
        grove.scene.reset();
    }
    if(!dragging || !frameReady){
        std::copy(sky.pixels.begin(),sky.pixels.end(),frame.pixels.begin());
        frame.render([&](Graphics& g){
            Grove::Canvas canvas(g,sw,sh);
            grove.animate(canvas,sw,sh,time,false);
            frameReady=true;
        });
    }
    // Crop from the sides at the clock/sword's center. At very wide
    // ratios extend the two quiet edges rather than cropping the subject.
    int width=wide(r),height=high(r);
    int visible=std::clamp(MulDiv(width,sh,height),1,sw);
    int span=std::min(width,MulDiv(sw,height,sh)),offset=(width-span)/2;
    int old=SetStretchBltMode(dc,dragging?COLORONCOLOR:HALFTONE);
    POINT origin{};SetBrushOrgEx(dc,0,0,&origin);
    auto stretch=[&](int x,int dst,int src,int n){
        if(dst>0)StretchDIBits(dc,r.left+x,r.top,dst,height,src,0,n,sh,frame.pixels.data(),
                               &frame.info,DIB_RGB_COLORS,SRCCOPY);
    };
    stretch(0,offset,0,1);
    stretch(offset,span,(sw-visible)/2,visible);
    stretch(offset+span,width-offset-span,sw-1,1);
    SetBrushOrgEx(dc,origin.x,origin.y,nullptr);SetStretchBltMode(dc,old);
}
void heading(Graphics& g){
    g.Clear(Color(paper));
    const float s=view.scale,c=view.center-view.pane.left,y=view.top-view.pane.top;
    auto line=[&](float top,float width,float height){
        return RectF(c-width*s/2,y+top*s,width*s,height*s);
    };
    Face::get(203).draw(g,moon?L"Majora’s Mask 3D":L"Ocarina of Time 3D",line(0,384,60),38*s,ivory);
    Face::get(204).draw(g,L"RECOMPILED",line(63,145,20),13*s,gold,.23f);
    Pen rule(Color(moon?0xff985566:0xff54765e),std::max(1.f,s));
    SolidBrush dot{Color(gold)};
    for(float side:{-1.f,1.f}){
        float x=c+side*80*s,v=y+73*s;
        g.DrawLine(&rule,x,v,c+side*136*s,v);
        PointF gem[]={{x,v-3*s},{x+3*s,v},{x,v+3*s},{x-3*s,v}};
        g.FillPolygon(&dot,gem,4);
    }
    if(!installed){
        auto& f=Face::get(204);
        auto muted=moon?0xffd5bddc:0xffb4d4cb;
        f.draw(g,moon?L"Choose a decrypted US or European Rev 1 file.":L"Choose a decrypted US Rev 1 file.",
               line(363,390,18),13*s,muted);
        f.draw(g,moon?L"Supported formats   ·   .cci and .3ds":L".cci or .3ds   ·   2.5 GB free space required",
               line(382,390,18),13*s,muted);
    }
}
void paint(){
    PAINTSTRUCT ps{};HDC dc=BeginPaint(w,&ps);
    if(!IsIconic(w)){
        RECT r=view.pane;
        if(wide(r)>0&&high(r)>0&&RectVisible(dc,&r)){
            panel.size(wide(r),high(r));
            panel.render([&](Graphics& g){heading(g);});
            panel.blit(dc,r.left,r.top);
        }
        r=view.art;
        if(wide(r)>0&&high(r)>0&&RectVisible(dc,&r))
            artwork(dc,r,prefs[k_motion]?(milliseconds()-birth)*.001f:0);
    }
    EndPaint(w,&ps);
}
// Simple vector icons stay sharp at fractional Windows scales.
static void symbol(Graphics& g,int id,float cx,float cy,float scale,DWORD tint){
    auto save=g.Save();g.TranslateTransform(cx,cy);g.ScaleTransform(scale,scale);
    Pen p(Color(tint),1.65f);p.SetLineJoin(LineJoinRound);
    p.SetLineCap(LineCapRound,LineCapRound,DashCapRound);
    if(id==Start){
        PointF pts[]={{-5,-8},{8,0},{-5,8}};
        SolidBrush fill{Color(tint)};g.FillPolygon(&fill,pts,3);
    }else if(id==Shuffle){
        g.DrawLine(&p,-8,-5,-4,-5);g.DrawLine(&p,-4,-5,4,5);g.DrawLine(&p,4,5,9,5);
        g.DrawLine(&p,-8,5,-4,5);g.DrawLine(&p,-4,5,4,-5);g.DrawLine(&p,4,-5,9,-5);
        for(int y:{-5,5}){g.DrawLine(&p,6,y-3,9,y);g.DrawLine(&p,6,y+3,9,y);}
    }else if(id==Settings){
        for(int i=-1;i<=1;++i){
            int x=i?-3:4,y=i*6;
            g.DrawLine(&p,-9,y,x-2,y);g.DrawLine(&p,x+2,y,9,y);
            g.DrawEllipse(&p,x-2,y-2,4,4);
        }
    }else if(id==Folder){
        PointF pts[]={{-10,7},{-10,-8},{-3,-8},{0,-5},{10,-5},{10,7}};
        g.DrawPolygon(&p,pts,6);g.DrawLine(&p,-10,-2,10,-2);
    }else if(id==Textures){
        g.DrawRectangle(&p,-10,-8,20,16);
        g.DrawEllipse(&p,3,-5,3,3);
        PointF hills[]={{-10,5},{-4,-2},{2,4},{5,1},{10,6}};
        g.DrawLines(&p,hills,5);
    }else{
        PointF page[]={{-7,-10},{2,-10},{7,-5},{7,10},{-7,10}};
        g.DrawPolygon(&p,page,5);
        for(int y=-2;y<=6;y+=4)g.DrawLine(&p,-3,y,y==6?1:3,y);
    }
    g.Restore(save);
}
void drawButton(const DRAWITEMSTRUCT& item){
    int id=int(item.CtlID)-FirstButton;
    int width=wide(item.rcItem),height=high(item.rcItem);
    if(id<0||id>=Count||width<1||height<1)return;
    const bool down=item.itemState&ODS_SELECTED;
    POINT mouse{};GetCursorPos(&mouse);ScreenToClient(item.hwndItem,&mouse);
    const bool key=nav&&(item.itemState&ODS_FOCUS);
    const bool hot=key||(!nav&&PtInRect(&item.rcItem,mouse));
    const bool start=id==Start,small=id>=Folder;
    const float s=view.scale;
    const DWORD tint=start?paper:ivory;
    DWORD bg=moon?0xff2d1c41:0xff102f32;
    if(hot)bg=moon?0xff523051:0xff20514c;
    if(down)bg=moon?0xff713e58:0xff326959;
    if(start)bg=down?gold:ivory;
    // Supersample the small vector controls on standard-density displays.
    int factor=s<1.5f?2:1;
    buttonImage.size(width*factor,height*factor);
    buttonImage.render([&](Graphics& g){
        g.Clear(Color(paper));
        g.ScaleTransform(float(factor),float(factor));
        RectF box(0,0,float(width),float(height));
        DWORD edge=key?accent:hot?ivory:start?gold:moon?0xff664268:0xff345356;
        surface(g,box,bg,edge,12*s,std::max(1.f,(key?2.5f:1.f)*s),start&&!hot&&!down);
        if(key&&start){
            auto r=box;r.Inflate(-4*s,-4*s);
            surface(g,r,0,paper,8*s,std::max(1.f,s));
        }
        auto& f=Face::get(204);
        const wchar_t* labels[]={caption(Start),L"Settings",L"Randomizer",L"Saves",L"Mods",L"Report"};
        const float delta=down?s:0.f;
        if(id==Update){
            f.draw(g,caption(id),RectF(7*s,delta,width-14*s,float(height)),14*s,
                   update.next.empty()?ivory:gold);
        }else if(small){
            symbol(g,id,width*.5f,27*s+delta,s,gold);
            f.draw(g,labels[id],RectF(2*s,44*s+delta,width-4*s,24*s),14*s,tint);
        }else{
            float size=(start?19:17)*s;
            float length=f.measure(labels[id],std::round(size));
            symbol(g,id,(width-length)*.5f-8*s,height*.5f+delta,s,start?tint:gold);
            f.draw(g,labels[id],RectF(34*s,delta,width-38*s,float(height)),size,tint);
        }
    });
    if(factor==1)buttonImage.blit(item.hDC,item.rcItem.left,item.rcItem.top);
    else{
        // Some drivers implement HALFTONE as nearest-neighbor for a DIB.
        // Resolve the 2x raster here so lettering and arcs use the same filter.
        filteredButton.size(width,height);
        for(int y=0;y<height;++y){
            const auto* row=buttonImage.pixels.data()+size_t(y)*4*width;
            for(int x=0;x<width;++x,row+=2){
                const auto* next=row+2*width;
                auto pair=[&](int shift){
                    constexpr DWORD mask=0xff00ff;
                    auto sum=((row[0]>>shift)&mask)+((row[1]>>shift)&mask)+
                             ((next[0]>>shift)&mask)+((next[1]>>shift)&mask);
                    return (((sum+0x020002)>>2)&mask)<<shift;
                };
                filteredButton.pixels[y*width+x]=pair(0)|pair(8);
            }
        }
        filteredButton.blit(item.hDC,item.rcItem.left,item.rcItem.top);
    }
}
void choose(int id){
    if(modal||done)return;
    modal=true;
    if(id==Start){
        if(installed)play=done=true;
        else{
            selectedFile.assign(32768,0);
            OPENFILENAMEW file{sizeof(file)};
            file.hwndOwner=w;file.lpstrFile=selectedFile.data();file.nMaxFile=DWORD(selectedFile.size());
            file.lpstrTitle=moon?L"Select Majora's Mask 3D (USA or Europe, Rev 1)":L"Select Ocarina of Time 3D (USA, Rev 1)";
            file.lpstrFilter=L"Cartridge files\0*.3ds;*.cci\0All files\0*.*\0";
            file.Flags=OFN_FILEMUSTEXIST|OFN_NOCHANGEDIR|OFN_EXPLORER;
            if(GetOpenFileNameW(&file))play=done=true;
            else if(CommDlgExtendedError())MessageBoxW(w,L"Unable to open the file picker.",L"Choose game file",MB_ICONERROR);
        }
    }else if(id==Update){
        update.click(buttons[Update]);
    }else if(id==Shuffle){
        if(!installed)MessageBoxW(w,L"Finish importing your game first.",L"Randomizer",MB_OK);
        else if(DialogBoxParamW(GetModuleHandleW(nullptr),MAKEINTRESOURCEW(601),w,seedProc,
                               reinterpret_cast<LPARAM>(&seed))==IDOK)play=done=true;
    }else if(id==Settings)settingsWindow(w);
    else if(id==Reports)exportReport();
    else if(id==Folder||id==Textures){
        auto path=home()/(id==Folder?L"saves":L"textures");
        std::error_code ec;std::filesystem::create_directories(path,ec);
        if(ec||(INT_PTR)ShellExecuteW(w,L"open",path.c_str(),nullptr,nullptr,SW_SHOWNORMAL)<=32)
            MessageBoxW(w,L"Could not open folder.",L"Folder",MB_ICONERROR);
    }
    modal=false;lastPad=0xffff;
    if(!done&&w){
        if(buttons[focus])SetFocus(buttons[focus]);
        RedrawWindow(w,nullptr,nullptr,RDW_INVALIDATE|RDW_ALLCHILDREN);
    }
}
void navigate(int id){
    nav=true;focus=(id+Count)%Count;
    if(tracked)InvalidateRect(tracked,nullptr,FALSE);
    SetFocus(buttons[focus]);InvalidateRect(buttons[focus],nullptr,FALSE);
}
bool key(int k,bool repeat=false){
    if(modal||done)return false;
    switch(k){
    case VK_F2:if(!repeat)choose(Settings);break;
    case VK_ESCAPE:done=true;break;
    case VK_UP:navigate(focus==Update?Reports:focus>=Folder?Shuffle:focus==Start?Update:focus-1);break;
    case VK_DOWN:navigate(focus==Update?Start:focus>=Folder?Update:focus+1);break;
    case VK_TAB:navigate(focus+((GetKeyState(VK_SHIFT)&0x8000)?-1:1));break;
    case VK_LEFT:navigate(focus-1);break;
    case VK_RIGHT:navigate(focus+1);break;
    case VK_RETURN:if(!repeat)choose(focus);break;
    default:return false;
    }
    return true;
}
void pad(){
    XINPUT_STATE s{};if(XInputGetState(0,&s)!=ERROR_SUCCESS){lastPad=0;return;}
    WORD now=s.Gamepad.wButtons,b=now&~lastPad;lastPad=now;
    constexpr int keys[]={VK_UP,VK_DOWN,VK_LEFT,VK_RIGHT};
    for(int i=0;i<4;++i)if(b&(1<<i)){key(keys[i]);return;}
    if(b&XINPUT_GAMEPAD_A)key(VK_RETURN);
    else if(b&XINPUT_GAMEPAD_B)key(VK_ESCAPE);
}
static LRESULT CALLBACK proc(HWND h,UINT msg,WPARAM k,LPARAM v){
    auto p=(Menu*)GetWindowLongPtrW(h,GWLP_USERDATA);
    if(msg==WM_NCCREATE){
        p=(Menu*)((CREATESTRUCTW*)v)->lpCreateParams;
        SetWindowLongPtrW(h,GWLP_USERDATA,LONG_PTR(p));p->w=h;
    }
    if(ignoreContact(msg,k))return 0;
    if(p)switch(msg){
    case WM_CREATE:
        for(int i=0;i<Count;++i){
            p->buttons[i]=CreateWindowW(L"BUTTON",p->caption(i),WS_CHILD|WS_VISIBLE|WS_TABSTOP|BS_OWNERDRAW|BS_NOTIFY,
                0,0,1,1,h,HMENU(INT_PTR(FirstButton+i)),GetModuleHandleW(nullptr),nullptr);
            if(!p->buttons[i])return -1;
        }
        p->arrange();return 0;
    case WM_GETMINMAXINFO:{
        int dpi=windowDpi(h);
        auto limits=(MINMAXINFO*)v;
        MONITORINFO mon{sizeof(mon)};
        if(GetMonitorInfoW(MonitorFromWindow(h,MONITOR_DEFAULTTONEAREST),&mon))
            limits->ptMinTrackSize={std::min(wide(mon.rcWork),MulDiv(500,dpi,96)),
                                    std::min(high(mon.rcWork),MulDiv(390,dpi,96))};
        return 0;}
    case WM_DPICHANGED:{
        p->windowIcons.apply(h,LOWORD(k));
        RECT r=*(RECT*)v;
        SetWindowPos(h,nullptr,r.left,r.top,wide(r),high(r),SWP_NOACTIVATE|SWP_NOZORDER);
        p->arrange();return 0;}
    case WM_SIZE:if(k!=SIZE_MINIMIZED)p->arrange();return 0;
    case WM_ENTERSIZEMOVE:p->dragging=true;return 0;
    case WM_EXITSIZEMOVE:p->dragging=false;p->arrange();return 0;
    case WM_ERASEBKGND:return 1;
    case WM_PAINT:p->paint();return 0;
    case WM_DRAWITEM:if(k>=FirstButton&&k<FirstButton+Count){p->drawButton(*(DRAWITEMSTRUCT*)v);return TRUE;}break;
    case WM_SETFOCUS:if(p->buttons[p->focus])SetFocus(p->buttons[p->focus]);return 0;
    case WM_COMMAND:{
        int i=int(LOWORD(k))-FirstButton;
        if(i>=0&&i<Count&&HWND(v)==p->buttons[i]){
            if(HIWORD(k)==BN_SETFOCUS)p->focus=i;
            if(HIWORD(k)==BN_CLICKED){p->focus=i;p->choose(i);}
            return 0;
        }
        break;}
    case WM_TIMER:
        if(k==1)p->update.poll(p->buttons[Update]);
        if(k==1&&!p->modal&&!p->dragging&&!IsIconic(h)&&GetForegroundWindow()==h){
            p->pad();
            if(p->prefs[k_motion])InvalidateRect(h,&p->view.art,FALSE);
        }
        return 0;
    case WM_SETCURSOR:if(LOWORD(v)==HTCLIENT){SetCursor(p->cursor);return TRUE;}break;
    case WM_CLOSE:p->done=true;return 0;
    }
    return DefWindowProcW(h,msg,k,v);
}
bool run(HWND owner,bool ready){
    installed=ready;inGame=!!owner;
    if(owner){settingsWindow(owner);return false;}
    LauncherDpi aware;
    birth=milliseconds();
    WNDCLASSW wc{};wc.hInstance=GetModuleHandleW(nullptr);
    cursor=(HCURSOR)LoadImageW(wc.hInstance,MAKEINTRESOURCEW(101),IMAGE_CURSOR,0,0,LR_DEFAULTSIZE|LR_SHARED);
    if(!cursor)cursor=LoadCursorW(nullptr,MAKEINTRESOURCEW(32512));
    wc.lpszClassName=L"RecompiledMenu";wc.hCursor=cursor;wc.lpfnWndProc=proc;
    wc.hIcon=AppIcons::classIcon();
    wc.style=CS_HREDRAW|CS_VREDRAW;
    RegisterClassW(&wc);
    constexpr DWORD style=WS_OVERLAPPEDWINDOW|WS_CLIPCHILDREN;
    HWND h=CreateWindowW(wc.lpszClassName,moon?L"Majora’s Mask 3D Recompiled":L"Ocarina of Time 3D Recompiled",
        style,CW_USEDEFAULT,CW_USEDEFAULT,960,600,nullptr,nullptr,wc.hInstance,this);
    if(!h)return false;
    windowIcons.apply(h);
    MONITORINFO mon{sizeof(mon)};GetMonitorInfoW(MonitorFromWindow(h,MONITOR_DEFAULTTONEAREST),&mon);
    RECT work=mon.rcWork;
    int a=std::min(wide(work)*9/10,MulDiv(1120,windowDpi(h),96));
    int b=std::min(high(work)*9/10,std::max(MulDiv(530,windowDpi(h),96),a*3/5));
    SetWindowPos(h,nullptr,work.left+(wide(work)-a)/2,work.top+(high(work)-b)/2,a,b,SWP_NOZORDER);
    SetTimer(h,1,33,nullptr);ShowWindow(h,SW_SHOW);UpdateWindow(h);
    update.click(buttons[Update]);
    MSG m{};
    while(!done&&GetMessageW(&m,nullptr,0,0)>0){
        if(m.hwnd==h||IsChild(h,m.hwnd)){
            if(ignoreContact(m.message,m.wParam))continue;
            if(m.message==WM_KEYDOWN&&m.wParam==VK_F11){
                if(!(m.lParam&(1<<30)))fullscreen.toggle(h);
                continue;
            }
            if(m.message==WM_KEYDOWN&&key(int(m.wParam),m.lParam&(1<<30)))continue;
            if(m.message==WM_MOUSEMOVE&&m.hwnd!=h&&tracked!=m.hwnd){
                if(nav){nav=false;InvalidateRect(buttons[focus],nullptr,FALSE);}
                tracked=m.hwnd;
                TRACKMOUSEEVENT track{sizeof(track),TME_LEAVE,m.hwnd,0};TrackMouseEvent(&track);
                InvalidateRect(m.hwnd,nullptr,FALSE);
            }
            if(m.message==WM_MOUSELEAVE){
                if(tracked==m.hwnd)tracked=nullptr;
                InvalidateRect(m.hwnd,nullptr,FALSE);
            }
            if(m.message==WM_LBUTTONDOWN){nav=false;InvalidateRect(buttons[focus],nullptr,FALSE);}
        }
        TranslateMessage(&m);DispatchMessageW(&m);
    }
    KillTimer(h,1);DestroyWindow(h);w=nullptr;
    return play;
}
