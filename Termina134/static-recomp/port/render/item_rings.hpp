// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include "../frame.hpp"
#include <cmath>
#include <atomic>
#include <cstring>
#include <array>

namespace saria::port::ItemRings {
// Lazily generate one immutable atlas per style. The cross and the
// rings share a texture. Icons, prompts and ammunition stay live.
constexpr int side=128,tiles=8;
constexpr unsigned actionA=4,actionB=5,pad=6,gem=7;
constexpr float actionX=302,swordX=267,actionY=23,actionSize=31;
constexpr bool moon=true;
enum class Bindings { Native, Keyboard, MouseSwapped, Pad, ShoulderSwap };
inline std::atomic<Bindings> bindings{Bindings::Native};
// Published by the input thread. Snapshot six short captions once when
// making the sheet. Submitted frames retain the old shared_ptr unchanged.
using Captions=std::array<std::array<char,8>,6>;
inline std::atomic<Wide> captions[5][6]{};
inline std::atomic<unsigned> versions[5]{};
inline void setLabels(Bindings mode,const Captions& values){
    unsigned index=unsigned(mode);bool dirty=false;
    for(int i=0;i<6;++i){
        Wide bits{};std::memcpy(&bits,values[i].data(),7);
        if(captions[index][i].exchange(bits)!=bits)dirty=true;
    }
    if(dirty)++versions[index];
}
inline const char* label(Bindings mode,unsigned slot){
    static constexpr const char* native[]={"I","X","Y","II","A","B"};
    static constexpr const char* keys[]={"1","2","3","4","E","LMB"};
    static constexpr const char* padLabels[]={"LT","X","Y","RT","A","B"};
    static constexpr const char* swapped[]={"LB","X","Y","RB","A","B"};
    if(slot>=pad)return "";
    if(mode==Bindings::Native)return native[slot];
    if(mode==Bindings::Keyboard || mode==Bindings::MouseSwapped)
        return slot==actionB && mode==Bindings::MouseSwapped?"RMB":keys[slot];
    const bool swap=mode==Bindings::ShoulderSwap;
    if(moon && !slot)return swap?"RB+X":"RT+X";
    if(moon && slot==3)return swap?"RB+Y":"RT+Y";
    return (swap?swapped:padLabels)[slot];
}
// Vector strokes on a 5 x 7 design grid. Badges expand horizontally for chords.
inline const char* path(char c){
    switch(c){
    case '0':return "011030414536160501 0531";
    case '5':return "4000033344352606";
    case '6':return "40020516364544331303";
    case '7':return "004016";
    case '8':return "130110304133442616051333";
    case '9':return "43130301103041453616";
    case 'C':return "411001051646";
    case 'D':return "06002041452606";
    case 'F':return "060040 0333";
    case 'G':return "411001051636454323";
    case 'H':return "0006 4046 0343";
    case 'J':return "4045361605";
    case 'K':return "0006 400346";
    case 'N':return "06004640";
    case 'O':return "011030414536160501";
    case 'P':return "06003041423303";
    case 'Q':return "011030414536160501 2446";
    case 'S':return "40100102133344453606";
    case 'U':return "000516364540";
    case 'V':return "002640";
    case 'W':return "0006234640";
    case 'Z':return "00400646";
    case '1':return "122026 0646";
    case '2':return "01103041420646";
    case '3':return "003041423313 3344453606";
    case '4':return "3036 300444";
    case 'A':return "062046 1434";
    case 'B':return "06003041423303 3344453606";
    case 'E':return "40000646 0333";
    case 'I':return "0040 2026 0646";
    case 'L':return "000646";
    case 'M':return "0600234046";
    case 'R':return "06003041423303 2346";
    case 'T':return "0040 2026";
    case 'X':return "0046 4006";
    case 'Y':return "002340 2326";
    case '+':return "0343 2125";
    default:return "";
    }
}
inline bool stroke(char c,float x,float y){
    const char* s=path(c);
    while(*s){
        if(*s==' '){++s;continue;}
        float a=*s++-'0',b=*s++-'0';
        while(*s && *s!=' '){
            float u=*s++-'0',v=*s++-'0',dx=u-a,dy=v-b;
            float t=std::clamp(((x-a)*dx+(y-b)*dy)/std::max(1.f,dx*dx+dy*dy),0.f,1.f);
            float r=x-a-t*dx,h=y-b-t*dy;
            if(r*r+h*h<.43f)return true;
            a=u;b=v;
        }
    }
    return false;
}
template<bool plain,Bindings mode> inline const std::shared_ptr<const Atlas>& artwork(){
    static thread_local std::shared_ptr<const Atlas> image;
    static thread_local unsigned previous{};
    const unsigned version=versions[unsigned(mode)].load();
    if(image&&version==previous)return image;
    previous=version;
    image=[]{
        Captions live{};
        for(unsigned slot=0;slot<6;++slot){
            Wide bits=captions[unsigned(mode)][slot].load();
            std::memcpy(live[slot].data(),&bits,7);
        }
        auto a=std::make_shared<Atlas>(side*side*tiles);
        auto rgba=[](float r,float g,float b,float alpha=255){
            auto byte=[](float n){return U(std::clamp(n,0.f,255.f));};
            return byte(r)|(byte(g)<<8)|(byte(b)<<16)|(byte(alpha)<<24);
        };
        for(int y=0;y<side;++y)for(int x=0;x<side;++x){
            float u=x-63.5f,v=y-63.5f,r=std::hypot(u,v);
            float light=std::clamp(.54f-(v+.52f*u)/132,.03f,1.f);
            float glint=std::abs(std::abs(u+v)-73)<8?16:0;
            U color=0;
            if(r<62)color=rgba(12,7,8,(62-r)*39);
            if(r<59)color=rgba(30,18,14,238);
            if(r<56.7f)color=rgba(169+90*light+glint,112+123*light+glint,57+119*light+glint);
            if(r<52.3f)color=rgba(43,25,18,240);
            if(r<50.4f)color=rgba(205,160,93,222);
            if(r<49){
                const float glow=std::max(0.f,1-r/49);
                const float k=glow*26+light*15;
                color=moon?rgba(32+k,16+.75f*k,42+1.2f*k,202+30*(1-glow)):
                           rgba(6+.48f*k,30+k,31+.9f*k,201+30*(1-glow));
            }
            float jewel=std::abs(std::max(std::abs(u),std::abs(v))-54)+std::min(std::abs(u),std::abs(v));
            if(jewel<6)color=jewel<4?rgba(255,238,186):rgba(93,52,21);
            if(plain){
                const float k=22-12*v/64;
                color=r>=61?0:r>58?rgba(6,9,12,140):r>54?rgba(255,255,255,245):rgba(k,k+4,k+8,154);
            }
            // Signed distance to the two rounded arms of the cross.
            const float major=std::max(std::abs(u),std::abs(v));
            const float minor=std::min(std::abs(u),std::abs(v));
            const float da=major-52,db=minor-13;
            const float edge=std::hypot(std::max(da,0.f),std::max(db,0.f))+std::min(std::max(da,db),0.f)-7;
            U cross=0;
            if(edge<4)cross=rgba(4,7,9,168);
            if(edge<0)cross=plain?rgba(255,255,255,246):rgba(181+72*light,126+100*light,63+105*light);
            if(edge<-6)cross=plain?rgba(18,23,28,173):moon?rgba(49,29,52,240):rgba(10,47,45,240);
            if(!plain && edge<-8){
                if(minor+std::abs(major-38)<10 && major>=34)cross=rgba(245,220,154);
                if(major+minor<13)cross=rgba(190,135,62);
                if(major+minor<8)cross=rgba(255,240,194);
            }
            (*a)[y*side*tiles+x+side*pad]=cross;
            if constexpr(moon){
                // A six-sided stone cut on the rising diagonal. Shade each
                // facet in local coordinates without depending on another ROM.
                const float edgeX=std::abs(u), edgeY=std::abs(v);
                const float diagonal=(std::abs(u+v)-57.f)*.70710678f;
                const float cut=std::max({edgeX-56,edgeY-56,diagonal});
                U jewelColor=0;
                if(cut<4)jewelColor=rgba(2,15,6,235);
                if(cut<-3){
                    const float glow=std::clamp(1.f-std::abs(u+v)/52,0.f,1.f);
                    const bool upper=u+v<0;
                    const bool longFace=diagonal>=std::max(edgeX,edgeY)-56;
                    if(cut<-21)jewelColor=rgba(4+14*glow,176+61*glow,4+9*glow);
                    else if(longFace)jewelColor=upper?rgba(90,255,26):rgba(0,114,3);
                    else if(edgeY>edgeX)jewelColor=v<0?rgba(26,254,6):rgba(0,74,4);
                    else jewelColor=u<0?rgba(10,214,2):rgba(0,84,4);
                    if(cut<-18 && cut>=-22 && upper)jewelColor=rgba(97,255,45);
                }
                (*a)[y*side*tiles+x+side*gem]=jewelColor;
            }
            for(int slot=0;slot<int(pad);++slot){
                U pixel=color;
                if(v<-30){
                    const char* text=live[slot][0]?live[slot].data():label(mode,slot);
                    int length=int(std::strlen(text));
                    float h=v+47,b=std::hypot(std::max(0.f,std::abs(u)-8*(length-1)),h);
                    if(plain && b<16)pixel=b>13?rgba(255,255,255):rgba(21,26,31);
                    else if(b<16)pixel=b>14?rgba(236,194,126):(moon?rgba(33,19,32):rgba(6,31,31));
                    if(b<13 && std::abs(h)<10)
                        for(int k=0;k<length;++k)
                            if(stroke(text[k],(u+8*(length-1-2*k))/2.45f+2,h/2.55f+3))
                                pixel=plain?rgba(255,255,255):rgba(255,244,211);
                }
                (*a)[y*side*tiles+x+side*slot]=pixel;
            }
        }
        return a;
    }();
    return image;
}
inline const std::shared_ptr<const Atlas>& sheet(bool vanilla=false){
    switch(bindings.load()){
    case Bindings::Keyboard:return vanilla?artwork<true,Bindings::Keyboard>():artwork<false,Bindings::Keyboard>();
    case Bindings::MouseSwapped:return vanilla?artwork<true,Bindings::MouseSwapped>():artwork<false,Bindings::MouseSwapped>();
    case Bindings::Pad:return vanilla?artwork<true,Bindings::Pad>():artwork<false,Bindings::Pad>();
    case Bindings::ShoulderSwap:return vanilla?artwork<true,Bindings::ShoulderSwap>():artwork<false,Bindings::ShoulderSwap>();
    default:return vanilla?artwork<true,Bindings::Native>():artwork<false,Bindings::Native>();
    }
}
struct Batch {
    Draw d{};
    bool begin(Frame& f,U marker,bool vanilla=false){
        if(f.draws.size()>=65536||f.vertices.size()+f.sharedVertices+36>1048576)return false;
        U texel;
        if(!f.attach(sheet(vanilla),tiles*side,side,texel))return false;
        d.marker=marker;d.first=U(f.vertices.size());d.uiState=9;
        d.sampling=linearFilter|samplerWrap(0,0);
        auto& p=d.params;
        p.texel=texel;p.width=side*tiles;p.height=side;p.flags=2;
        p.model[0][0]=p.model[1][1]=p.model[2][2]=1;
        p.projection[0][1]=-1.f/120;p.projection[0][3]=1;
        p.projection[1][0]=-1.f/200;p.projection[1][3]=1;
        p.projection[2][3]=-.5f;p.projection[3][3]=1;
        return true;
    }
    void add(Frame& f,unsigned slot,float x,float y,float diameter,float opacity){
        for(int i:{0,1,2,2,1,3}){
            Vertex v{};
            v.position[0]=x+((i&1)?.5f:-.5f)*diameter;
            v.position[1]=y+((i&2)?.5f:-.5f)*diameter;
            v.uv[0]=(slot+float(i&1))/tiles;v.uv[1]=(i&2)?0.f:1.f;
            v.color[0]=v.color[1]=v.color[2]=1;
            v.color[3]=std::clamp(opacity,0.f,1.f);
            f.vertices.push_back(v);
        }
        d.count+=6;
    }
};
}
