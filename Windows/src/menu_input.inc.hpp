// SPDX-License-Identifier: GPL-2.0-or-later
// Called only for a menu page, after gathering physical controls. Coordinates
// and item slots come from Android's ScreenMap and DekLayout at build time.
    bool menuDown{};
    int menuOwner{};
    void menuPoint(Platform& app,POINT where,bool tapped,U& b,U& touch){
        using S=desktop::TerminaScreen;
        int page=app.frame.dekPage;
        if(!tapped||!page||!window||atlasOpen){menuDown=false;return;}
        RECT r{};GetClientRect(window,&r);
        int w=r.right,h=r.bottom;
        bool expanded=options[desktop::k_expand];
        float fit=S::fit(w,h,expanded,page);
        if(fit<=0)return;
        float span=S::span(w,h,expanded);
        float x=S::pageX(page,where.x,w,fit,span);
        float y=120+(where.y-h*.5f)/fit;
        bool rising=!menuDown;menuDown=true;
        if(rising)menuOwner=page;
        if(menuOwner!=page||std::abs(where.x-w*.5f)>=span*fit*.5f&&S::pauseControls(page)&&!S::filePage(page))return;
        if(page>=S::GEAR&&page<=S::MAP){
            int tab=S::tab(page==S::MAP?x+(span-432)*.5f:x,y);
            if(tab){
                if(rising&&page!=tab)sessionMenuTab(app,tab);
                return;
            }
        }
        int k=-1;
        if(S::filePage(page))k=S::fileButton(page,w,h,expanded,where.x,where.y);
        else if(S::book(page)&&y>=652/3.f&&y<240)k=S::notebookFooter(page,x,y,span);
        else if(page==S::MAP&&y>=652/3.f&&y<240){
            float offset=(w*.5f-where.x)/fit+span*.5f;
            if(offset>=0&&offset<100)k=offset<49?desktop::TouchMap::B:desktop::TouchMap::A;
        }else k=S::menuButton(page,x,y);
        if(k>=0&&k<4){b|=std::array<U,4>{1,2,1024,2048}[k];return;}
        int p=S::pause(page,x,y);
        if(p>=0)touch=touchSample(p&65535,p>>16,true);
    }
