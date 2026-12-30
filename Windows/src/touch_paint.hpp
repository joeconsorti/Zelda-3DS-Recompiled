// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include "resource.hpp"
#include "slot_data.hpp"
namespace desktop {
struct PadArt {
    #include "slot_paint.inc.hpp"
    Artwork art[7]={Artwork(210),Artwork(211),Artwork(212),Artwork(213),Artwork(214),Artwork(215),Artwork(216)};
    void draw(Graphics& g,TouchMap map,const int* cfg,int group=-2,unsigned pressed=0,
              float sx=0,float sy=0,float ax=0,float ay=0,const SlotData* data=nullptr){
        const bool edit=group!=-2;
        int alpha=edit?230:cfg[k_opacity]*255/100;
        static constexpr const wchar_t* names[]={L"A",L"B",L"X",L"Y",L"L",L"R",L"ZL",L"ZR"};
        auto icon=[&](int i,float x,float y,float s){
            auto src=art[i].image.get();if(!src)return;
            ColorMatrix m{};for(int a=0;a<5;++a)m.m[a][a]=1;
            m.m[3][3]=alpha/255.f;
            ImageAttributes attr;attr.SetColorMatrix(&m);
            g.DrawImage(src,RectF{x-s/2,y-s/2,s,s},0.f,0.f,float(src->GetWidth()),float(src->GetHeight()),UnitPixel,&attr);
        };
        for(int i=0;i<12;i++){
            float x=map.x[i],y=map.y[i],s=map.size[i];
            bool on=edit?map.GROUP[i]==group:bool(pressed&(1<<i));
            Color line(on?0xffa3ffe7:0xffffffff);
            Pen pen(Color(alpha,line.GetR(),line.GetG(),line.GetB()),std::max(1.f,s*(on?.065f:.042f)));
            if(i<8){
                float r=s*.47f-pen.GetWidth()/2;
                if(i<4)g.DrawEllipse(&pen,x-r,y-r,2*r,2*r);
                else{
                    float h=s*.235f-pen.GetWidth()/2;
                    GraphicsPath path;
                    path.AddArc(x-r,y-h,2*h,2*h,90.f,180.f);
                    path.AddArc(x+r-2*h,y-h,2*h,2*h,270.f,180.f);
                    path.CloseFigure();g.DrawPath(&pen,&path);
                }
                if(!edit&&!moon&&data&&data->items){
                    int action=cfg[k_swap]&&i>=4?(i<6?i+2:i-2):i;
                    int slot=i>=1&&i<=3?i:action==6?4:action==7?5:0;
                    if(slot)paintSlot(g,*data,(data->items>>(11*(slot-1)))&2047,(data->items>>55)&15,x,y,slot>=4?s*.86f:s);
                }
                if((edit&&moon)||(!edit&&i<4&&(cfg[k_labels]||(moon&&data&&data->menu))))Face::get(moon?205:204).draw(g,names[i],{x-s/2,y-s/2,s,s},s*(i>=4?.18f:.4f),
                    (unsigned(std::min(255,alpha*2))<<24)|0xffffff);
            }else if(i<10)icon(i-8+(on?4:0),x,y,s);
            else if(i==10){
                if(!edit&&cfg[k_floating]){
                    if(!on)continue;
                    x=sx;y=sy;
                }
                icon(2,x,y,s);icon(on?6:3,x+ax*s*.5f,y+ay*s*.5f,s);
            }else if(cfg[k_pad]){
                float a=.155f*s,b=.44f*s;
                PointF points[]={{-a,-b},{a,-b},{a,-a},{b,-a},{b,a},{a,a},{a,b},{-a,b},{-a,a},{-b,a},{-b,-a},{-a,-a}};
                for(auto& p:points){p.X+=x;p.Y+=y;}
                pen.SetWidth(std::max(1.f,s*.034f));pen.SetLineJoin(LineJoinRound);g.DrawPolygon(&pen,points,12);
                if(!edit&&data&&data->directions)for(int n=0;n<4;++n){
                    auto item=data->directions>>(15*n);
                    float d=s*.32f;
                    paintSlot(g,*data,item&2047,(item>>11)&15,x+(n==1?d:n==2?-d:0),y+(n==0?-d:n==3?d:0),s*.3f);
                }
            }
        }
    }
};
}
