// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
namespace desktop {
using namespace Gdiplus;
struct Outline {
    GraphicsPath path;
    float x=0,y=0;
    void moveTo(float a,float b){path.StartFigure();x=a;y=b;}
    void lineTo(float a,float b){path.AddLine(x,y,a,b);x=a;y=b;}
    void quadTo(float a,float b,float c,float d){
        path.AddBezier(x,y,(x+2*a)/3,(y+2*b)/3,(c+2*a)/3,(d+2*b)/3,c,d);x=c;y=d;
    }
    void close(){path.CloseFigure();}
};
struct AtlasBrush {
    static constexpr DWORD Ink=0xff241814,Gold=0xffe9be77,Light=0xffffefd2,Dim=0xffc9ae91,
            Blue=0xff83e6ff,Mint=0xffb8edbd;
    Graphics& g;
    const Face& face=Face::get(205);
    Outline symbols[5];
    explicit AtlasBrush(Graphics& target):g(target){
        #include "symbols.inc"
    }
    void box(float x,float y,float w,float h,DWORD fill,float radius=0,DWORD edge=0,float lineWidth=1){
        if(w<=0||h<=0)return;
        if(!radius){
            if(fill){SolidBrush b{Color(fill)};g.FillRectangle(&b,x,y,w,h);}
            if(edge){Pen pen(Color(edge),lineWidth);g.DrawRectangle(&pen,x,y,w,h);}
            return;
        }
        GraphicsPath p;
        float d=std::min({radius*2,w,h});
        p.AddArc(x,y,d,d,180.f,90.f);p.AddArc(x+w-d,y,d,d,270.f,90.f);
        p.AddArc(x+w-d,y+h-d,d,d,0.f,90.f);p.AddArc(x,y+h-d,d,d,90.f,90.f);p.CloseFigure();
        if(fill){SolidBrush b{Color(fill)};g.FillPath(&b,&p);}
        if(edge){Pen pen(Color(edge),lineWidth);g.DrawPath(&pen,&p);}
    }
    void label(const std::wstring& name,float x,float y,float size,float maxWidth,DWORD color=Light){
        if(maxWidth<=0||name.empty())return;
        float extent=face.measure(name,size);
        if(extent>maxWidth)size*=maxWidth/extent;
        face.draw(g,name,{x-maxWidth*.5f,y-size,maxWidth,2*size},size,color,0,false,false);
    }
    void line(float x,float y,float a,float b,DWORD rgb,float weight){
        Pen p(Color(rgb),weight);g.DrawLine(&p,x,y,a,b);
    }
    void disc(float x,float y,float r,DWORD fill,DWORD edge=0,float width=1){
        if(fill){SolidBrush b{Color(fill)};g.FillEllipse(&b,x-r,y-r,2*r,2*r);}
        if(edge){Pen pen(Color(edge),width);g.DrawEllipse(&pen,x-r,y-r,2*r,2*r);}
    }
    void icon(int index,float x,float y,float k,DWORD color){
        auto old=g.Save();g.TranslateTransform(x,y);g.ScaleTransform(k,k);
        if(!index){SolidBrush brush{Color(color)};g.FillPath(&brush,&symbols[0].path);}
        else{
            Pen pen(Color(color),1.8f);pen.SetLineJoin(LineJoinRound);g.DrawPath(&pen,&symbols[index].path);
            if(index==1)icon(0,0,0,.58f,color);
            if(index==3)box(-3,0,6,6,0,1,color,1.8f);
        }
        g.Restore(old);
    }
    void light(float x,float y,bool day,float k=1){
        auto o=g.Save();g.TranslateTransform(x,y);g.ScaleTransform(k,k);
        if(day){
            for(int i=0;i<12;++i){line(0,-11,0,-16,0xffffd88b,2.5f);g.RotateTransform(30);}
            disc(0,0,9,0xfffb9b3c);disc(0,0,6,0xffffe59a);
        }else{
            GraphicsPath m;m.AddBezier(6,-12,-15,-17,-16,16,6,12);
            m.AddBezier(6,12,-5,9,-6,-8,6,-12);m.CloseFigure();
            SolidBrush sun(Color(0xffffe6b0));g.FillPath(&sun,&m);icon(0,7,-3,.48f,Light);
        }
        g.Restore(o);
    }
    void bars(float width,int day,int minutes,const std::wstring& clock){
        LinearGradientBrush brass(Point(0,0),Point(0,78),Color(0xff95633e),Color(0xff50311e));
        g.FillRectangle(&brass,0.f,0.f,width,78.f);
        box(0,76,width,2,Gold);box(0,73,width,3,0xff3e2719);box(0,72,width,1,0x55e9be77);
        icon(4,44,38,1.3f,0xffffda91);
        float tx=80+face.measure(L"Map of Termina",30)*.5f;
        label(L"Map of Termina",tx,40,30,365,0x9030180d);label(L"Map of Termina",tx,38,30,365);
        float mid=width*.5f;
        for(int i:{-1,1}){
            line(mid+36*i,38,mid+147*i,38,0xc6e9be77,1.4f);
            icon(0,mid+36*i,38,.58f,Gold);icon(0,mid+147*i,38,.3f,Gold);
        }
        icon(0,mid,38,1.8f,0xffffdb93);icon(0,mid,38,.67f,0xff865637);
        label(L"Day "+std::to_wstring(day),width-177,38,21,99);
        light(width-107,38,minutes>=360&&minutes<1080);
        label(clock,width-48,38,21,91);
        box(0,652,width,68,0xff1e1212);box(0,652,width,1,0xff8f6239);
        const wchar_t* tabs[]={L"Gear",L"Masks",L"Items",L"Map"};
        for(int i=0;i<4;i++){
            float x=(i+.5f)*136;
            bool selected=i==3;
            float t=selected?659:665,y=(t+714)/2;
            RectF r(x-62,t,124,714-t);
            GraphicsPath path;
            path.AddArc(r.X,t,18.f,18.f,180.f,90.f);path.AddArc(x+44,t,18.f,18.f,270.f,90.f);
            path.AddArc(x+44,696.f,18.f,18.f,0.f,90.f);path.AddArc(r.X,696.f,18.f,18.f,90.f,90.f);path.CloseFigure();
            LinearGradientBrush fill(Point(0,selected?656:658),Point(0,714),Color(selected?0xffb46740:0xff4b3228),Color(selected?0xff78351f:0xff31201e));
            g.FillPath(&fill,&path);
            box(r.X,t,124,r.Height,0,9,selected?Gold:0xff9b7047,selected?2:1);
            if(selected)icon(0,x,t,.8f,0xffffdb88);
            icon(i+1,x-39,y,.89f,selected?0xffffde9c:0xffd3b694);
            label(tabs[i],x+16,y,19,85,selected?Light:0xffd3b694);
        }
        if(width<1180){
            label(L"X   Filter      Y   Pin",(544+width-130)*.5f,670,17,width-686,Dim);
            label(L"ZL / ZR   Zoom     R stick   Pan",(544+width-130)*.5f,702,17,width-686,Dim);
        }else label(L"X   Filter     Y   Pin     ZL / ZR   Zoom     R stick   Pan",(544+width-135)*.5f,687,17,width-714,Dim);
        label(L"B   Back",width-82,687,21,125);
    }
};
}
