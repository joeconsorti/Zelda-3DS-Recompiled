// SPDX-License-Identifier: GPL-2.0-or-later
// Mirrors AtlasView and TerminaMap. The snapshot is immutable. Only a
// validated command may change the game's travel selection.
    #include "locations.inc"
    static constexpr int markers=placesCount+16;
    int activeDirection=0;
    ULONGLONG repeatAt=0,lastPan=0,pressAt=0;
    PointF startPress{};
    struct Layout {
        float unit,width,height,bar,side,rail,start;
        RectF bounds,back,filter,pin,plus,minus,primary,secondary;
        Layout(float w,float h,bool browse,float aspect){
            unit=std::min(h/720.f,w/1200.f);
            width=w/unit;height=h/unit;bar=720/height;
            float mid=std::min(width,1550.f);start=(width-mid)/2;
            side=std::min(254.f,mid*.231f);rail=mid>=1210?155:74;
            float space=mid-side-rail-53;
            float mw=std::min(space,(height-(browse?188:158))*aspect),mh=mw/aspect;
            bounds={start+rail+24+(space-mw)*.5f,(height-mh)*.5f,mw,mh};
            float nav=browse?bar:1;
            back={width-154/nav,height-68/nav,144/nav,68/nav};
            filter={start+10,height/2-153,rail-6,62};pin={start+10,height/2-87,rail-6,62};
            plus={start+10,height/2+7,rail-6,62};minus={start+10,height/2+105,rail-6,62};
            primary={width-start-6-side,height/2+101,side-24,56};
            secondary={primary.X,height/2+163,side-24,56};
        }
    };
    PointF point(int i)const{return i>=placesCount?pins[i-placesCount]:PointF(places[i].x,places[i].y);}
    PointF project(int i,const RectF& rect)const{
        auto pt=point(i);return {rect.X+rect.Width*(.5f+(pt.X-cx)*zoom),rect.Y+rect.Height*(.5f+(pt.Y-cy)*zoom)};
    }
    static bool active(const int* a,int i){return i>=0&&i<10&&(a[Owls]&(1<<i));}
    bool visible(const int* a,int i)const{
        if(i<0||i>=markers)return false;
        bool browse=a[Mode]==1;
        if(i>=placesCount)return browse&&filter!=1&&pins[i-placesCount].X>=0;
        if(!browse||filter==1)return active(a,i);
        return filter==0&&(active(a,i)||(a[Maps]&(1<<places[i].region)));
    }
    void bound(){
        float pad=.5f/zoom;cx=std::clamp(cx,pad,1-pad);cy=std::clamp(cy,pad,1-pad);
    }
    void reveal(const int* a){
        if(!visible(a,focus))return;
        auto pt=point(focus);float d=.32f/zoom;
        cx=std::clamp(cx,pt.X-d,pt.X+d);cy=std::clamp(cy,pt.Y-d,pt.Y+d);bound();
    }
    void first(const int* a){
        focus=-1;for(int i=0;i<markers;++i)if(visible(a,i)){focus=i;break;}
    }
    void move(const int* a,const RectF& r,int dx,int dy){
        if(!visible(a,focus)){first(a);reveal(a);return;}
        auto from=point(focus);float best=1e20f;
        for(int i=0;i<markers;++i)if(visible(a,i)){
            auto to=point(i);
            float x=(to.X-from.X)*r.Width,y=(to.Y-from.Y)*r.Height,d=dx*x+dy*y;
            if(d<.01f)continue;
            float score=(x*x+y*y)/d;
            if(score<best){best=score;focus=i;}
        }
        reveal(a);
    }
    // Keep the same map coordinate under the zoom anchor as TerminaMap.magnify.
    void magnify(float factor,PointF anchor){
        float old=zoom;
        zoom=std::clamp(old*factor,1.f,4.f);
        cx+=(anchor.X-cx)*(1-old/zoom);
        cy+=(anchor.Y-cy)*(1-old/zoom);
        bound();
    }
    void zoomAtFocus(const int* a,float factor){
        magnify(factor,visible(a,focus)?point(focus):PointF(cx,cy));
        reveal(a);
    }
    int input(const int* a,const Layout& ui,POINT mouse,int wheel,bool press){
        bool browse=a[Mode]==1,asking=a[Mode]==3;
        auto r=ui.bounds;
        float x=(mouse.x-offsetX)/ui.unit,y=(mouse.y-offsetY)/ui.unit;
        bool enter=!last[Mode]||((last[Mode]==1)!=browse)||slot!=a[Slot];
        if(enter){
            activeDirection=0;pinching=false;loadPins(a[Slot]);filter=browse?0:1;zoom=1;cx=cy=.5f;down=press;moved=true;
            focus=browse?locationFor(a[Scene]):a[Cursor];
            if(browse&&!visible(a,focus)&&a[Area]>=0&&a[Area]<int(std::size(homes)))focus=homes[a[Area]];
        }
        if(asking)focus=active(a,a[Cursor])?a[Cursor]:-1;
        else if((enter||focus>=0)&&!visible(a,focus))first(a);
        auto now=GetTickCount64();
        auto since=std::min<ULONGLONG>(50,now-lastPan);lastPan=now;
        auto cycle=[&](){filter=(filter+1)%3;if(!visible(a,focus))first(a);reveal(a);};
        auto stamp=[&](){auto p=focus>=0?point(focus):PointF(cx,cy);pin(p.X,p.Y,r);};
        auto select=[&](){
            if(asking)return a[Choice]>=0&&active(a,focus)?14:-1;
            if(!visible(a,focus))return -1;
            if(!browse)return active(a,focus)?focus:-1;
            if(focus>=placesCount){stamp();return -1;}
            zoom=zoom>1.8f?1:2.5f;auto p=point(focus);cx=p.X;cy=p.Y;bound();return -1;
        };
        if(pressed&(2|8))return 10;
        if(pressed&1)return select();
        if(browse&&pressed&1024)cycle();
        if(browse&&pressed&2048)stamp();
        int direction=held&(240|12288);
        if((direction&12288)==12288)direction&=~12288;
        if(direction&&(direction!=activeDirection||now>=repeatAt)){
            repeatAt=now+(direction==activeDirection?170:350);activeDirection=direction;
            if(asking){
                if(((direction&64)&&a[Choice]==1)||((direction&128)&&a[Choice]==0))return 13;
            }else if(direction&12288){
                zoomAtFocus(a,(direction&8192)?1.25f:.8f);
            }else move(a,r,(direction&16)?1:(direction&32)?-1:0,(direction&64)?-1:(direction&128)?1:0);
        }
        if(!direction)activeDirection=0;
        auto pan=[&](float dx,float dy){
            cx+=dx/(r.Width*zoom);cy+=dy/(r.Height*zoom);bound();
            if(browse&&zoom>1)focus=-1;
        };
        if(!asking&&zoom>1&&held&0xffff0000){
            auto axis=[](unsigned n){return int(int8_t(n&255))/127.f;};
            pan(axis(held>>16)*since*.46f,axis(held>>24)*since*.46f);
        }
        if(r.Contains(x,y)&&(wheel||(pinch!=1&&r.Contains(startPress)))&&!asking){
            magnify(pinch*std::pow(1.25f,wheel/120.f),
                {cx+((x-r.X)/r.Width-.5f)/zoom,cy+((y-r.Y)/r.Height-.5f)/zoom});
        }
        if(press&&!down){pinching=moved=false;pressAt=now;startPress={x,y};}
        if(multi)pinching=moved=true;
        float distance=std::hypot(startPress.X-x,startPress.Y-y);
        if(press&&down&&distance>10)moved=true;
        if(press&&down&&moved&&!pinching&&!asking&&r.Contains(startPress))
            pan((drag.x-mouse.x)/ui.unit,(drag.y-mouse.y)/ui.unit);
        bool click=!press&&down&&!moved&&distance<15;
        down=press;drag=mouse;
        if(!click)return -1;
        auto hit=[&](RectF b){return b.Contains(startPress)&&b.Contains(x,y);};
        if(hit(ui.back))return 10;
        if(asking){
            if(hit(ui.secondary))return 10;
            if(hit(ui.primary))return a[Choice]==0?select():a[Choice]==1?13:-1;
            return -1;
        }
        if(hit(ui.plus)||hit(ui.minus)){
            zoomAtFocus(a,hit(ui.plus)?1.25f:.8f);return -1;
        }
        if(hit(ui.primary))return select();
        if(browse){
            for(int k=0;k<3;k++)if(hit({136*k/ui.bar,ui.height-68/ui.bar,136/ui.bar,68/ui.bar}))return 17+k;
            if(hit(ui.filter)){cycle();return -1;}
            if(hit(ui.pin)){stamp();return -1;}
        }
        if(!hit(r))return -1;
        if(browse&&now-pressAt>450){
            pin(cx+((x-r.X)/r.Width-.5f)/zoom,cy+((y-r.Y)/r.Height-.5f)/zoom,r);
            return -1;
        }
        float best=32;int pick=-1;
        for(int i=0;i<markers;i++)if(visible(a,i)){
            auto p=project(i,r);float d=std::hypot(x-p.X,y-p.Y);
            if(d<best){pick=i;best=d;}
        }
        if(pick>=0&&pick==focus)return select();
        if(pick>=0||browse)focus=pick;
        return -1;
    }
    void drawMarkers(AtlasBrush& b,const int* a,const int* owl,RectF r){
        auto& g=b.g;
        auto state=g.Save();g.SetClip(r,CombineModeIntersect);
        float k=std::min(1.f,r.Width*zoom/910);
        for(int n=0;n<=markers;++n){
            if(n==focus)continue;
            int i=n==markers?focus:n;
            if(!visible(a,i))continue;
            auto pt=project(i,r);if(!r.Contains(pt))continue;
            auto s=g.Save();g.TranslateTransform(pt.X,pt.Y);g.ScaleTransform(k,k);
            if(i==focus){
                b.disc(0,0,22,0,b.Ink,6);b.disc(0,0,22,0,b.Gold,3);
                for(int j=0;j<4;++j){b.line(0,-19,0,-29,b.Gold,3);g.RotateTransform(90);}
            }
            if(active(a,i)){
                if(owl){
                    Bitmap icon(20,16,80,PixelFormat32bppARGB,(BYTE*)owl);
                    g.DrawImage(&icon,RectF(-17,-13.6f,34,27.2f));
                }else{
                    Outline o;o.moveTo(0,14);o.quadTo(-11,10,-10,-1);o.lineTo(-17,-11);
                    o.quadTo(-7,-12,0,-6);o.quadTo(7,-12,17,-11);o.lineTo(10,-1);o.quadTo(11,10,0,14);o.close();
                    Pen edge(Color(0xff123552),5.f);edge.SetLineJoin(LineJoinRound);g.DrawPath(&edge,&o.path);
                    SolidBrush fill{Color(b.Blue)};g.FillPath(&fill,&o.path);
                    for(int x:{-4,4}){b.disc(x,0,3,0xff1d5b93);b.disc(x,-1,1.5f,b.Light);}
                }
            }else if(i>=placesCount){
                Pen edge(Color(b.Ink),4.f);edge.SetLineJoin(LineJoinRound);g.DrawPath(&edge,&b.symbols[0].path);
                b.icon(0,0,0,1,0xffff7b52);
            }else{b.disc(0,0,7,b.Ink);b.disc(0,0,4,b.Gold);}
            if(i==locationFor(a[Scene])){b.disc(0,-21,8,0xff092c22);b.disc(0,-21,5,b.Mint);}
            g.Restore(s);
        }
        // Android allocates label positions in focus order, leaving room for
        // other labels *and* their touch targets as zoom changes.
        std::vector<RectF> captions;
        for(int n=-1;n<placesCount;++n){
            bool sel=n<0;
            int i=sel?focus:n;
            if(!sel&&(i==focus||(i>=10&&zoom<2.3f)))continue;
            if(i>=placesCount||!visible(a,i))continue;
            auto pos=project(i,r);if(!r.Contains(pos))continue;
            float x=pos.X,y=pos.Y,size=sel?17:15,lift=sel?42:32;
            float half=std::min(92.f,b.face.measure(places[i].name,size)*.5f+9);
            for(int candidate=0;candidate<12;++candidate){
                int side=i==7&&candidate==0?3:i==7&&candidate==3?0:candidate;
                float tx=side==2?x+lift+half:side==3?x-lift-half:std::clamp(x,r.X+half+2,r.GetRight()-half-2);
                float ty=side==0?y+lift:side==1?y-lift:y;
                // In the crowded center, let a label slide along its baseline
                // while keeping the pin directly above or below its own text.
                if(side>=8){
                    tx=x+((side&1)==0?-1:1)*half*.70f;
                    ty=y+(side<10?lift:-lift);
                }else if(side>=4){tx=x+((side&1)?-1:1)*(half+9);ty=y+(side<6?1:-1)*(lift-4);}
                RectF box(tx-half,ty-13,half*2,26);
                if(box.X<r.X+1||box.Y<r.Y+1||box.GetRight()>=r.GetRight()||box.GetBottom()>=r.GetBottom())continue;
                bool clear=true;
                for(auto& prior:captions)if(box.IntersectsWith(prior))clear=false;
                for(int j=0;clear&&j<markers;j++)if(j!=i&&visible(a,j)){
                    auto p=project(j,r);float rad=(focus==j?29:active(a,j)?19:9)*k;
                    if(std::abs(p.X-tx)<half+rad&&std::abs(p.Y-ty)<13+rad)clear=false;
                }
                if(!clear)continue;
                captions.push_back(box);
                if(side>=2 && side<8){
                    float bx=tx+(tx>x?-half:half),by=std::clamp(y,ty-6,ty+6);
                    float d=(sel?24:active(a,i)?17:8)*k/std::hypot(bx-x,by-y);
                    float ax=x+(bx-x)*d,ay=y+(by-y)*d;
                    b.line(ax,ay,bx,by,b.Ink,3);b.line(ax,ay,bx,by,b.Gold,1.3f);
                }
                b.box(box.X,box.Y,half*2,26,sel?0xef281919:0xb21d1612,7,sel?b.Gold:0);
                b.label(places[i].name,tx,ty,size,half*2-12,sel?b.Light:0xffefe7db);
                break;
            }
        }
        if(a[Mode]==1&&filter!=1&&focus<0){
            float x=r.X+r.Width/2,y=r.Y+r.Height/2;
            b.disc(x,y,6,0,0x90ffffff,1.5f);
            b.line(x-11,y,x+11,y,0x90ffffff,1.5f);b.line(x,y-11,x,y+11,0x90ffffff,1.5f);
        }
        g.Restore(state);
    }
    void details(AtlasBrush& b,const int* a,const Layout& ui){
        auto button=[&](RectF r,std::wstring title,bool selected=false){
            b.box(r.X,r.Y,r.Width,r.Height,selected?0xff995032:0x99442d25,9,selected?b.Gold:0x88896347,selected?2.2f:1.2f);
            b.label(title,r.X+r.Width*.5f,r.Y+r.Height*.5f,title.size()==1?32:18,r.Width-12,selected?b.Light:b.Dim);
        };
        float x=ui.primary.X+ui.primary.Width/2,y=ui.height/2,side=ui.side,l=x-side/2;
        bool browse=a[Mode]==1,asking=a[Mode]==3,place=focus>=0&&focus<placesCount,stamp=focus>=placesCount;
        if(browse){
            std::wstring f=filter==0?L"All":filter==1?L"Owls":L"Pins";
            button(ui.filter,ui.rail>90?L"X   "+f:f,true);button(ui.pin,ui.rail>90?L"Y   Pin":L"Pin");
            int here=locationFor(a[Scene]);
            if(here>=0)b.label(std::wstring(L"Current area   •   ")+places[here].name,x,ui.height-68/ui.bar-30,16,side-10,b.Mint);
        }
        if(!asking){
            button(ui.plus,L"+");button(ui.minus,L"-");
            wchar_t buf[16];swprintf(buf,16,L"×%.1f",std::round(zoom*10)*.1);
            b.label(buf,ui.plus.X+ui.plus.Width*.5f,y+86,18,64);
        }
        b.box(l,y-220,side,448,0xf834211a,12);b.box(l+5,y-215,side-10,438,0,9,b.Gold,1.7f);
        b.icon(0,x,y-216,1,b.Gold);
        static const wchar_t* names[]={L"Central Termina",L"Southern Termina",L"Northern Termina",L"Southwest Termina",L"Great Bay",L"Ikana"};
        b.label(place?places[focus].name:stamp?L"Pinned place":filter==2?L"No pins":L"Termina",x,y-182,23,side-25);
        b.label(place?names[places[focus].region]:L"World map",x,y-153,16,side-30,b.Gold);
        if(focus>=0){
            auto& img=*sheet->image;
            float iw=img.GetWidth(),ih=img.GetHeight(),dx=iw*(place?places[focus].previewWidth*.5f:.09f),dy=dx*96/(side-36);
            auto pt=place?PointF(places[focus].previewX,places[focus].previewY):point(focus);
            float u=std::clamp(pt.X*iw,dx,iw-dx),v=std::clamp(pt.Y*ih,dy,ih-dy);
            b.g.DrawImage(&img,RectF(l+18,y-132,side-36,96),std::floor(u-dx),std::floor(v-dy),std::floor(u+dx)-std::floor(u-dx),std::floor(v+dy)-std::floor(v-dy),UnitPixel);
            b.box(l+18,y-132,side-36,96,0,0,b.Gold);
        }
        bool enabled=active(a,focus);
        b.label(enabled?L"Owl statue active":place&&focus<10?L"Owl statue inactive":stamp?L"Personal pin":place?L"Landmark":browse?L"Explore the map":L"No active owls",
                x,y-13,17,side-27,enabled?b.Blue:b.Gold);
        std::wstring note=asking?L"Fly here?":focus<0&&!browse?L"Press B to return.":place?places[focus].detail:stamp?L"Remove this pin with Y.":L"Place a pin with Y or a long press.";
        float size=std::min(16.f,(side-34)/12);
        for(int j=0;j<4&&!note.empty();++j){
            size_t end=note.size();
            while(end>1&&b.face.measure(note.substr(0,end),size)>side-34)--end;
            size_t space=note.rfind(' ',end);
            if(end<note.size()&&space!=note.npos&&space)end=space;
            b.label(note.substr(0,end),x,y+12+j*17,size,side-34);
            note.erase(0,end);note.erase(0,note.find_first_not_of(' '));
        }
        if(asking){
            button(ui.primary,a[Choice]<0?L"…":L"A   Fly",a[Choice]==0);button(ui.secondary,L"B   Cancel",a[Choice]==1);
        }else{
            if(focus>=0)button(ui.primary,!browse?L"A   Fly here":stamp?L"Y   Remove pin":L"A   Inspect",true);
            if(browse&&place){
                constexpr int dungeon[]={-1,0,1,-1,2,3};
                int id=dungeon[places[focus].region];
                int count=id<0?255:(unsigned(a[Fairies])>>(8*id))&255;
                if(count<=15)b.label(L"Stray fairies   "+std::to_wstring(count)+L" / 15",x,y+80,15,side-25,b.Mint);
            }
            int count=0;
            if(browse&&filter==2){
                for(auto pin:pins)if(pin.X>=0)++count;
                b.label(L"Pins   "+std::to_wstring(count)+L" / 16",x,y+188,16,side-32,b.Dim);
            }else{
                for(int i=0;i<10;i++)if(active(a,i))++count;
                b.label(L"Active owls   "+std::to_wstring(count)+L" / 10",x,y+188,16,side-32,b.Dim);
            }
        }
    }
    int chart(Graphics& g,const int* a,const int* owl,POINT mouse,int wheel,bool press){
        bool browse=a[Mode]==1,asking=a[Mode]==3;
        auto& img=*sheet->image;
        Layout ui(viewportW,viewportH,browse,float(img.GetWidth())/img.GetHeight());
        int action=input(a,ui,mouse,wheel,press);
        float width=ui.width,height=ui.height;
        g.ScaleTransform(ui.unit,ui.unit);
        AtlasBrush b(g);
        g.Clear(Color(0xff1d1214));
        if(!backdrop||int(backdrop->GetWidth())!=w||int(backdrop->GetHeight())!=h){
            backdrop=std::make_unique<Bitmap>(w,h,PixelFormat32bppPARGB);
            Grove::Canvas bg(*backdrop);
            Grove::Paint p;p.setShader(Grove::Gradient(Grove::Gradient::Radial,w*.5f,h*.5f,w*.56f,0xff67432b,0xff1d1214));
            bg.drawRect(0,0,w,h,p);
        }
        auto save=g.Save();g.ResetTransform();g.DrawImage(backdrop.get(),0,0,w,h);g.Restore(save);
        if(browse){
            save=g.Save();g.ScaleTransform(1/ui.bar,1/ui.bar);
            b.bars(width*ui.bar,a[Day],a[Minute],time(a[Minute]));g.Restore(save);
        }else{
            LinearGradientBrush brass(Point(0,0),Point(0,58),Color(0xff91623d),Color(0xff52341f));
            g.FillRectangle(&brass,0.f,0.f,width,59.f);b.line(0,59,width,59,b.Gold,1.4f);
            for(int i:{-1,1}){
                float x=width/2+i*164;b.line(x,30,x+i*90,30,b.Gold,1.4f);b.icon(0,x,30,1,b.Gold);
            }
            b.label(L"Song of Soaring",width/2,29,31,292);
            b.label(L"Day "+std::to_wstring(a[Day])+L"    "+time(a[Minute]),width-102,29,20,168);
            b.box(0,height-61,width,61,0xb4100809);
            b.label(asking?L"Confirm your destination":L"Choose an active owl      •      ZL / ZR   Zoom",width/2+70,height-31,18,width-510,b.Dim);
            b.label(L"B   Back",width-82,height-31,21,125);
        }
        auto r=ui.bounds;
        b.box(r.X-12,r.Y-7,r.Width+24,r.Height+25,0x80000000,5);
        b.box(r.X-10,r.Y-10,r.Width+20,r.Height+20,0xffd2aa6b,4);
        b.box(r.X-5,r.Y-5,r.Width+10,r.Height+10,0,2,0xff785229,2);
        float pad=.5f/zoom;
        g.SetPixelOffsetMode(PixelOffsetModeHalf);
        g.SetInterpolationMode(InterpolationModeBilinear);
        if(!mapPixels.paint(g,img,r,ui.unit,offsetX,offsetY,cx,cy,zoom))
            g.DrawImage(&img,r,(cx-pad)*img.GetWidth(),(cy-pad)*img.GetHeight(),2*pad*img.GetWidth(),2*pad*img.GetHeight(),UnitPixel);
        drawMarkers(b,a,owl,r);details(b,a,ui);
        return action;
    }
