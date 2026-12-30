// SPDX-License-Identifier: GPL-2.0-or-later
    Layout layout;
    std::unique_ptr<PadArt> icons;
    bool editing=false,tools=true;
    int group=-1;
    float startX=0,startY=0,nx=0,ny=0;
    RectF guide{};
    void syncLayout(){
        int which=Layout::identify(width,height);
        if(which==layout.profile)return;
        if(layout.profile>=0)layout.save(prefs[k_size],prefs[k_gap]);
        layout.load(width,height);
        prefs.v[k_size]=layout.scale;prefs.v[k_gap]=layout.gap;
        group=-1;
    }
    TouchMap touchMap()const{return layout.make(width,height,prefs[k_size],prefs[k_gap]);}
    void editor(Graphics& g){
        clipLeft=0;
        if(!icons)icons=std::make_unique<PadArt>();
        icons->draw(g,touchMap(),prefs.v,group);
        if(!tools)return;
        float span=std::min(width-dp(16),float(dp(280)));
        float x=std::floor((width-span)*.5f),y=dp(12);
        guide={x,y,span,float(dp(99))};
        surface(g,guide,moon?0xf620112f:0xf60a2424,0x66e1dc99,dp(19),dp(1));
        x+=dp(12);y+=dp(9);
        localText(g,L"Drag either shoulder to move its pair",{x,y,span-dp(24),float(dp(15))},13,moon?ivory:gold);
        y+=dp(15)+dp(2);
        localText(g,L"Tap empty space to hide or show this panel",{x,y,span-dp(24),float(dp(13))},11,
                  accent);
        y+=dp(13)+dp(6);
        x=std::floor((width-dp(194))*.5f);
        action(g,ResetTouch,{x,y,float(dp(92)),float(dp(44))},L"Reset");
        action(g,ExitTouch,{x+dp(102),y,float(dp(92)),float(dp(44))},L"Done",true);
    }
    void beginDrag(LPARAM v){
        float x=GET_X_LPARAM(v),y=GET_Y_LPARAM(v);
        if(tools&&guide.Contains(x,y))return;
        auto map=touchMap();
        int button=map.hit(x,y,prefs[k_pad]);
        if(button==TouchMap::SCREEN)tools=!tools;
        else{
            group=map.GROUP[button];nx=map.nx[group];ny=map.ny[group];
            startX=x;startY=y;SetCapture(w);
        }
        InvalidateRect(w,nullptr,FALSE);
    }
    void dragGroup(LPARAM v){
        auto map=touchMap();
        map.drag(group,nx,ny,GET_X_LPARAM(v)-startX,GET_Y_LPARAM(v)-startY);
        layout.x[group]=map.nx[group];layout.y[group]=map.ny[group];
        InvalidateRect(w,nullptr,FALSE);
    }
