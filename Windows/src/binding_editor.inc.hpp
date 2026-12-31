// SPDX-License-Identifier: GPL-2.0-or-later
// Reuse the settings window's native scrolling, DPI and drawing resources.
    bool editing{},padPage{},waiting{};
    int selectedAction{},previousButtons{-1};
    int actions()const{return padPage?BindingMap::padCount:(moon?26:24);}
    void editBindings(bool enabled,bool pad=false){
        editing=enabled;padPage=pad;waiting=false;selectedAction=0;previousButtons=-1;
        SetWindowTextW(GetDlgItem(window,Bindings),!editing?L"Edit bindings":pad?L"Keyboard / mouse":L"Controller");
        SetWindowTextW(GetDlgItem(window,Reset),editing?L"Reset device":L"Reset selected");
        SetWindowTextW(GetDlgItem(window,Accept),editing?L"Back":L"Done");
        if(enabled){
            SendMessageW(list,LB_RESETCONTENT,0,0);
            for(int i=0;i<actions();++i){
                auto title=pad && i==14?L"View / shortcut":BindingMap::names[i];
                if(pad&&moon&&i==12)title=L"ZL   Pictograph";
                if(pad&&moon&&i==13)title=L"ZR   Item modifier";
                SendMessageW(list,LB_ADDSTRING,0,(LPARAM)title);
            }
            SendMessageW(list,LB_SETCURSEL,0,0);SetFocus(list);
        }else refresh(false);
        RedrawWindow(window,nullptr,nullptr,RDW_INVALIDATE|RDW_ALLCHILDREN);
    }
    void beginCapture(int n){
        if(n<0||n>=actions())return;
        selectedAction=n;waiting=true;previousButtons=-1;
        SendMessageW(list,LB_SETCURSEL,n,0);
        RedrawWindow(window,nullptr,nullptr,RDW_INVALIDATE|RDW_ALLCHILDREN);
    }
    void bindInput(int code){
        if(code && !BindingMap::valid(padPage,code)){MessageBeep(MB_ICONWARNING);return;}
        if(code)menu.prefs.bind(padPage,selectedAction,code);
        waiting=false;SetFocus(list);
        RedrawWindow(window,nullptr,nullptr,RDW_INVALIDATE|RDW_ALLCHILDREN);
    }
    bool bindingKey(int keyCode){
        if(waiting){
            if(keyCode==VK_ESCAPE)bindInput(0);
            else if(!padPage)bindInput(keyCode);
            return true;
        }
        if(keyCode==VK_ESCAPE){editBindings(false);return true;}
        if(keyCode==VK_TAB||keyCode==VK_LEFT||keyCode==VK_RIGHT){editBindings(true,!padPage);return true;}
        if(keyCode==VK_RETURN||keyCode==VK_SPACE){beginCapture(int(SendMessageW(list,LB_GETCURSEL,0,0)));return true;}
        return false;
    }
    void padCapture(const XINPUT_GAMEPAD& pad){
        int now=pad.wButtons|(pad.bLeftTrigger>128?65536:0)|(pad.bRightTrigger>128?131072:0);
        int down=now&~previousButtons;previousButtons=now;
        if(waiting){
            if(padPage&&down)bindInput(down&-down);
            else if(!padPage&&(down&XINPUT_GAMEPAD_B))bindInput(0);
            return;
        }
        if(down&XINPUT_GAMEPAD_B)editBindings(false);
        else if(down&(XINPUT_GAMEPAD_LEFT_SHOULDER|XINPUT_GAMEPAD_RIGHT_SHOULDER))editBindings(true,!padPage);
        else if(down&XINPUT_GAMEPAD_A)bindingKey(VK_RETURN);
        else if(down&3)SendMessageW(list,WM_KEYDOWN,down&1?VK_UP:VK_DOWN,0);
    }
    bool bindingMouse(UINT message,WPARAM param){
        if(!editing||padPage||!waiting)return false;
        switch(message){
        case WM_LBUTTONDOWN:bindInput(VK_LBUTTON);break;
        case WM_RBUTTONDOWN:bindInput(VK_RBUTTON);break;
        case WM_MBUTTONDOWN:bindInput(VK_MBUTTON);break;
        case WM_XBUTTONDOWN:bindInput(GET_XBUTTON_WPARAM(param)==XBUTTON1?VK_XBUTTON1:VK_XBUTTON2);break;
        default:return false;
        }
        return true;
    }
