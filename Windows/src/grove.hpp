// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include <vector>
#include <cmath>
#include <algorithm>
#include <memory>
#include <array>
#include <gdiplus.h>
namespace desktop {
using namespace Gdiplus;
struct Grove {
    // java.util.Random uses a 48-bit LCG. Calls must occur in Java order.
    struct Random {
        static constexpr uint64_t mult=0x5deece66dULL;
        uint64_t seed;
        explicit Random(int s):seed(s^mult){}
        unsigned next(unsigned n){seed=(seed*mult+11)&0xffffffffffffULL;return seed>>(48-n);}
        float nextFloat(){return next(24)/16777216.f;}
        bool nextBoolean(){return next(1);}
        int nextInt(unsigned n){
            if(!(n&(n-1)))return uint64_t(n)*next(31)>>31;
            unsigned v;
            do v=next(31);while(v-(v%n)+n-1>=0x80000000u);
            return v%n;
        }
    };
    struct Gradient {
        enum Type{None,Linear,Radial} kind=None;
        float x=0,y=0,dx=0,dy=0;
        std::array<DWORD,4> colors{};
        std::array<float,4> stops{};
        int count=0;
        Gradient()=default;
        Gradient(Type k,float a,float b,float e,float f,std::initializer_list<DWORD> c,std::initializer_list<float> s):
            kind(k),x(a),y(b),dx(e-a),dy(f-b),count(int(c.size())){
            std::copy(c.begin(),c.end(),colors.begin());std::copy(s.begin(),s.end(),stops.begin());
        }
        Gradient(Type k,float a,float b,float r,std::initializer_list<DWORD> c,std::initializer_list<float> s):
            Gradient(k,a,b,a+r,b,c,s){}
        Gradient(Type k,float a,float b,float r,DWORD c,DWORD d):Gradient(k,a,b,r,{c,d},{0,1}){}
        Gradient(Type k,float a,float b,float e,float f,DWORD c,DWORD d):Gradient(k,a,b,e,f,{c,d},{0,1}){}
        DWORD sample(float u,float v,unsigned alpha)const{
            u-=x;v-=y;
            float t=kind==Radial?std::sqrt(u*u+v*v)/dx:(u*dx+v*dy)/(dx*dx+dy*dy);
            int i=1;
            while(i<count-1&&t>stops[i])++i;
            unsigned w=unsigned(std::clamp((t-stops[i-1])/(stops[i]-stops[i-1]),0.f,1.f)*256+.5f);
            auto mix=[&](int s){return (((colors[i-1]>>s)&255)*(256-w)+((colors[i]>>s)&255)*w+128)>>8;};
            unsigned a=(mix(24)*alpha+127)/255;
            auto pm=[&](int s){return ((mix(s)*a+127)/255)<<s;};
            return (a<<24)|pm(16)|pm(8)|pm(0);
        }
    };
    struct Paint {
        Gradient shader;
        DWORD color=0xff000000;
        float stroke=1;
        void setStrokeWidth(float w){stroke=w;}
        void setColor(DWORD v){color=v;}
        void setAlpha(unsigned a){color=(color&0xffffff)|(a<<24);}
        void setShader(Gradient s){shader=s;}
        void reset(){shader.kind=Gradient::None;}
    } paint;
    struct Canvas {
        std::unique_ptr<Graphics> own;
        Graphics& g;
        int width,height;
        std::vector<GraphicsState> stack;
        explicit Canvas(Bitmap& b):own(new Graphics(&b)),g(*own),width(b.GetWidth()),height(b.GetHeight()){
            g.SetSmoothingMode(SmoothingModeAntiAlias);g.SetPixelOffsetMode(PixelOffsetModeHalf);
        }
        Canvas(Graphics& graphics,int w,int h):g(graphics),width(w),height(h){}
        void save(){stack.push_back(g.Save());}
        void restore(){g.Restore(stack.back());stack.pop_back();}
        void translate(float x,float y){g.TranslateTransform(x,y);}
        void scale(float x,float y){g.ScaleTransform(x,y);}
        void rotate(float a){g.RotateTransform(a);}
        void drawColor(DWORD rgb){SolidBrush b{Color(rgb)};g.FillRectangle(&b,0,0,width,height);}
        void drawLine(float x,float y,float a,float b,Paint& p){
            Pen pen(Color(p.color),p.stroke);g.DrawLine(&pen,x,y,a,b);
        }
        void drawOval(float x,float y,float r,float b,Paint& p){
            SolidBrush brush{Color(p.color)};g.FillEllipse(&brush,x,y,r-x,b-y);
        }
        // Sample in local Canvas space. GDI+ tiled gradients wrap past the
        // last stop instead of extending the edge colour like Android CLAMP.
        void shade(float l,float t,float r,float b,Paint& p,bool ellipse){
            Matrix m;g.GetTransform(&m);
            PointF box[]={{l,t},{r,t},{r,b},{l,b}};
            m.TransformPoints(box,4);
            int left=width,top=height,right=0,bottom=0;
            for(auto v:box){
                left=std::min(left,int(std::floor(v.X)));top=std::min(top,int(std::floor(v.Y)));
                right=std::max(right,int(std::ceil(v.X)));bottom=std::max(bottom,int(std::ceil(v.Y)));
            }
            left=std::max(left,0);right=std::min(right,width);
            top=std::max(top,0);bottom=std::min(bottom,height);
            int w=right-left,h=bottom-top;
            if(w<=0||h<=0||m.Invert()!=Ok)return;
            float a[6];m.GetElements(a);
            std::vector<DWORD> pixels(size_t(w)*h);
            float cx=(l+r)*.5f,cy=(t+b)*.5f,rad2=(r-l)*(r-l)*.25f;
            for(int y=0;y<h;y++)for(int x=0;x<w;x++){
                float u=(x+left+.5f)*a[0]+(y+top+.5f)*a[2]+a[4];
                float v=(x+left+.5f)*a[1]+(y+top+.5f)*a[3]+a[5];
                if(ellipse&&(u-cx)*(u-cx)+(v-cy)*(v-cy)>rad2)continue;
                pixels[y*w+x]=p.shader.sample(u,v,p.color>>24);
            }
            Bitmap layer(w,h,4*w,PixelFormat32bppPARGB,(BYTE*)pixels.data());
            save();g.ResetTransform();g.DrawImage(&layer,left,top,w,h);restore();
        }
        void drawRect(float x,float y,float r,float b,Paint& p){
            if(p.shader.kind!=Gradient::None){shade(x,y,r,b,p,false);return;}
            SolidBrush brush{Color(p.color)};g.FillRectangle(&brush,x,y,r-x,b-y);
        }
        void drawCircle(float x,float y,float rad,Paint& p){
            if(p.shader.kind!=Gradient::None)shade(x-rad,y-rad,x+rad,y+rad,p,true);
            else drawOval(x-rad,y-rad,x+rad,y+rad,p);
        }
    };
    template<class... T> void shape(Canvas& c,DWORD color,T... values){
        float xy[]={float(values)...};
        PointF pts[sizeof...(T)/2];
        for(int i=0;i<std::size(pts);i++)pts[i]={xy[2*i],xy[2*i+1]};
        paint.setColor(color);SolidBrush brush{Color(color)};
        c.g.FillPolygon(&brush,pts,int(std::size(pts)),FillModeWinding);
    }
    void peak(Canvas& c,float x,float y,float span,float h){
        shape(c,paint.color,x-span,y,x,y-h,x+span,y);
    }
    void pine(Canvas& c,float x,float y,float size,DWORD rgb){
        c.save();c.translate(x,y);c.scale(size,size);
        shape(c,rgb,0,-1,-.14f,-.59f,-.07f,-.61f,-.23f,-.32f,-.11f,-.36f,-.30f,0,
            .28f,0,.12f,-.37f,.22f,-.32f,.08f,-.63f,.15f,-.57f);
        c.restore();
    }
    static constexpr DWORD GOLD=moon?0xffffc683:0xfff0d199,IVORY=0xfffff6da;
    Gradient glow{Gradient::Radial,0,0,1,{0xfffffbd2,0x88ffe685,0x00ffde61},{0,.15f,1}};
    float cx=0,cy=0,unit=0;
    bool portrait=false;
    int width=0,height=0;
    std::unique_ptr<Bitmap> scene;
    std::array<float,216> motes{};
    Grove(){Random r(171);for(auto& v:motes)v=r.nextFloat();}
    void begin(int w,int h,float k){
        width=w;height=h;paint=Paint{};
        scene=std::make_unique<Bitmap>(std::max(1,int(std::round(w*k))),std::max(1,int(std::round(h*k))),PixelFormat32bppPARGB);
    }
    #include "grove.inc"
    void draw(Graphics& g,int w,int h,float t,bool panel){
        if(w!=width||h!=height)resize(w,h);
        g.DrawImage(scene.get(),0,0,w,h);
        Canvas c(g,w,h);
        animate(c,w,h,t,panel);
    }
};
}
