// SPDX-License-Identifier: GPL-2.0-or-later
// Owned modal Win32 window. USER32 handles list scrolling, clipping and
// keyboard selection. Each WM_DRAWITEM paints one row into a reusable DC.
struct SettingsWindow {
    Menu& menu;
    AppIcons windowIcons;
    HWND window{},list{},owner{};
    WNDPROC original{};
    HFONT small{},bold{},heading{};
    HBRUSH background{};
    HDC buffer{};
    HBITMAP bitmap{};
    HGDIOBJ oldBitmap{};
    int dpi=96, W=0,H=0,rail=0,row=0,drag=-1,pressed=-1,part=-1;
    bool closed=false,leave=false;
    WORD last=0xffff;
    ULONGLONG retryPad=0;
    enum {Section=101,Reset=120,Exit,Accept,List,Bindings};
    #include "binding_editor.inc.hpp"
    static constexpr COLORREF base=RGB(23,26,32),panel=RGB(31,35,42),line=RGB(48,54,63),
        bright=RGB(243,244,247),soft=RGB(183,191,202),muted=RGB(105,115,126),
        active=moon?RGB(69,46,67):RGB(33,65,61),
        highlight=moon?RGB(249,171,206):RGB(136,229,190);
    int px(int n)const{return MulDiv(n,dpi,96);}
    HFONT font(int n,int weight){
        return CreateFontW(-px(n),0,0,0,weight,0,0,0,DEFAULT_CHARSET,OUT_DEFAULT_PRECIS,
            CLIP_DEFAULT_PRECIS,CLEARTYPE_QUALITY,DEFAULT_PITCH,L"Segoe UI");
    }
    static void fill(HDC dc,RECT r,COLORREF color){
        SetDCBrushColor(dc,color);FillRect(dc,&r,(HBRUSH)GetStockObject(DC_BRUSH));
    }
    void roundBox(HDC dc,RECT r,COLORREF color,int radius=7){
        auto pen=SelectObject(dc,GetStockObject(NULL_PEN));
        auto brush=SelectObject(dc,GetStockObject(DC_BRUSH));
        SetDCBrushColor(dc,color);
        RoundRect(dc,r.left,r.top,r.right+1,r.bottom+1,px(radius*2),px(radius*2));
        SelectObject(dc,pen);SelectObject(dc,brush);
    }
    void label(HDC dc,RECT r,const wchar_t* str,HFONT face,COLORREF color,UINT align=DT_LEFT){
        auto old=SelectObject(dc,face);
        SetBkMode(dc,TRANSPARENT);SetTextColor(dc,color);
        DrawTextW(dc,str,-1,&r,DT_SINGLELINE|DT_VCENTER|DT_NOPREFIX|DT_END_ELLIPSIS|align);
        SelectObject(dc,old);
    }
    void header(HDC dc){
        fill(dc,{0,0,W,H},base);fill(dc,{0,0,rail,H},panel);
        label(dc,{px(20),0,rail,px(69)},L"Settings",heading,bright);
        label(dc,{rail+px(20),px(4),W,px(48)},editing?(padPage?L"Controller bindings":L"Keyboard and mouse bindings"):sectionNames[menu.tab],heading,bright);
        const wchar_t* hint=L"";
        switch(menu.tab){
        case 0:hint=L"Open an effect to adjust its settings.";break;
        case 1:hint=L"Edit bindings below or press B.    F1  Mouse look    •    L3 + R3  Settings";break;
        case 2:hint=L"Adjust game audio and effects.";break;
        case 3:hint=L"Adjust the camera and aiming response.";break;
        case 4:hint=moon?L"ZR + X or Y   Quick items     •     ZR + A   Instrument     •     ZL   Pictograph Box":
            L"Use ZL or ZR in the inventory to assign a quick item.";break;
        case 5:hint=L"Customize difficulty and recovery.";break;
        }
        if(editing)hint=waiting?L"Press the new input. Esc cancels. An assigned input swaps actions.":
            padPage?L"A to change  •  LB / RB to switch  •  Left stick moves  •  Right stick aims":
            L"Click an action, then press a key or mouse button. Tab switches device.";
        label(dc,{rail+px(20),px(40),W-px(12),px(66)},hint,small,soft);
        fill(dc,{px(19),H-px(201),rail-px(19),H-px(201)+1},line);
        auto shortcut=[&](int offset,const wchar_t* key,const wchar_t* action){
            int y=H-px(offset);
            label(dc,{px(20),y,px(65),y+px(23)},key,small,highlight);
            label(dc,{px(66),y,rail-px(8),y+px(23)},action,small,soft);
        };
        shortcut(185,L"Tab",L"Section");
        shortcut(159,L"Enter",L"Open");
        shortcut(133,L"Space",L"Toggle");
        shortcut(107,L"Esc",L"Save & close");
        label(dc,{px(20),H-px(61),rail,H-px(35)},game,bold,highlight);
        label(dc,{px(20),H-px(38),rail,H-px(16)},L"RECOMPILED",small,soft);
        fill(dc,{rail,H-px(65),W,H-px(65)+1},line);
    }
    RECT speedRect(int w,int h,int i)const{
        const int x=w-px(256)+i*px(81);
        return {x,px(8),x+px(76),h-px(8)};
    }
    int speedAt(int x)const{
        RECT client{};GetClientRect(list,&client);
        for(int i=0;i<3;++i){
            auto r=speedRect(client.right,row,i);
            if(x>=r.left && x<r.right)return i;
        }
        return -1;
    }
    bool range(int key)const{return rows[key].high-rows[key].low>6;}
    void draw(const DRAWITEMSTRUCT& o){
        if(o.itemID==UINT(-1)&&o.CtlID==List)return;
        int w=o.rcItem.right-o.rcItem.left,h=o.rcItem.bottom-o.rcItem.top;
        RECT area{0,0,w,h};
        HDC dc=buffer;
        if(o.CtlID!=List){
            bool section=o.CtlID>=Section&&o.CtlID<Section+Sections;
            bool current=section&&int(o.CtlID)==Section+menu.tab;
            bool primary=o.CtlID==Accept;
            fill(dc,area,section?panel:base);
            auto bg=(o.itemState&ODS_SELECTED)?muted:current?active:primary?highlight:section?panel:line;
            roundBox(dc,area,bg);
            wchar_t title[80]{};GetWindowTextW(o.hwndItem,title,80);
            if(current)roundBox(dc,{0,px(10),px(3),h-px(10)},highlight,2);
            label(dc,{section?px(14):0,0,w,h},title,bold,primary?base:current?highlight:bright,section?DT_LEFT:DT_CENTER);
            if(o.itemState&ODS_FOCUS){InflateRect(&area,-3,-3);DrawFocusRect(dc,&area);}
        }else{
            if(editing){
                int i=int(o.itemID);if(i<0||i>=actions())return;
                wchar_t title[96]{};SendMessageW(list,LB_GETTEXT,i,(LPARAM)title);
                auto name=BindingMap::display(padPage,menu.prefs.binding(padPage,i));
                fill(dc,area,base);
                roundBox(dc,{0,1,w-px(3),h-2},o.itemState&ODS_SELECTED?active:panel);
                label(dc,{px(19),0,w*3/5,h},title,bold,bright);
                label(dc,{w*3/5,0,w-px(20),h},waiting&&i==selectedAction?L"Listening…":name.c_str(),bold,highlight,DT_RIGHT);
                BitBlt(o.hDC,o.rcItem.left,o.rcItem.top,w,h,dc,0,0,SRCCOPY);
                return;
            }
            if(o.itemID>=menu.order.size())return;
            const int key=menu.order[o.itemID],v=menu.prefs.v[key];
            const auto& c=menu.item(key);
            const auto& r=rows[key];
            const bool selected=o.itemState&ODS_SELECTED;
            fill(dc,area,base);
            roundBox(dc,{0,1,w-px(3),h-2},selected?active:c.owner>=0?base:panel);
            int left=px(c.owner>=0?43:31),mid=h/2;
            if(c.group){
                int x=px(16),s=px(4);
                POINT a[]={{x-s,mid-s},{x+s,mid},{x-s,mid+s}};
                if(menu.expanded[key]){
                    a[0]={x-s,mid-s/2};a[1]={x,mid+s};a[2]={x+s,mid-s/2};
                }
                auto pen=CreatePen(PS_SOLID,px(2),highlight);
                auto old=SelectObject(dc,pen);Polyline(dc,a,3);SelectObject(dc,old);DeleteObject(pen);
            }
            int right=w-px(18),limit=right-px(key==k_textRate?248:r.high==1?58:range(key)?214:175);
            bool hint=c.hint&&*c.hint;
            label(dc,{left,0,limit,hint?mid+px(4):h},c.title,bold,bright);
            if(hint)label(dc,{left,mid-px(5),limit,h-px(2)},c.hint,small,soft);
            if(key==k_textRate){
                for(int i=0;i<3;++i){
                    auto cell=speedRect(w,h,i);
                    roundBox(dc,cell,i==v?highlight:line,8);
                    label(dc,cell,Menu::speedName(i),bold,i==v?base:bright,DT_CENTER);
                }
            }else if(r.high==1){
                bool on=v!=0;
                int x=right-px(38),radius=px(7),cx=on?right-px(10):x+px(10);
                roundBox(dc,{x,mid-px(10),right,mid+px(10)},on?highlight:muted,10);
                roundBox(dc,{cx-radius,mid-radius,cx+radius,mid+radius},on?base:bright,7);
            }else if(range(key)){
                int start=w-px(216),end=w-px(89);
                int x=start+MulDiv(v-r.low,end-start,r.high-r.low);
                fill(dc,{start,mid-px(2),end,mid+px(2)},muted);
                fill(dc,{start,mid-px(2),x,mid+px(2)},highlight);
                roundBox(dc,{x-px(6),mid-px(6),x+px(6),mid+px(6)},highlight,6);
                label(dc,{end+px(9),0,right,h},menu.value(key).c_str(),bold,highlight,DT_RIGHT);
            }else{
                label(dc,{limit,0,right-px(20),h},menu.value(key).c_str(),bold,highlight,DT_RIGHT);
                int x=right-px(7),a=px(4);
                POINT arrow[]={{x-a,mid-a/2},{x+a,mid-a/2},{x,mid+a}};
                auto pen=SelectObject(dc,GetStockObject(NULL_PEN));
                auto brush=SelectObject(dc,GetStockObject(DC_BRUSH));
                SetDCBrushColor(dc,soft);Polygon(dc,arrow,3);
                SelectObject(dc,pen);SelectObject(dc,brush);
            }
        }
        BitBlt(o.hDC,o.rcItem.left,o.rcItem.top,w,h,dc,0,0,SRCCOPY);
    }
    void refresh(bool keep){
        const int first=keep?int(SendMessageW(list,LB_GETTOPINDEX,0,0)):0;
        SendMessageW(list,WM_SETREDRAW,FALSE,0);
        SendMessageW(list,LB_RESETCONTENT,0,0);
        for(int i:menu.order)SendMessageW(list,LB_ADDSTRING,0,(LPARAM)menu.item(i).title);
        SendMessageW(list,LB_SETTOPINDEX,first,0);
        SendMessageW(list,LB_SETCURSEL,std::find(menu.order.begin(),menu.order.end(),menu.selection)-menu.order.begin(),0);
        SendMessageW(list,WM_SETREDRAW,TRUE,0);
        RedrawWindow(list,nullptr,nullptr,RDW_INVALIDATE|RDW_FRAME|RDW_ERASE);
        SetFocus(list);
    }
    void section(int tab){
        if(editing)editBindings(false);
        menu.section(tab);refresh(false);
        ShowWindow(GetDlgItem(window,Bindings),menu.tab==1?SW_SHOW:SW_HIDE);
        RedrawWindow(window,nullptr,nullptr,RDW_INVALIDATE|RDW_ALLCHILDREN);
    }
    void changed(){
        RECT r{};
        auto n=SendMessageW(list,LB_GETCURSEL,0,0);
        if(SendMessageW(list,LB_GETITEMRECT,n,(LPARAM)&r)!=LB_ERR)InvalidateRect(list,&r,FALSE);
        if(menu.selection==k_arrowMove)InvalidateRect(window,nullptr,FALSE);
    }
    void expand(){
        auto& open=menu.expanded[menu.selection];open=!open;menu.rebuild();refresh(true);
        if(open){
            int selected=int(SendMessageW(list,LB_GETCURSEL,0,0));
            RECT r{};GetClientRect(list,&r);
            if(selected+1>=SendMessageW(list,LB_GETTOPINDEX,0,0)+r.bottom/row)
                SendMessageW(list,LB_SETTOPINDEX,selected,0);
        }
    }
    void change(int amount){menu.change(amount);changed();}
    void slide(int x){
        if(drag<0)return;
        RECT rc{};GetClientRect(list,&rc);
        auto& r=rows[drag];
        int span=px(216)-px(89);
        int value=r.low+MulDiv(std::clamp(x-int(rc.right)+px(216),0,span),r.high-r.low,span);
        if(menu.prefs.v[drag]!=value){menu.prefs.v[drag]=value;changed();}
    }
    void choices(){
        int i=menu.selection;
        if(rows[i].high==1){change(1);return;}
        if(range(i))return;
        HMENU popup=CreatePopupMenu();
        const auto save=menu.prefs.v[i];
        for(int v=rows[i].low;v<=rows[i].high;v++){
            menu.prefs.v[i]=v;
            AppendMenuW(popup,MF_STRING|(v==save?MF_CHECKED:0),1+v-rows[i].low,menu.value(i).c_str());
        }
        menu.prefs.v[i]=save;
        RECT r{};SendMessageW(list,LB_GETITEMRECT,SendMessageW(list,LB_GETCURSEL,0,0),(LPARAM)&r);
        POINT pt{r.right-px(12),r.bottom};ClientToScreen(list,&pt);
        int id=TrackPopupMenu(popup,TPM_RIGHTALIGN|TPM_RETURNCMD,pt.x,pt.y,0,window,nullptr);
        DestroyMenu(popup);
        if(id){menu.prefs.v[i]=rows[i].low+id-1;changed();}
    }
    int hit(LPARAM pos){
        auto index=SendMessageW(list,LB_ITEMFROMPOINT,0,pos);
        if(HIWORD(index)||LOWORD(index)>=(editing?actions():menu.order.size()))return -1;
        RECT r{};SendMessageW(list,LB_GETITEMRECT,LOWORD(index),(LPARAM)&r);
        return PtInRect(&r,{GET_X_LPARAM(pos),GET_Y_LPARAM(pos)})?LOWORD(index):-1;
    }
    static LRESULT CALLBACK listProc(HWND h,UINT msg,WPARAM k,LPARAM v){
        auto& a=*(SettingsWindow*)GetWindowLongPtrW(h,GWLP_USERDATA);
        if(ignoreContact(msg,k))return 0;
        if(msg==WM_LBUTTONDOWN||msg==WM_LBUTTONDBLCLK){
            int n=a.hit(v);if(n<0)return 0;
            SetFocus(h);SendMessageW(h,LB_SETCURSEL,n,0);
            if(a.editing){a.beginCapture(n);return 0;}
            int i=a.menu.selection=a.menu.order[n];
            RECT rc{};GetClientRect(h,&rc);int x=GET_X_LPARAM(v);
            if(a.range(i)&&x>=rc.right-a.px(225)&&x<rc.right-a.px(78)){
                a.drag=i;a.slide(x);
            }else{
                a.pressed=n;
                a.part=i==k_textRate?a.speedAt(x):int(a.menu.item(i).group&&x<rc.right-a.px(75));
            }
            SetCapture(h);return 0;
        }
        if(msg==WM_MOUSEMOVE&&a.drag>=0){a.slide(GET_X_LPARAM(v));return 0;}
        if(msg==WM_LBUTTONUP){
            int n=a.pressed,expand=a.part;
            if(a.drag>=0)a.slide(GET_X_LPARAM(v));
            if(GetCapture()==h)ReleaseCapture();
            if(n>=0&&n==a.hit(v)){
                if(a.menu.order[n]==k_textRate && expand>=0){
                    if(a.speedAt(GET_X_LPARAM(v))==expand){
                        a.menu.prefs.v[k_textRate]=expand;
                        a.changed();
                    }
                }else if(expand>0)a.expand();else a.choices();
            }
            return 0;
        }
        if(msg==WM_CAPTURECHANGED)a.drag=a.pressed=-1;
        return CallWindowProcW(a.original,h,msg,k,v);
    }
    void finish(bool exit){
        if(exit&&MessageBoxW(window,L"Leave the game and return to the title? Unsaved progress will be lost.",
                L"Leave game",MB_YESNO|MB_DEFBUTTON2|MB_ICONWARNING)!=IDYES)return;
        if(!menu.prefs.save()){MessageBoxW(window,L"Could not write desktop.ini.",L"Settings",MB_ICONERROR);return;}
        leave=exit;closed=true;
    }
    void reset(){
        if(editing){
            auto& row=menu.prefs.mapping.custom[padPage];
            std::fill(std::begin(row),std::end(row),0);
            bindInput(0);return;
        }
        menu.reset(menu.selection);InvalidateRect(list,nullptr,FALSE);InvalidateRect(window,nullptr,FALSE);SetFocus(list);
    }
    bool key(int k){
        if(editing&&bindingKey(k))return true;
        if(!editing && menu.tab==1 && k=='B'){editBindings(true);return true;}
        if(k==VK_ESCAPE||k==VK_F2){finish(false);return true;}
        if(drag>=0 || pressed>=0)return true;
        if(k==VK_TAB){section(menu.tab+((GetKeyState(VK_SHIFT)&0x8000)?-1:1));return true;}
        if(k==VK_HOME){reset();return true;}
        if(k==VK_UP||k==VK_DOWN||k==VK_PRIOR||k==VK_NEXT){
            SetFocus(list);SendMessageW(list,WM_KEYDOWN,k,0);return true;
        }
        if(k==VK_RETURN||k==VK_SPACE||k==VK_LEFT||k==VK_RIGHT){
            int i=menu.selection;
            if(menu.item(i).group && (k==VK_RETURN ||
               (k==VK_RIGHT&&!menu.expanded[i]) || (k==VK_LEFT&&menu.expanded[i])))expand();
            else if(k==VK_RETURN||k==VK_SPACE)choices();
            else change(k==VK_LEFT?-1:1);
            return true;
        }
        return false;
    }
    void poll(){
        if(GetTickCount64()<retryPad)return;
        XINPUT_STATE state{};
        if(XInputGetState(0,&state)!=ERROR_SUCCESS){retryPad=GetTickCount64()+500;last=0;return;}
        WORD now=state.Gamepad.wButtons,down=now&~last;last=now;
        if(editing){padCapture(state.Gamepad);return;}
        if(menu.tab==1 && (down&XINPUT_GAMEPAD_Y)){editBindings(true,true);return;}
        if(down&XINPUT_GAMEPAD_B){finish(false);return;}
        if(down&XINPUT_GAMEPAD_RIGHT_SHOULDER)section(menu.tab+1);
        if(down&XINPUT_GAMEPAD_LEFT_SHOULDER)section(menu.tab-1);
        constexpr int keys[]={VK_UP,VK_DOWN,VK_LEFT,VK_RIGHT};
        for(int i=0;i<4;i++)if(down&(1<<i))key(keys[i]);
        if(down&XINPUT_GAMEPAD_A){
            int i=menu.selection;
            if(rows[i].high!=1 && !range(i) && menu.prefs.v[i]==rows[i].high){
                menu.prefs.v[i]=rows[i].low;changed();
            }else change(1);
        }
        if(down&XINPUT_GAMEPAD_X)key(VK_PRIOR);
        if(down&XINPUT_GAMEPAD_Y)key(VK_NEXT);
    }
    static LRESULT CALLBACK proc(HWND w,UINT msg,WPARAM k,LPARAM v){
        auto p=(SettingsWindow*)GetWindowLongPtrW(w,GWLP_USERDATA);
        if(msg==WM_NCCREATE){
            p=(SettingsWindow*)((CREATESTRUCTW*)v)->lpCreateParams;
            SetWindowLongPtrW(w,GWLP_USERDATA,LONG_PTR(p));p->window=w;
        }
        if(ignoreContact(msg,k))return 0;
        if(p)switch(msg){
        case WM_DPICHANGED:p->windowIcons.apply(w,LOWORD(k));break;
        case WM_CLOSE:p->finish(false);return 0;
        case WM_ERASEBKGND:return 1;
        case WM_CTLCOLORLISTBOX:return LRESULT(p->background);
        case WM_DRAWITEM:p->draw(*(DRAWITEMSTRUCT*)v);return TRUE;
        case WM_MEASUREITEM:((MEASUREITEMSTRUCT*)v)->itemHeight=p->row;return TRUE;
        case WM_PAINT:{
            PAINTSTRUCT ps;HDC dc=BeginPaint(w,&ps);p->header(dc);EndPaint(w,&ps);return 0;}
        case WM_TIMER:if(GetForegroundWindow()==w && p->drag<0 && p->pressed<0)p->poll();return 0;
        case WM_COMMAND:{
            int id=LOWORD(k);
            if(id==List&&HIWORD(k)==LBN_SELCHANGE){
                int n=int(SendMessageW(p->list,LB_GETCURSEL,0,0));
                if(!p->editing&&n>=0&&size_t(n)<p->menu.order.size())p->menu.selection=p->menu.order[n];
            }else if(id>=Section&&id<Section+Sections)p->section(id-Section);
            else if(id==Bindings)p->editBindings(true,p->editing&&!p->padPage);
            else if(id==Accept&&p->editing)p->editBindings(false);
            else if(id==Reset)p->reset();
            else if(id==Accept||id==Exit)p->finish(id==Exit);
            return 0;}
        }
        return DefWindowProcW(w,msg,k,v);
    }
    ~SettingsWindow(){
        if(buffer){SelectObject(buffer,oldBitmap);DeleteDC(buffer);}
        for(HGDIOBJ o:{HGDIOBJ(small),HGDIOBJ(bold),HGDIOBJ(heading),HGDIOBJ(background),HGDIOBJ(bitmap)})
            if(o)DeleteObject(o);
    }
    bool run(HWND parent){
        owner=parent;
        WNDCLASSW wc{};wc.hInstance=GetModuleHandleW(nullptr);wc.lpfnWndProc=proc;
        wc.lpszClassName=L"RecompiledSettings";wc.hCursor=LoadCursorW(nullptr,MAKEINTRESOURCEW(32512));
        wc.hIcon=AppIcons::classIcon();
        RegisterClassW(&wc);
        RECT r{};GetWindowRect(parent,&r);
        MONITORINFO mon{sizeof(mon)};GetMonitorInfoW(MonitorFromWindow(parent,MONITOR_DEFAULTTONEAREST),&mon);
        RECT work=mon.rcWork;
        int sw=work.right-work.left,sh=work.bottom-work.top;
        HDC screen=GetDC(parent);
        dpi=std::min({windowDpi(parent),std::max(60,(sw-36)*96/824),std::max(60,(sh-64)*96/610)});
        W=px(824);rail=px(166);row=px(50);H=px(138)+9*row;
        small=font(13,400);bold=font(14,600);heading=font(22,600);
        background=CreateSolidBrush(base);
        buffer=CreateCompatibleDC(screen);bitmap=CreateCompatibleBitmap(screen,W,row);
        oldBitmap=SelectObject(buffer,bitmap);ReleaseDC(parent,screen);
        constexpr DWORD style=WS_CAPTION|WS_SYSMENU|WS_POPUP|WS_CLIPCHILDREN;
        RECT box{0,0,W,H};AdjustWindowRectEx(&box,style,FALSE,WS_EX_DLGMODALFRAME);
        int width=box.right-box.left,height=box.bottom-box.top;
        int x=std::clamp((r.left+r.right-width)/2,work.left,std::max(work.left,work.right-width));
        int y=std::clamp((r.top+r.bottom-height)/2,work.top,std::max(work.top,work.bottom-height));
        HWND h=CreateWindowExW(WS_EX_DLGMODALFRAME,wc.lpszClassName,moon?L"Majora’s Mask 3D  —  Settings":L"Ocarina of Time 3D  —  Settings",
             style,x,y,width,height,parent,nullptr,wc.hInstance,this);
        if(!h)return false;
        windowIcons.apply(h);
        if(auto dwm=LoadLibraryW(L"dwmapi.dll")){
            auto set=(HRESULT(WINAPI*)(HWND,DWORD,LPCVOID,DWORD))GetProcAddress(dwm,"DwmSetWindowAttribute");
            BOOL on=TRUE;if(set)set(h,20,&on,sizeof(on));FreeLibrary(dwm);
        }
        auto button=[&](int id,const wchar_t* text,int x,int y,int width,int height){
            CreateWindowW(L"BUTTON",text,WS_CHILD|WS_VISIBLE|BS_OWNERDRAW,x,y,width,height,h,HMENU(INT_PTR(id)),wc.hInstance,nullptr);
        };
        for(int i=0;i<Sections;i++)button(Section+i,sectionNames[i],px(9),px(72+45*i),rail-px(18),px(40));
        button(Bindings,L"Edit bindings",rail+px(159),H-px(50),px(141),px(35));
        button(Reset,L"Reset selected",rail+px(16),H-px(50),px(136),px(35));
        if(menu.inGame)button(Exit,L"Leave game",W-px(252),H-px(50),px(122),px(35));
        button(Accept,L"Done",W-px(118),H-px(50),px(102),px(35));
        list=CreateWindowW(L"LISTBOX",nullptr,WS_CHILD|WS_VISIBLE|WS_VSCROLL|LBS_NOINTEGRALHEIGHT|
            LBS_OWNERDRAWFIXED|LBS_HASSTRINGS|LBS_NOTIFY,rail+px(12),px(68),W-rail-px(22),9*row,
            h,HMENU(List),wc.hInstance,nullptr);
        if(!list){DestroyWindow(h);return false;}
        SendMessageW(list,LB_SETITEMHEIGHT,0,row);
        SetWindowLongPtrW(list,GWLP_USERDATA,LONG_PTR(this));
        original=WNDPROC(SetWindowLongPtrW(list,GWLP_WNDPROC,LONG_PTR(listProc)));
        EnableWindow(parent,FALSE);section(menu.tab);ShowWindow(h,SW_SHOW);SetFocus(list);
        SetTimer(h,1,30,nullptr);
        MSG m;
        while(!closed){
            if(GetMessageW(&m,nullptr,0,0)<=0){PostQuitMessage(int(m.wParam));break;}
            if(m.hwnd==h||IsChild(h,m.hwnd)){
                if(ignoreContact(m.message,m.wParam))continue;
                if(bindingMouse(m.message,m.wParam))continue;
                if(waiting&&m.message==WM_SYSKEYDOWN&&m.wParam==VK_MENU){bindingKey(VK_MENU);continue;}
                if(m.message==WM_KEYDOWN){
                    if((m.lParam&(1<<30)) && (m.wParam==VK_F2 || m.wParam==VK_ESCAPE ||
                        m.wParam==VK_RETURN || m.wParam==VK_SPACE))continue;
                    if(key(int(m.wParam)))continue;
                }
                if(m.message==WM_MOUSEWHEEL){
                    if(drag<0 && pressed<0)SendMessageW(list,WM_MOUSEWHEEL,m.wParam,m.lParam);
                    continue;
                }
            }
            TranslateMessage(&m);DispatchMessageW(&m);
        }
        KillTimer(h,1);EnableWindow(parent,TRUE);DestroyWindow(h);
        SetActiveWindow(parent);SetFocus(parent);
        if(leave)PostMessageW(parent,WM_CLOSE,0,0);
        return true;
    }
};
void settingsWindow(HWND owner){
    isPanel=true;
    SettingsWindow dialog{*this};
    if(!dialog.run(owner))MessageBoxW(owner,L"Could not open settings.",L"Settings",MB_ICONERROR);
    isPanel=false;
}
