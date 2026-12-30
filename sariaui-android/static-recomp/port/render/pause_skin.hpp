// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include "pause_art.hpp"
#include "hyrule_chart.hpp"
#include "oot3d/pause_tabs.h"
#include "oot3d/pause_prompt_layout.h"

namespace saria::port {
struct PauseSkin {
    using Page=OOT3D::PausePrompts::Page;
    using Tabs=OOT3D::PausePrompts::PauseTabs;
    using Label=std::u32string_view;
    bool mapAllowed=true,equippable=true,chooser=false,swap=false,prompts=true;
    unsigned language=0;
    U location=~0u;
    bool light=false;
    hyrule::State chart;
    std::shared_ptr<const hyrule::Paper> paper;
    float slide{},top{},slots{},bottom{};
    static constexpr std::array<std::array<Label,3>,3> names{{
        {U"Gear",U"Items",U"Map"},{U"Équipement",U"Objets",U"Carte"},{U"Equipo",U"Objetos",U"Mapa"}
    }};
    void panel(PauseBrush& a,bool items)const{
        a.origin(a.Left,slide);
        // A continuous backing under both cards, including their margins.
        // The old mirrored file-select tiles are never part of this rail.
        a.quad(0,0,152,240,0x163c35,0x081d1c);
        a.quad(150,0,2,240,0x0a211d,0x101e1a);
        a.quad(151.25f,0,.75f,240,0xccac67,0x836942);
        a.opacity=.22f;
        if(items)for(float x:{5.f,146.f}){
            a.line(x,32,x,210,.4f,0x9aaf73);
            for(float y:{72.f,77.f,82.f,205.f})a.diamond(x,y,1.1f,0xadc581);
        }
        a.opacity=1;
        if(items){
            a.frame(5,86,141,115,0x89bfbb,0x2b546b,0x112e41,7,.65f);
            for(int i=0;i<20;i++){
                const float x=21+27.26f*(i%5),y=102.4f+27.26f*(i/5);
                a.frame(x-12.45f,y-12.45f,24.9f,24.9f,0x598897,0x0b1e2c,0x142e3e,4.6f);
            }
            a.flourish(76,77.5,55);
            a.flourish(76,207.5,47);
            a.origin(a.Left,0,slots);
            a.frame(2.5f,30.5f,146.5f,36,0xa68d5d,0x28493d,0x132721,7);
            constexpr Label keys[]={U"I",U"X",U"Y",U"II"};
            constexpr float centers[]={20.4f,59.6f,90.5f,129.7f};
            for(int i=0;i<4;++i){
                float x=centers[i];
                if(i==0 || i==3)
                    a.frame(x-14.7f,33.3,29.4,29.4,0xbf9d60,0x10191b,0x202a28,6);
                else{
                    a.disc(x,48,14.65,0xb5985c);
                    a.disc(x,48,14,a.ink);
                }
                a.disc(x-11.5f,36,5.6f,a.gold);a.disc(x-11.5f,36,5.f,0x251e14);
                a.text(keys[i],x-11.5f,35.9f,7,8,a.gold);
            }
        }else{
            a.frame(4.4,33,141.8,88,0x91a875,0x284b37,0x112b24,7);
            // Quest silhouettes and learned-song pins are separate from the
            // equipment sprites. Outline their sockets without painting over
            // the live collectibles or the heart-piece progress artwork.
            constexpr U brass=0x968456;
            for(float y:{39.f,128.8f}){
                a.frame(108.8f,y,26.8f,81.1f,brass,0x213e31,0x0e241b,7);
                for(int j=0;j<4;++j){
                    float cy=y+10.6f+j*19.8f;
                    a.ring(122.2f,cy,6.4f,.48f,0x50715c);
                    a.diamond(122.2f,cy,1.7f,0x556f52);
                }
            }
            // Draw empty sockets behind the game's progress overlays.
            a.quad(13.5f,47.7f,29.2f,30.f,0x967f52,0xc4a76c,576.5f,448.5f,63,63);
            a.quad(14.3f,48.6f,27.6f,28.1f,0x0b1c18,0x122f26,576.5f,448.5f,63,63);
            a.frame(16.4,94.7,23.5,23.5,brass,0x10231c,0x142e23,5);
            a.line(53,109,92,109,1.35f,brass);
            for(float x:{53.f,72.5f,92.f}){
                a.disc(x,109,8.45f,brass);a.disc(x,109,7.8f,0x10231c);
                a.ring(x,109,6,.5f,0x294938);
                a.diamond(x,109,2.45f,0x486048);
            }
            for(int i=0;i<6;++i){
                constexpr float x[]={72.5f,91.7f,91.7f,72.5f,53.4f,53.4f};
                constexpr float y[]={46.5f,56.8f,78.1f,88.5f,78.1f,56.8f};
                int next=(i+1)%6;
                a.line(x[i],y[i],x[next],y[next],2.3f,brass);
            }
            auto socket=[&](float x,float y){
                a.disc(x,y,9.2f,brass);
                a.disc(x,y,8.5f,0x0c231d);
                a.disc(x,y,7.8f,0x233d31);
                a.diamond(x,y,2.2f,0x486048);
            };
            for(float s:{-1.f,1.f}){
                for(float y:{56.8f,78.1f})socket(72.5f+s*19.15f,y);
                socket(72.5f,67.5f+s*21);
            }
            a.glow(72.5f,67.5f,17,0xffce69,.17f);
            a.triangle(72.5f,58.8f,4.7f,0xffde90);
            for(float x:{67.6f,77.4f})a.triangle(x,67.2f,4.7f,0xdba956);
            a.flourish(75,124.1f,56);
            a.frame(4.4,127,141.8,85.7,0x91a875,0x284b37,0x112b24,7);
            for(int i=0;i<9;++i){
                float x=33.9f+29.3f*(i%3),y=140.6f+28*(i/3);
                a.frame(x-13,y-12.8f,26,25.6f,0x648365,0x0b201b,0x173029,4.9f);
            }
        }
    }
    void chrome(PauseBrush& a,unsigned selected,bool world=false)const{
        const auto& title=names[language];
        const auto& labels=OOT3D::PausePrompts::LocalizedText[language];
        a.origin(a.Across,0,top);
        a.quad(0,0,1,29,0x34583d,0x0d231d);
        a.quad(0,0,1,.5,0x8a985c,0x8a985c);
        a.quad(0,27.25f,1,.4f,a.bronze,a.bronze);
        a.quad(0,28.35f,1,.65f,a.gold,a.bronze);
        a.origin(a.Left,0,top);
        a.emblem(selected,15,14,1.55f);
        constexpr Label heading[]={U"Map of Hyrule",U"Carte d'Hyrule",U"Mapa de Hyrule"};
        a.text(world?heading[language]:title[selected],28,14,13,85,a.cream,true);
        a.origin(a.Middle,0,top);a.flourish(0,14,40);
        if(prompts){
            a.origin(a.Right,0,top);
            a.opacity=chooser?.4f:1.f;
            for(int i=0;i<2;++i){
                float x=-96+17*i;
                a.frame(x-7,8.5,14,11,0xc2a46c,0x25382a,0x13251b,4.5f);
                a.text(swap?(i?U"ZR":U"ZL"):(i?U"R":U"L"),x,14,7.6f,11,a.gold);
            }
            a.text(labels[OOT3D::PausePrompts::ChangeTab],-39,14,8.4f,60);
            a.opacity=1;
        }
        a.origin(a.Across,0,bottom);
        a.quad(0,Tabs::top,1,26,0x262a1e,0x0d1814);
        a.quad(0,Tabs::top,1,.55f,a.gold,a.bronze);
        a.origin(a.Left,0,bottom);
        Tabs tabs{mapAllowed};
        for(unsigned i=0;i<tabs.count();++i){
            bool active=i==selected;
            float x=tabs.edge(i)+1.35f,w=tabs.edge(i+1)-x-1.35f;
            float y=active?216.4f:218.1f;
            a.frame(x,y,w,237.7f-y,active?a.gold:0x6f6749,
                    active?0x558553:0x202c22,active?0x163d2b:0x121e1a,6.5f);
            if(active){
                a.diamond(x+w*.5f,y,2);
                a.line(x+7,236.1f,x+w-7,236.1f,.45f,a.gold);
            }
            a.emblem(i,x+8.2f,227.4f,.97f);
            a.text(title[i],x+(w+10)*.5f,227.4f,9,w-17,active?a.cream:0xdcd3b8);
        }
        if(!prompts)return;
        a.origin(a.Actions,0,bottom);
        auto key=[&](float x,Label key,Label label,bool enabled,float space){
            a.opacity=enabled?1:.44f;
            const bool shoulder=key==U"ZL" || key==U"ZR";
            a.frame(x,221.4f,13,11.8f,0xc2a46c,0x443b29,0x211e18,shoulder?4.2f:5.9f);
            a.text(key,x+6.5f,227.3f,7.4f,11,a.gold);
            a.text(label,x+15+space*.5f,227.3f,8.3f,space);
            a.opacity=1;
        };
        if(selected==2){
            key(-158,U"",labels[2],true,65);
            a.disc(-151.5f,227.3f,4.1f,a.gold);
            a.disc(-151.5f,227.3f,3.4f,a.ink);
            a.disc(-151.5f,227.3f,2.5f,a.gold);
            key(-67,U"B",labels[3],true,44);
        }else{
            key(-248,U"A",labels[0],selected==1 || equippable,36);
            key(-192,U"B",labels[1],true,37);
            a.origin(a.Equip,0,bottom);
            key(-134,swap?U"L":U"ZL",labels[4].substr(2),selected==1 && !chooser,47);
            key(-67,swap?U"R":U"ZR",labels[5].substr(2),selected==1 && !chooser,47);
        }
    }
    // Use the original live transforms, including the drag and equip
    // animations. The 3DS stores the units digit first, with unused digits
    // parked outside the visible panel.
    struct Bounds {float l=1e6f,t=1e6f,r=-1e6f,b=-1e6f;};
    static Bounds bounds(const Draw& d,const Vertex* v,unsigned count){
        const auto& m=d.params.model;
        const auto& p=d.params.projection;
        Bounds ext;
        for(unsigned j=0;j<count;++j){
            auto pos=v[j].position;
            float u=m[0][0]*pos[0]+m[0][1]*pos[1]+m[0][3];
            float w=m[1][0]*pos[0]+m[1][1]*pos[1]+m[1][3];
            float x=120.f*16/9-200*(u*p[1][0]+w*p[1][1]+p[1][3]);
            float y=120-120*(u*p[0][0]+w*p[0][1]+p[0][3]);
            ext.l=std::min(ext.l,x);ext.r=std::max(ext.r,x);
            ext.t=std::min(ext.t,y);ext.b=std::max(ext.b,y);
        }
        return ext;
    }
    bool counter(Frame& f,Draw& d,U texel,bool hud=false)const{
        if(d.params.width!=256 || d.params.height!=128 || d.count!=12)return false;
        const Vertex* v=f.vertices.data()+d.first;
        auto digit=[](const Vertex* q){
            int n=int(std::round(q->uv[0]*256/12));
            return n>=0 && n<10 && std::abs(q->uv[0]*256-12*n)<.1f &&
                std::abs(q->uv[1]-1)<.001f && std::abs(q[5].uv[1]*128-116)<.1f?n:-1;
        };
        const int units=digit(v),tens=digit(v+6);
        if(units<0)return false;
        auto q=bounds(d,v,6);
        if(!hud && (q.l>152 || q.t>212 || q.b<0)){d.count=0;return true;}
        const auto second=bounds(d,v+6,6);
        bool pair=tens>=0 && second.r<=q.r && second.r>q.l-4;
        const char32_t value[]={char32_t(U'0'+std::max(0,tens)),char32_t(U'0'+units)};
        const float width=pair?14.8f:9.4f;
        const float x=q.r-width*.5f,y=(q.b+q.t)*.5f;
        PauseBrush a(f,texel,light);
        if(hud)a.origin(a.Left,200-120.f*16/9);
        a.opacity=v->color[3];
        bool dim=v->color[0]<.55f && v->color[1]<.55f;
        U tint=dim?0xb0b8b6:v->color[0]<.6f && v->color[1]>.7f?0x7bff86:0xfff9e9;
        a.text(Label(value+(pair?0:1),pair?2:1),x,y,10.4f,width-2,tint);
        d=a.draw;
        return true;
    }
    bool cursor(Frame& f,Draw& d,U texel)const{
        if(d.params.width!=128 || d.params.height!=128 || d.count!=48)return false;
        auto v=f.vertices.data()+d.first;
        if(std::abs(v[0].uv[0])>.008f || std::abs(v[0].uv[1]-1)>.008f ||
           std::abs(v[24].uv[0]-.5f)>.008f)return false;
        auto q=bounds(d,v,24);
        if(q.r<0 || q.l>151 || q.b<0 || q.t>215 || q.r-q.l>65 || q.b-q.t>65)return false;
        float w=q.r-q.l,h=q.b-q.t;
        PauseBrush a(f,texel,light);
        const float pulse=v[24].color[3];
        a.opacity=v[0].color[3];
        a.outline(q.l-.25f,q.t-.25f,w+.5f,h+.5f,5.7f,0x493216);
        a.outline(q.l+.25f,q.t+.25f,w-.5f,h-.5f,5.2f,0xffd55c);
        a.opacity*=.65f+.35f*pulse;
        for(float x:{q.l+.8f,q.r-.8f}){
            a.glow(x,q.t+h/2,5.f,0xffc343,.56f);
            a.diamond(x,q.t+h/2,1.55f,0xfff7af);
        }
        d=a.draw;
        return true;
    }
    // Elemental arrows are three tiny square indicators on the bow.
    // Keep their availability tint and motion, replacing only the badges.
    bool arrows(Frame& f,Draw& d,U texel)const{
        if(d.count!=24 || d.params.width!=128 || d.params.height!=128)return false;
        auto v=f.vertices.data()+d.first;
        for(int j=1;j<=3;++j)
            if(std::abs(v[6*j].uv[0]*128-16*(j-1))>.1f ||
               std::abs(v[6*j].uv[1]*128-16)>.1f)return false;
        // Preserve the active arrow icon when it is present.
        if(bounds(d,v,6).l<152)return false;
        PauseBrush a(f,texel,light);
        constexpr U hues[]={0xff6c47,0x75caff,0xffdb63};
        for(int j=1;j<=3;++j){
            v=f.vertices.data()+d.first+6*j;
            auto q=bounds(d,v,6);
            if(q.l>=152 || q.r<=0 || q.t>=214 || q.b<=0)continue;
            float x=(q.l+q.r)/2,y=(q.t+q.b)/2,r=(q.r-q.l)/2;
            a.opacity=v->color[3];
            a.disc(x,y,r,0x0b1516);
            a.diamond(x,y,r*.86f,hues[j-1]);
            a.disc(x-.35f,y-.5f,r*.21f,0xffffff);
        }
        d=a.draw;
        return true;
    }
    // The worn sword, shield and tunic have a separate three-quad pass.
    // Use its live positions and fade while matching the rounded sockets.
    bool equipped(Frame& f,Draw& d,U texel)const{
        if(d.count!=18)return false;
        const auto* v=f.vertices.data()+d.first;
        if(std::abs(v[0].uv[0]*512-160)>.1f || std::abs(v[0].uv[1]-1)>.001f ||
           std::abs(v[5].uv[0]*512-204)>.1f)return false;
        PauseBrush a(f,texel,light);
        for(unsigned i=0;i<18;i+=6){
            // A quad append can grow the vertex buffer.
            v=f.vertices.data()+d.first+i;
            auto q=bounds(d,v,6);
            if(q.l>=152 || q.r<0 || q.t>=214 || q.b<0 || v->color[3]<=0)continue;
            a.opacity=v->color[3];
            a.outline(q.l,q.t,q.r-q.l,q.b-q.t,4.9f,0x73ffca);
        }
        d=a.draw;
        return true;
    }
    // Consume only known pause layers. Leave game models, description
    // glyphs, item sprites and the original equip animation live.
    // The room atlas, keys, boss and player pins remain owned by the game.
    // Build the surrounding survey grid and floor rail in the same coordinate
    // space as the live quads so the original floor hit tests stay valid.
    static bool dungeonRail(const Draw& d){
        return !d.screen && !d.mesh && !(d.params.flags&1) && !d.params.projection[3][2] &&
               d.params.width==512 && d.params.height==256 && (d.count==150 || d.count==300);
    }
    void dungeon(Frame& f,U texel)const{
        auto ui=[&](const Draw& d){
            return !d.screen && !d.mesh && !(d.params.flags&1) && d.count &&
                   !d.params.projection[3][2] && Wide(d.first)+d.count<=f.vertices.size();
        };
        // DungeonSides can submit the 50-quad atlas intact, or split it
        // into a backing, a front rail and a separate parchment. Neither
        // the presence nor the size of that parchment is a page signal.
        // With no separate parchment the backing can also have 25
        // quads. DungeonSides always defers the controls until last.
        auto rail=f.draws.end();
        for(auto it=f.draws.begin();it!=f.draws.end();++it)
            if(ui(*it) && dungeonRail(*it))rail=it;
        if(rail!=f.draws.end() && rail->count==300){
            // Keep the same foreground ordering as DungeonSides::NativeDraw.
            auto* v=f.vertices.data()+rail->first;
            int dst=0;
            for(int q=13;q<=37;++q)
                std::copy_n(v+6*q,6,v+6*dst++);
            rail->count=150;
        }
        auto cursor=std::find_if(f.draws.begin(),f.draws.end(),[&](const Draw& d){
            return ui(d) && d.count==48 && d.params.width==128 && d.params.height==128;
        });
        PauseBrush a(f,texel,light);
        a.origin(a.Across);
        a.quad(0,0,1,240,0x1b332c,0x091714);
        a.origin(a.Dungeon);
        a.frame(95,32,237,179,0xb59d62,0x346052,0x163c36,7);
        a.opacity=.24f;
        for(int j=-9;j<=9;j++)a.line(213.33f+12*j,36,213.33f+12*j,207,.33f,0xb8ddbb);
        for(int j=-7;j<=7;j++)a.line(99,121.5f+12*j,328,121.5f+12*j,.33f,0xb8ddbb);
        a.opacity=1;
        for(float x:{75.f,355.7f}){
            a.frame(x-19,57,38,149,0x967245,0x25392c,0x10251f,7);
            a.flourish(x,57,13);
        }
        constexpr Label equipment[]={U"Gear",U"Objets",U"Equipo"};
        constexpr Label levels[]={U"Floors",U"Étages",U"Pisos"};
        a.text(equipment[language],75,68,9,33,a.gold);
        a.text(levels[language],355.7f,68,9,33,a.gold);
        for(int i=0;i<3;++i)a.frame(62,83.7f+i*30.4f,26,26,0x957446,0x223127,0x0c1e19,5);
        // The first 14 scene IDs are the ordinary dungeon interiors.
        // Unknown scenes and other languages keep their localized nameplate.
        constexpr Label names[]={U"Inside the Deku Tree",U"Dodongo's Cavern",U"Inside Jabu-Jabu's Belly",
            U"Forest Temple",U"Fire Temple",U"Water Temple",U"Spirit Temple",U"Shadow Temple",
            U"Bottom of the Well",U"Ice Cavern",U"Ganon's Tower",U"Gerudo Training Ground",
            U"Thieves' Hideout",U"Inside Ganon's Castle"};
        const bool named=language==0 && location<std::size(names);
        if(named){
            a.frame(134,35,158,18,0xb79559,0x284936,0x11241e,6);
            a.text(names[location],213,44,11.7f,144);
        }
        if(rail!=f.draws.end())
            for(int i:{4,5})for(int j=0;j<6;++j)f.vertices[rail->first+i*6+j].color[3]=0;
        a.frame(59,174,32,21,0x8e7144,0x1a302a,0x0f1e19,5);
        for(int i=18;rail!=f.draws.end() && i<=22;++i){
            auto* v=f.vertices.data()+rail->first+6*i;
            if(v->color[3]<=0)continue;
            auto b=bounds(*rail,v,6);
            const float x=(b.r+b.l)*.5f,y=(b.t+b.b)*.5f;
            if(x<310 || x>400 || y<35 || y>212)continue;
            // Column one contains 5F through B6. Unrecognized cells
            // (including special basement art) keep the native legend.
            const float src=(1-v[0].uv[1])*256-.5f;
            int row=int(std::round(src/22));
            if(std::abs(v[0].uv[0]*512-64.5f)>.1f || row<0 || row>10 || std::abs(src-22*row)>.1f)continue;
            const char32_t label[]={row<5?char32_t('5'-row):U'B',row<5?U'F':char32_t('1'+row-5)};
            for(int j=0;j<6;++j)v[j].color[3]=0;
            a.frame(x-15,y-9,30,18,0x88724b,0x263c2d,0x101f1c,5);
            a.text({label,2},x,y,11,18);
        }
        if(cursor!=f.draws.end() && Wide(cursor->first)+48<=f.vertices.size()){
            auto* v=f.vertices.data()+cursor->first;
            auto b=bounds(*cursor,v,24);
            if(b.r-b.l>6 && b.r-b.l<50 && b.b-b.t<50 && v[0].color[3]>0){
                float x=(b.l+b.r)/2,y=(b.t+b.b)/2;
                cursor->count=0;
                for(float sign:{-1.f,1.f}){
                    a.diamond(x+sign*17,y,3.7f,0xffdf89);
                    a.glow(x+sign*17,y,10,0xffc549,.42f);
                }
                a.line(x-12,b.t,x+12,b.t,.95f,a.gold);
                a.line(x-12,b.b,x+12,b.b,.95f,a.gold);
            }
        }
        // Insert one opaque plate below the room layer even during the
        // first upload or a floor change. Discard every legacy paper tile.
        auto start=f.draws.end();
        for(auto it=f.draws.begin();it!=f.draws.end();++it){
            auto& d=*it;
            if(!ui(d))continue;
            const U w=d.params.width,h=d.params.height;
            if(!w || !h)continue;
            // An early duplicate paper draw can precede the scene fade.
            // Never let it or a four-vertex world sprite anchor the grid.
            if(start==f.draws.end() && d.count%6==0 && !(w==1024 && h==512))start=it;
            if((d.marker && d.marker==f.pause.background) || (w==1024 && h==512) ||
               (h==8 && (w==8 || w==64)) ||
               (w==512 && h==256 && it!=rail && (d.count==144 || dungeonRail(d)))){
                d.count=0;continue;
            }
            // In an unsplit submission the rooms can follow the rail.
            if(it!=rail && !(d.count%6)){
                if(it<rail)d.sampling|=linearFilter;
                for(U j=0;j<d.count;++j){
                    auto& c=f.vertices[d.first+j].color;
                    // The room's teal pulse reaches (0,.245,.196).
                    // Stabilize the entire ramp, including its darkest tick.
                    // Black undiscovered cells and white map pins stay intact.
                    if(c[0]<.01f && c[1]>.1f && c[2]>.08f && c[1]>c[2]){
                        c[0]=.38f;c[1]=.89f;c[2]=.74f;
                    }
                }
            }
            if(w==256 && h==128 && d.count==18){
                // Dungeon keys use the same units-first digit atlas as
                // the HUD. Never revive collapsed (unavailable) cells.
                for(U j=0;j<18;j+=6){
                    auto* v=f.vertices.data()+d.first+j;
                    auto box=bounds(d,v,6);
                    int n=int(std::round(v->uv[0]*256/12));
                    if(n<0 || n>9 || std::abs(v->uv[1]*128-68)>.1f || box.r<=box.l || box.b<=box.t || v->color[3]<=0)continue;
                    char32_t glyph=U'0'+n;
                    a.opacity=v->color[3];
                    a.text({&glyph,1},(box.r+box.l)*.5f,(box.t+box.b)*.5f,12,9);
                    a.opacity=1;
                    for(int k=0;k<6;k++)f.vertices[d.first+j+k].color[3]=0;
                }
            }
            if(d.params.width==256 && d.params.height==256 && d.count==18 &&
               d.marker!=f.pause.header)d.count=0;
            // Keep the localized dungeon name, moved below the new header.
            if(d.params.width==256 && d.params.height==512 && d.count==6 &&
               Wide(d.first)+6<=f.vertices.size() && bounds(d,&f.vertices[d.first],6).t<15){
                if(named)d.count=0;else d.params.model[1][3]+=24;
            }
        }
        if(start!=f.draws.end())f.draws.insert(start,a.draw);
    }
    bool apply(Frame& f,bool* chartActive=nullptr)const{
        if(chartActive)*chartActive=false;
        const auto& p=f.pause;
        if(!p.header || !f.menu || f.vertices.size()+f.sharedVertices+12288>1048576)return false;
        auto has=[&](U marker){
            return marker && std::any_of(f.draws.begin(),f.draws.end(),[&](const Draw& d){
                return !d.screen && !d.mesh && d.marker==marker && d.count;
            });
        };
        if(!has(p.header) || (p.inventory && !has(p.tabs)))return false;
        U texel;
        if(!f.attach(PauseArt::get(light).sheet,PauseArt::width,PauseArt::height,texel))return false;
        if(!p.inventory && !p.dungeon && paper &&
           hyrule::Chart{chart,language,light}.compose(f,texel,*paper,[&]{
               PauseBrush bar(f,texel,light);
               chrome(bar,2,true);
               f.draws.push_back(bar.draw);
           })){
            f.pause.customChart=true;
            if(chartActive)*chartActive=true;
            return true;
        }
        if(p.dungeon)dungeon(f,texel);
        bool items=(f.menuId&256)!=0;
        // Keep the description and both text passes inside the usable
        // space. Their shared baseline is animated by the game.
        if(p.inventory){
            for(size_t i=0;i+2<f.draws.size();++i){
                auto& d=f.draws[i];
                if(d.marker==p.background)break;
                auto& m=d.params.model;
                if(d.screen || d.mesh || d.count!=4 || d.params.width!=256 || d.params.height!=256 ||
                   d.params.projection[3][2] || d.first+4>f.vertices.size() ||
                   f.vertices[d.first].position[0]!=-160 || f.vertices[d.first].position[1]!=-41 ||
                   f.draws[i+1].count<8 || f.draws[i+1].count!=f.draws[i+2].count ||
                   f.draws[i+1].params.texel!=f.draws[i+2].params.texel)continue;
                float rise=std::max(0.f,m[1][3]+41*m[1][1]-209.f);
                for(size_t j=i;j<=i+2;j++)f.draws[j].params.model[1][3]-=rise;
                break;
            }
        }
        bool panelActive=false,world=false;
        for(auto& d:f.draws){
            if(d.screen || d.mesh || (d.params.flags&1) || !d.marker || !d.count ||
               Wide(d.first)+d.count>f.vertices.size())continue;
            if(d.marker==p.background){
                if(p.inventory)d.count=0;
                panelActive=p.inventory;
                world=!p.inventory && !p.dungeon;
                continue;
            }
            if(d.marker==p.shadow || d.marker==p.header)world=panelActive=false;
            if(d.marker==p.header || d.marker==p.title || d.marker==p.icons ||
               d.marker==p.text || d.marker==p.corner){
                d.count=0;
                continue;
            }
            if(d.marker==p.tabs && p.inventory){
                PauseBrush a(f,texel,light);
                panel(a,items);
                d=a.draw;
                continue;
            }
            if(d.count%6)continue;
            const auto W=d.params.width,H=d.params.height;
            auto* v=f.vertices.data()+d.first;
            auto near=[](float a,float b){return std::abs(a-b)<.1f;};
            // Register the entire world-map group, including its pin,
            // clouds, selected location and cursor. The edge vignette
            // remains attached to the viewport. Inverted in menuPointer.
            if(world && W>=128 && !d.params.projection[3][2])d.marker=Draw::pauseMap;
            if(!panelActive)continue;
            if((items && (counter(f,d,texel) || arrows(f,d,texel))) || cursor(f,d,texel))continue;
            if(items && W==256 && H==256 && d.count==222 && near(v[0].uv[1],1) &&
               near(v[5].uv[0]*W,123.5f)){
                // The grid, tab cards and slot frames share a sprite sheet.
                for(int q:{0,1,9,10,11,12,13,14,15,16,17,18,19,20,21,22,23,24})
                    for(int j=0;j<6;++j)v[6*q+j].color[3]=0;
            }
            if(items && W==128 && H==128 && d.count==24 && near(v[0].uv[0]*W,67) &&
               near(v[0].uv[1]*H,77))d.count=0;
            if(!items && W==512 && H==256){
                if(equipped(f,d,texel))continue;
                if(d.count==108 && near(v[0].uv[0]*W,.5f))d.count=0;
                if(d.count==246 && near(v[6].uv[0]*W,160.5f)){
                    // Only the empty heart uses this row. The partial
                    // piece graphics remain live as progress changes.
                    if(near(v[6].uv[1]*H,207.5f))
                        for(int j=6;j<12;++j)v[j].color[3]=0;
                    for(int q:{2,3,4,6,7,9,10,11,12,13,14,16,17,21,22,23})
                        for(int j=0;j<6;++j)v[6*q+j].color[3]=0;
                }
            }
        }
        PauseBrush a(f,texel,light);
        chrome(a,p.inventory?(items?1:0):2);
        f.draws.push_back(a.draw);
        return true;
    }
};
} // namespace saria::port
