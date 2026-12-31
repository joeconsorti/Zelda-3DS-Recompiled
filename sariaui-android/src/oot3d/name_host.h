// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include <utility>
#include "mm3d/name_keyboard.h"
#include <string>
#include <vector>
#define STBTT_STATIC
#define STB_TRUETYPE_IMPLEMENTATION
#include <imstb_truetype.h>
#undef STB_TRUETYPE_IMPLEMENTATION
#undef STBTT_STATIC

namespace saria::naming {
namespace keys=MM3D::NameKeyboard;
// Both hosts use the same key identities, input state and raster. Positions
// match the Saria file-select layout in a 480-high reference viewport.
struct Grid {
    using Pixel=std::uint32_t;
    std::vector<unsigned char> bytes;
    stbtt_fontinfo font{};
    keys::Keyboard keyboard{};
    int w{},h{},pressed=-1;
    float scale{},ox{},oy{};
    std::vector<Pixel> pixels,background;
    bool ready{};
    void init(const unsigned char* data,size_t n){
        bytes.assign(data,data+n);
        ready=stbtt_InitFont(&font,bytes.data(),0);
        keyboard.view.letter_case=keys::Case::Shift;
    }
    static float x(keys::Key k){return 440.5f+1.6f*(k.x-160);}
    static float y(keys::Key k){return 80+1.6f*k.y;}
    static float width(keys::Key k){return k.command==keys::Command::Glyph?48.f:1.6f*k.width;}
    int hit(int sx,int sy)const{
        if(!scale)return -1;
        const float a=(sx-ox)/scale,b=(sy-oy)/scale;
        auto& v=keyboard.view;
        if(b>417 && b<456 && a>719 && a<850)return -2;
        if(b>=456 && b<=480 && a>719 && a<850)return -3;
        for(unsigned i=0;i<v.Count();++i){
            auto k=v.At(i);
            if(std::abs(a-x(k))<=width(k)*.5f && std::abs(b-y(k))<20)return int(i);
        }
        return -1;
    }
    bool event(int op,int a=0,int b=0){
        auto& v=keyboard.view;
        keyboard.cues.clear();
        if(op==1 || op==2 || op==3){
            int index=hit(a,b);
            if(op==1)pressed=index;
            if(index>=0)v.focus=unsigned(index);
            if(op!=3 || index!=std::exchange(pressed,-1) || index==-1)return false;
            op=index==-2?8:index==-3?9:6;
        }
        if(op==4)keyboard.Navigate(a>0?0x10:0x20);
        if(op==5)keyboard.Navigate(a>0?0x80:0x40);
        if(op==6){
            if(v.At(v.focus).command==keys::Command::Okay)return v.CanSave();
            if(v.focus>1 || v.focus!=(v.accented?1u:0u))keyboard.Activate();
        }
        if(op==7 && v.length<8 && ((a>=32 && a<=126) || keys::Accented.find(char32_t(a))!=keys::Accented.npos)){
            v.name[v.length++]=char16_t(a);v.name[v.length]=0;
            if(v.letter_case==keys::Case::Shift)v.letter_case=keys::Case::Lower;
        }
        if(op==8)return v.CanSave();
        if(op==9 && v.length)v.name[--v.length]=0;
        if(op==10)keyboard.Page();
        return false;
    }
    std::string result()const{
        std::string s;
        auto& v=keyboard.view;
        for(unsigned i=0;i<v.length;++i){
            unsigned c=v.name[i];
            if(c<128)s+=char(c);
            else{
                if(c>=2048){s+=char(224|(c>>12));s+=char(128|((c>>6)&63));}
                else s+=char(192|(c>>6));
                s+=char(128|(c&63));
            }
        }
        return s;
    }
    void ink(int a,int b,Pixel c,unsigned alpha=255){
        if(unsigned(a)>=unsigned(w) || unsigned(b)>=unsigned(h))return;
        auto& p=pixels[w*b+a];
        if(alpha==255){p=c|0xff000000;return;}
        Pixel out=0xff000000;
        for(int i=0;i<=16;i+=8)out|=((((p>>i)&255)*(255-alpha)+((c>>i)&255)*alpha)/255)<<i;
        p=out;
    }
    int px(float a)const{return int(std::round(ox+scale*a));}
    int py(float b)const{return int(std::round(oy+scale*b));}
    void bar(float a,float b,float dx,float dy,Pixel c,unsigned alpha=255){
        for(int j=py(b);j<std::max(py(b)+1,py(b+dy));++j)
            for(int i=px(a);i<std::max(px(a)+1,px(a+dx));++i)ink(i,j,c,alpha);
    }
    void label(std::u16string_view s,float a,float b,float height,Pixel color,float maxWidth=200){
        if(!ready)return;
        float units=0;
        for(auto ch:s){int n;stbtt_GetCodepointHMetrics(&font,ch,&n,nullptr);units+=n;}
        if(!units)return;
        const float size=std::min(stbtt_ScaleForMappingEmToPixels(&font,scale*height),maxWidth*scale/units);
        float at=px(a)-units*size*.5f;
        int x0,y0,x1,y1;stbtt_GetCodepointBitmapBox(&font,'A',size,size,&x0,&y0,&x1,&y1);
        int base=py(b)-(y1+y0)/2;
        for(auto c:s){
            int dx,dy,l,t,advance;
            auto* mask=stbtt_GetCodepointBitmap(&font,size,size,c,&dx,&dy,&l,&t);
            if(mask){
                for(int shadow=1;shadow>=0;--shadow)
                    for(int j=0;j<dy;++j)for(int i=0;i<dx;++i)
                        ink(int(std::round(at))+l+i+shadow,base+t+j+shadow*2,shadow?0:color,mask[j*dx+i]);
                stbtt_FreeBitmap(mask,nullptr);
            }
            stbtt_GetCodepointHMetrics(&font,c,&advance,nullptr);at+=advance*size;
        }
    }
    void cursor(float a,float b,float span){
        for(int dx:{-1,1})for(int dy:{-1,1}){
            float l=a+dx*span*.5f,r=b+dy*17;
            for(int i=4;i>=0;--i){
                unsigned c=i>0?0xc5a209:0xfff444;
                unsigned alpha=i>0?26:255;
                bar(l-(dx>0?13:0)-i,r-(dy>0?5:0)-i,13+2*i,5+2*i,c,alpha);
                bar(l-(dx>0?5:0)-i,r-(dy>0?13:0)-i,5+2*i,13+2*i,c,alpha);
            }
            bar(l-(dx>0?12:-1),r-(dy>0?3:-1),11,1.4f,0xffffff);
        }
    }
    void resize(int cw,int ch){
        if(w==cw && h==ch)return;
        w=cw;h=ch;
        scale=std::min(w/854.f,h/480.f);ox=(w-854*scale)*.5f;oy=(h-480*scale)*.5f;
        pixels.resize(size_t(w)*h);
        for(int j=0;j<h;++j)for(int i=0;i<w;++i){
            const float a=std::abs((i-w*.5f)/scale),b=std::abs((j-h*.5f)/scale);
            float edge=std::clamp(std::max((a-300)/129,(b-160)/80),0.f,1.f);
            float diamond=std::abs(std::fmod(a+b,102.f)-51);
            unsigned m=unsigned(edge*(7+(diamond<4?6:0)+std::fmod(13*i+31*j,5)));
            pixels[j*w+i]=0xff030203u+(m<<16)+((m*4/5)<<8)+m/3;
        }
        unsigned state=7721;
        auto rand01=[&]{state=state*1664525u+1013904223u;return (state>>8)/16777216.f;};
        for(int i=0;i<60;++i){
            int a=int(rand01()*w),b=int(rand01()*h),r=std::max(1,int((4+rand01()*18)*scale));
            for(int l=-r;l<=r;++l)for(int k=-r;k<=r;++k){
                float f=std::max(0.f,1.f-std::sqrt(float(l*l+k*k))/r);
                ink(a+k,b+l,i%3?0xfbd474:0x78dad4,unsigned(f*f*26));
            }
            ink(a,b,0xffecae,110);
        }
        for(float y:{81.f,128.f})for(int i=-225;i<=225;++i){
            float alpha=1-std::abs(i/226.f);
            bar(427+i,y-4,1,8,0xffdd95,unsigned(alpha*12));
            bar(427+i,y,1,1.5f,0xeacc80,unsigned(alpha*130));
        }
        background=pixels;
    }
    void draw(){
        pixels=background;
        auto& v=keyboard.view;
        for(unsigned i=0;i<v.length;++i)label({v.name.data()+i,1},310+32.6f*i,105,18,0xfffbf2,31);
        bar(295+32.6f*std::min(7u,v.length),116,29,2,0xe8d74c);
        for(unsigned i=0;i<v.Count();++i){
            auto k=v.At(i);
            std::u16string text;
            switch(k.command){
            case keys::Command::Alphabet:text=u"ABC/123";break;
            case keys::Command::Accents:text=u"À Á";break;
            case keys::Command::Caps:text=u"Caps";break;
            case keys::Command::Shift:text=u"Shift";break;
            case keys::Command::Okay:text=u"OK";break;
            default:text+=char16_t(k.glyph);break;
            }
            bool chosen=v.focus==i;
            if(chosen)cursor(x(k),y(k),k.command==keys::Command::Glyph?33:std::min(120.f,4+width(k)));
            label(text,x(k),y(k),21,chosen?0xffff62:k.active?0xf1efea:0xaaa6a3,width(k)-4);
        }
        for(int i=0;i<2;++i){
            float b=436+23*i;
            label(i?u"Clear":u"Choose",784,b,13,0xe1dfdb,61);
            const int r=std::max(1,int(9.5f*scale));
            for(int l=-r;l<=r;++l)for(int k=-r;k<=r;++k)
                if(l*l+k*k<=r*r)ink(px(828)+k,py(b)+l,0xd6d6d9);
            label(i?u"B":u"A",828,b,12,0x333334);
        }
    }
};
}
