// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include "port/frame.hpp"
#include <array>
#include <span>
#include <bit>
#include <string_view>

namespace saria::port {
// InventoryArt.java paints immutable plates once per session. Keep them
// attached like HD glyph pages. The renderer never reads a Java bitmap.
struct InventorySkin {
    // Deltas in title coordinates, mirrored by ScreenMap. Both sections
    // retain their native size and share the Gear slide.
    static constexpr float gearShift=-44, questShift=150;
    static constexpr U unitsW=1024,unitsH=600;
    static constexpr U width=2*unitsW,height=2*unitsH;
    std::array<std::shared_ptr<const Atlas>,5> pages;
    using TitlePainter=std::shared_ptr<const Atlas>(*)(std::u32string_view,int,int);
    TitlePainter paintTitle;
    explicit InventorySkin(TitlePainter painter=nullptr):paintTitle(painter){}
    static constexpr int titleWidth=816,titleHeight=96;
    struct Title {
        std::array<char32_t,64> letters{};
        unsigned length{};
        std::u32string_view name()const{return {letters.data(),length};}

        // The map emits a series of black outline passes, then the face.
        // Runs can split mid-word. Read only the face's ltn16 cell IDs.
        void read(const Vertex* v){
            if(length==letters.size() || v->color[0]<.5f || v->color[3]<=0)return;
            int x=std::lround(v->uv[0]*256),y=std::lround((1-v->uv[1])*256);
            if(x<0 || x>=256 || y<0 || y>=216 || x%16 || y%18 ||
               std::abs((v[5].uv[0]-v->uv[0])*256-16)>.1f ||
               std::abs((v->uv[1]-v[5].uv[1])*256-18)>.1f)return;
            int cell=y/18*16+x/16;
            if(cell==95 || cell==96)return;
            letters[length++]=char32_t(cell+(cell<95?32:64));
        }
    };
    // One immutable texture per active name, shared by queued frames.
    Title lastTitle;
    std::shared_ptr<const Atlas> titleInk;
    static bool inventory(U page){return page>=Frame::Gear && page<=Frame::Items;}
    static bool book(U page){return page==Frame::Notebook || page==Frame::Schedule;}
    static bool offering(U page){return page==Frame::GiveItem || page==Frame::GiveMask;}
    // Endpoints are the same 432-unit canvas used by DekUI's handoff
    // cursor and ScreenMap. Rasterize once, independently of game resolution.
    static constexpr int giftW=864,giftH=1200;
    std::array<std::shared_ptr<const Atlas>,2> offers;
    std::shared_ptr<const Atlas> offerSheet(bool masks){
        auto& cached=offers[masks];
        if(cached || !paintTitle)return cached;
        auto sheet=std::make_shared<Atlas>(giftW*giftH,0);
        auto panel=[&](float x,float y,float w,float h,float radius,U edge,U fill){
            const int l=int(x*6),t=int(y*6),r=int((x+w)*6),b=int((y+h)*6);
            const int rad=int(radius*6);
            for(int j=std::max(t,0);j<std::min(b,giftH);j++)
                for(int i=std::max(l,0);i<std::min(r,giftW);i++){
                    int dx=std::max(0,rad-std::min(i-l,r-1-i));
                    int dy=std::max(0,rad-std::min(j-t,b-1-j));
                    int d=dx*dx+dy*dy;
                    if(d<=rad*rad)(*sheet)[j*giftW+i]=d>(rad-3)*(rad-3)?edge:fill;
                }
        };
        auto ink=[&](std::u32string_view text,int cx,int cy,int w){
            auto label=paintTitle(text,w,96);
            if(!label || label->size()!=size_t(w*96))return false;
            for(int j=0;j<96;j++)for(int i=0;i<w;i++){
                U src=(*label)[j*w+i],a=src>>24;
                U& dst=(*sheet)[(cy+j-48)*giftW+cx+i-w/2];
                auto mix=[&](int k){return ((((src>>k)&255)*a+((dst>>k)&255)*(255-a))/255)<<k;};
                if(a)dst=0xff000000|mix(0)|mix(8)|mix(16);
            }
            return true;
        };
        constexpr U gold=0xff84c2ed,walnut=0xf2231720;
        panel(0,0,144,200,6,gold,walnut);
        panel(2,2,140,20,5,0xff567aa7,0xff34244d);
        panel(7,24,130,1,0.5f,gold,gold);
        // The extra four item positions are a separate horizontal strip.
        const float scale=masks?.46f:.53f;
        const float step=scale*(masks?42:48);
        const float y0=(masks?76.9f:53.5f)-29;
        const float size=step-1.6f;
        for(int y=0;y<4;y++)for(int x=0;x<(masks?6:5);x++){
            float cx=12-8.9f+scale*(masks?25:32)+step*x;
            float cy=y0+scale*(28+48*y);
            panel(cx-size/2,cy-size/2,size,size,3,0xff739880,0xff30261c);
        }
        if(!masks)for(int i=0;i<4;i++)
            panel(12+6.5f+(29+47*i)*scale-11.5f,138,23,23,4,gold,0xff352536);
        panel(5,169,134,1,.5f,gold,gold);
        panel(5,174,61,21,6,gold,0xff3d4930);
        panel(70,174,69,21,6,0xff7292b7,0xff322336);
        if(!ink(masks?U"Offer a mask":U"Offer an item",432,74,724) ||
           !ink(U"A   Give",213,1107,326) || !ink(U"B   Back",627,1107,350))return {};
        return cached=std::move(sheet);
    }
    bool offer(Frame& f){
        const bool masks=f.dekPage==Frame::GiveMask;
        const auto eligible=[&](const Draw& d){
            return d.marker==Frame::menuBatch && !d.screen && !d.mesh && d.params.flags==2 &&
                d.count && d.count%6==0 && Wide(d.first)+d.count<=f.vertices.size();
        };
        auto at=std::find_if(f.draws.begin(),f.draws.end(),eligible);
        if(at==f.draws.end())return false;
        auto sheet=offerSheet(masks);
        U image;
        if(!sheet || !f.attach(sheet,giftW,giftH,image))return false;
        Draw panel=*at;
        // Retain inventory icons, quantities, animated selection and the
        // independent MessageWindow. Replace the panel, prompt and help strip.
        for(auto& d:f.draws){
            if(!eligible(d))continue;
            U kept=0;
            for(U j=d.first;j<d.first+d.count;j+=6){
                Vertex* v=f.vertices.data()+j;
                float l=1e6f,r=-l,t=l,b=r;
                for(int k=0;k<6;k++){
                    auto p=v[k].position;
                    l=std::min(l,p[0]);r=std::max(r,p[0]);t=std::min(t,p[1]);b=std::max(b,p[1]);
                }
                float x=(l+r)*.5f-f.offerOffset;
                bool rail=x<144 && r-l<260;
                if(rail && (b<=52 || t>=204 || r-l>38 || b-t>38))continue;
                if(kept+d.first!=j)std::copy_n(v,6,f.vertices.data()+kept+d.first);
                kept+=6;
            }
            d.count=kept;
        }
        panel.params.texel=image;panel.params.width=giftW;panel.params.height=giftH;
        panel.first=U(f.vertices.size());panel.count=6;panel.sampling=linearFilter;
        for(int k:{0,1,2,2,1,3}){
            Vertex v{};
            v.position[0]=f.offerOffset-12+(k&1?144:0);
            v.position[1]=29+(k&2?200:0);
            v.uv[0]=k&1?1:0;v.uv[1]=k&2?0:1;
            std::fill_n(v.color,4,1.f);
            f.vertices.push_back(v);
        }
        f.draws.insert(at,panel);
        return true;
    }
    static bool supported(U page){return offering(page) || inventory(page) || book(page) || page==Frame::Map;}
    static U sheetIndex(U page){return page==Frame::Map?4:book(page)?3:page-1;}
    void install(U page,std::span<const int32_t> argb){
        if(offering(page) || !supported(page) || argb.size()!=width*height)return;
        auto data=std::make_shared<Atlas>(argb.size());
        for(size_t i=0;i<argb.size();++i){
            U p=argb[i];
            (*data)[i]=(p&0xff00ff00u)|((p&255)<<16)|((p>>16)&255);
        }
        pages[sheetIndex(page)]=std::move(data);
    }
    // The US 1.1 Gear handler reads one {up, down, left, right} row per
    // slot. Update the session's private lookup only for the exact stock
    // layout. All other inventories and item handoffs have separate tables.
    static constexpr U gearLinks=0x620364;
    static constexpr int gearCount=21;
    static bool placeQuestLinks(std::span<unsigned char> links){
        if(links.size()!=4*gearCount)return false;
        constexpr unsigned char stop=255;
        constexpr unsigned char above[]={16,18,19,14}; // pipes, guitar, ticket, notebook
        constexpr unsigned char below[]={0,0,1,1,2,2,3};
        constexpr unsigned char lastRow[]={15,16,17,18,19,5,14};
        constexpr unsigned char oldLeft[]={9,20,6,14};
        for(int i=0;i<4;i++){
            auto r=links.data()+4*i;
            if(r[0]!=(i==0?stop:i-1) || r[1]!=(i==3?stop:i+1) ||
               r[2]!=oldLeft[i] || r[3]!=stop || links[4*oldLeft[i]+3]!=i)return false;
        }
        for(auto slot:lastRow)if(links[4*slot+1]!=stop)return false;
        for(int i=0;i<4;i++){
            auto r=links.data()+4*i;
            r[0]=above[i];r[1]=stop;
            r[2]=i==0?stop:i-1;
            r[3]=i==3?stop:i+1;
            links[4*oldLeft[i]+3]=stop;
        }
        for(int i=0;i<7;i++)links[4*lastRow[i]+1]=below[i];
        return true;
    }
    enum Anchor { Left, Center, Right, Stretch, Legend, Equip, Local, Nameplate };
    static constexpr U marker=0xfffabc05;
    // Presentation width can change between capture and display. Resolve
    // positions in Device::render using the same span as touch hit testing.
    static void layout(const Draw& d,const Frame& f,Vertex* out,float span){
        float w=span*3;
        const bool compact=w<1180;
        const float scale=std::min(1.f,(w-558)/(compact?460:822));
        for(U i=d.first;i<d.first+d.count;++i){
            auto& in=f.vertices[i];
            float x=in.position[0],y=in.position[1];
            switch(in.joints[0]){
                case Local:{
                    float k=std::min(1.f,w/1200);
                    x=w*.5f+x*k;
                    y=360+(y-360)*k;
                    break;
                }
                case Nameplate:{
                    float k=std::clamp((w-444)/464,0.f,1.f);
                    x=w*.5f+x*k;
                    y=38+(y-38)*k;
                    break;
                }
                case Right:x+=w;break;
                case Center:x+=w*.5f;break;
                case Stretch:x*=w;break;
                case Legend:case Equip:{
                    bool equip=in.joints[0]==Equip;
                    if(compact){
                        // Two centered rows leave the labels legible at 4:3.
                        x=(544+w)*.5f+(x-(equip?647:230))*scale;
                        y=(equip?703:670)+(y-686)*scale;
                    }else{
                        x=w-9+(x-822)*scale;
                        y=686+(y-686)*scale;
                    }
                    break;
                }
            }
            out[i].position[0]=200+(x-w*.5f)/3;
            out[i].position[1]=y/3;
        }
    }
    struct Brush {
        Frame& f;
        Draw draw;
        // The menu sampler has bottom-up V and a linear footprint.
        void sprite(Anchor anchor,float x,float y,float w,float h,
                    float u,float v,float sw,float sh,float alpha=1){
            for(int corner:{0,1,2,2,1,3}){
                Vertex a{};
                bool right=corner&1,bottom=corner&2;
                a.position[0]=x+(right?w:0);
                a.position[1]=y+(bottom?h:0);
                a.joints[0]=anchor;
                a.uv[0]=(u+(right?sw:0))/unitsW;
                a.uv[1]=1-(v+(bottom?sh:0))/unitsH;
                a.color[0]=a.color[1]=a.color[2]=1;a.color[3]=alpha;
                f.vertices.push_back(a);
            }
            draw.count+=6;
        }
        void clock(int day,int minutes,float y){
            minutes=std::clamp(minutes,0,1439);
            // Same centers as mapBars, in 720p layout units. RocknRoll One
            // has tabular figures (0.69 em) and a 0.40 em colon at size 21.
            sprite(Right,-177-40,y+18,80,40,468+80*(std::clamp(day,1,3)-1),86,80,40);
            sprite(Right,-107-20,y+18,40,40,minutes>=360 && minutes<1080?708:748,86,40,40);
            const int hr=(minutes/60+11)%12+1;
            constexpr float figure=21*.69f,colon=21*.40f;
            float x=-48-((hr>=10?4:3)*figure+colon)/2;
            auto digit=[&](int n){
                float advance=n==10?colon:figure;
                sprite(Right,x+advance*.5f-10,y+18,20,40,788+20*n,86,20,40);
                x+=advance;
            };
            if(hr>=10)digit(1);
            digit(hr%10);digit(10);digit(minutes%60/10);digit(minutes%10);
        }
    };
    // The spinning Deku preview uses a separate translucent mesh for both
    // eyes. Its unlit material multiplies texture alpha by zero. Restore
    // just that factor in the submitted copy, retaining the original UVs,
    // cutout, pose and depth test. Never change the shared gameplay model.
    static void dekuEyes(Frame& f){
        for(auto& d:f.draws){
            const auto& p=d.params;
            if(d.screen || !d.mesh || d.count!=30 || d.vertexCount!=12 ||
               p.width!=32 || p.height!=32 || (p.flags&(materialFlag|litFlag))!=materialFlag ||
               d.mode!=SceneModes+1 || (d.sampling&255)!=127)continue;
            U base=materialAt(p.flags);
            if(Wide(base)+materialWords>f.pixels.size())continue;
            auto* m=f.pixels.data()+base;
            constexpr U alpha=offsetof(MaterialData,diffuse)/4+3;
            if(m[0]==36 && m[2]==0x100 && m[layerStart]==p.texel && !m[alpha])
                m[alpha]=std::bit_cast<U>(1.f);
        }
    }
    // Empty Schedule uses a three-slice plate and one or more localized
    // text runs spanning the two columns. Keep those runs together, even
    // when the HD font uploader subsequently replaces their textures.
    static void emptySchedule(Frame& f,const Draw& plate){
        float cx=0,cy=0;
        bool message=false;
        for(size_t i=0;i<f.draws.size();++i){
            auto& d=f.draws[i];
            if(d.marker!=Frame::menuBatch || d.screen || d.mesh || (d.params.flags&1) ||
               !d.count || Wide(d.first)+d.count>f.vertices.size())continue;
            auto* v=f.vertices.data()+d.first;
            if(!message){
                if(d.params.width!=512 || d.params.height!=256 || d.count!=18 ||
                   std::abs(v[0].uv[0]*512-432)>.1f || std::abs(v[17].uv[0]*512-472)>.1f ||
                   std::abs(v[0].uv[1]*256-184)>.1f || std::abs(v[17].uv[1]*256-64)>.1f)continue;
                cx=(v[0].position[0]+v[17].position[0])*.5f;
                cy=(v[0].position[1]+v[17].position[1])*.5f;
                Brush box{f,plate};
                box.draw.first=U(f.vertices.size());box.draw.count=0;
                box.sprite(Center,-276,326.1f,552,76.8f,0,79,460,64,v[0].color[3]);
                d=box.draw;
                message=true;
                continue;
            }
            if(d.params.width!=256 || d.count%6)break;
            // The last text batch also contains Back in some locales.
            U end=0;
            while(end<d.count && std::abs(v[end].position[1]-cy)<=22)end+=6;
            if(!end)break;
            const Draw batch=d;
            d.count=end;
            d.marker=marker;
            for(U j=0;j<d.count;++j){
                v[j].joints[0]=Center;
                v[j].position[0]=(v[j].position[0]-cx)*3;
                v[j].position[1]=364.5f+(v[j].position[1]-cy)*3;
            }
            if(end<batch.count){
                Draw rest=batch;
                rest.first+=end;rest.count-=end;
                f.draws.insert(f.draws.begin()+i+1,rest);
                break;
            }
        }
    }
    static bool notebook(Frame& f,const std::shared_ptr<const Atlas>& sheet,int day,int minutes){
        auto bg=std::find_if(f.draws.begin(),f.draws.end(),[&](const Draw& d){
            return d.marker==Frame::menuBatch && !d.screen && !d.mesh && d.params.flags==2 &&
                   d.params.width==16 && d.params.height==256 && d.count==6 &&
                   Wide(d.first)+6<=f.vertices.size() &&
                   std::abs(f.vertices[d.first+2].position[1]-f.vertices[d.first].position[1])>=239;
        });
        U texel;
        if(bg==f.draws.end() || f.vertices.size()+f.sharedVertices+128>1048576 ||
           !f.attach(sheet,width,height,texel))return false;
        Brush art{f,*bg};
        auto& d=art.draw;
        d.marker=marker;d.first=U(f.vertices.size());d.count=0;
        d.params.texel=texel;d.params.width=width;d.params.height=height;
        art.sprite(Stretch,0,78,1,574,1,227,1022,372);
        art.sprite(Stretch,0,652,1,68,376,148,2,68);
        art.sprite(Left,0,652,365,68,f.dekPage==Frame::Schedule?400:0,148,365,68);
        *bg=d;
        if(f.dekPage==Frame::Schedule)emptySchedule(f,d);
        d.first=U(f.vertices.size());d.count=0;
        art.sprite(Stretch,0,0,1,78,713,0,2,78);
        art.sprite(Left,0,0,370,78,0,0,370,78);
        art.sprite(Center,-99,0,198,78,401,0,298,78);
        art.clock(day,minutes,0);
        f.draws.push_back(d);
        return true;
    }
    // The upper pass contains the region preview. The floor and its pins
    // are separate, transient strips from the lower pass. Reuse their UVs,
    // visibility and pan/zoom coordinates before Presentation clears them.
    static constexpr U floorLayer=0xfffabc06;
    // MenuMapDungeon uses individual sprite cells for 0..15 and /15.
    // Retain the live count, floor selection, opacity and scroll position.
    static int dungeonLabel(const Vertex& v,float x,float w,float h){
        if(w<=0 || h<=0 || v.color[3]<=0)return -1;
        int u=int(std::lround(v.uv[0]*256)),t=int(std::lround((1-v.uv[1])*256));
        if(x>=310 && w<=32 && h<=18 && t>=0 && t<=80 && t%16==0){
            if(u==175)return 17+t/16;
            if(u==136)return 23+t/16;
        }
        if(x<40 || x>75 || w>22 || h>14)return -1;
        if(u==113 && t>=76 && t<=184 && (t-76)%12==0)return (t-76)/12;
        // The double digits and /15 include different amounts of
        // padding. Keep the tolerance within their own atlas cells.
        if(std::abs(u-108)<=2 && std::abs(t-196)<=1)return 10;
        if(std::abs(u-132)<=2 && t>=103 && t<=153){
            int row=(t-103)/12;
            if(std::abs(t-104-12*row)<=1)return 11+row;
        }
        if(std::abs(u-124)<=2 && std::abs(t-188)<=2)return 16;
        return -1;
    }
    static Draw floorDraw(Draw d){
        d.screen=0;
        d.marker=floorLayer;
        d.sampling|=linearFilter;
        // Same 432-unit projection as the menu after MmOverlay::compose.
        // Centre the source map window (160,103) inside the inset grid.
        d.params.projection[1][0]=-2.f/432;
        d.params.model[0][3]=40;
        d.params.model[1][3]=18.5f;
        return d;
    }
    bool dungeon(Frame& f,const std::shared_ptr<const Atlas>& sheet,int day,int minutes){
        auto ui=[&](const Draw& d){
            return d.marker==Frame::menuBatch && !d.screen && !d.mesh &&
                   d.params.flags==2 && d.count && !(d.count%6) && Wide(d.first)+d.count<=f.vertices.size();
        };
        // A solid clear precedes the 3D region. Start the overlay at
        // the first textured menu batch above the room geometry.
        auto first=std::find_if(f.draws.begin(),f.draws.end(),[&](const Draw& d){
            return ui(d) && d.params.width && d.params.height;
        });
        if(first==f.draws.end() || f.vertices.size()+f.sharedVertices+512>1048576)return false;
        U texel;
        if(!f.attach(sheet,width,height,texel))return false;
        Brush art{f,*first};
        auto& d=art.draw;
        d.marker=marker;d.first=U(f.vertices.size());d.count=0;
        d.params.texel=texel;d.params.width=width;d.params.height=height;
        Title title;
        struct Label {int cell;float x,y,alpha;};
        std::array<Label,24> labels{};
        unsigned labelCount=0;
        for(auto& batch:f.draws){
            if(!ui(batch))continue;
            for(U j=batch.first;j<batch.first+batch.count;j+=6){
                auto* v=f.vertices.data()+j;
                float l=1e6f,t=l,r=-l,b=-l;
                for(int i=0;i<6;++i){
                    auto p=v[i].position;
                    l=std::min(l,p[0]);r=std::max(r,p[0]);t=std::min(t,p[1]);b=std::max(b,p[1]);
                }
                const float w=r-l,h=b-t;
                if(batch.params.width==256 && batch.params.height==256 && labelCount<labels.size()){
                    int cell=dungeonLabel(*v,l,w,h);
                    if(cell>=0){
                        labels[labelCount++]={cell,((l+r)*.5f-200)*3,(t+b)*1.5f,v->color[3]};
                        for(int i=0;i<6;i++)v[i].color[3]=0;
                        continue;
                    }
                }
                if(f.hudInput.hasFloor && batch.params.width==256 && batch.params.height==256 &&
                   t>=8 && b<=31 && l>=12 && r<=388)title.read(v);
                const bool heading=b<=36 || (w>=399 && b<=40);
                const bool mat=h>=239 && w>=63;
                const bool banner=(t==32 && l==0 && w==160 && h==32) ||
                                  (t==38 && l==32 && w==96 && h==20);
                const bool gearPlate=batch.params.width==256 && l>=39 && r<=77 && w>35;
                if(heading || mat || banner || gearPlate || (t>=217 && h<=23))
                    for(int i=0;i<6;++i)v[i].color[3]=0;
            }
        }
        art.sprite(Stretch,0,78,1,574,1,0,1,574,.54f);
        art.sprite(Local,-354,78,708,574,0,0,462,574,f.hudInput.hasFloor?1.f:.18f);
        for(float x:{-492.f,360.f})art.sprite(Local,x,166,132,428,470,242,126,302);
        // Map, compass, boss key, keys and fairy count use two scales.
        // Follow the centres of MenuMapDungeon's five icon rows.
        for(float y:{235.f,317.f,395.f})
            art.sprite(Local,-482,y-39,106,78,620,246,96,56);
        for(float y:{468.f,537.f})
            art.sprite(Local,-482,y-33,106,66,620,246,96,56);
        auto at=f.draws.insert(first,d);
        const auto& in=f.hudInput;
        if(in.hasFloor){
            at=f.draws.insert(at+1,floorDraw(in.radar[0]));
            if(in.hasRadar)f.draws.insert(at+1,floorDraw(in.radar[1]));
        }
        d.first=U(f.vertices.size());d.count=0;
        for(unsigned i=0;i<labelCount;++i){
            auto [n,x,y,alpha]=labels[i];
            // The selected plaque is placed over a second, dim floor
            // number. Do not redraw that underlying label over the plaque.
            if(n>=17 && n<23 && std::any_of(labels.begin(),labels.begin()+labelCount,
                [&](const Label& other){return other.cell==n+6 && std::abs(other.y-y)<18;}))continue;
            if(n<=16)art.sprite(Local,x-24,y-20,48,40,612+n%8*48,408+n/8*40,48,40,alpha);
            else art.sprite(Local,x-30,y-19,60,38,612+(n-17)%6*60,n<23?524:562,60,38,alpha);
        }
        art.sprite(Stretch,0,0,1,78,677,0,3,78);
        art.sprite(Left,0,0,204,78,468,0,204,78);
        if(paintTitle && title.length && title.name()!=lastTitle.name()){
            titleInk=paintTitle(title.name(),titleWidth,titleHeight);
            lastTitle=title;
        }
        U ink=0;
        bool named=title.length && titleInk && f.attach(titleInk,titleWidth,titleHeight,ink);
        if(named)art.sprite(Nameplate,-232,5,464,66,724,242,294,66);
        else art.sprite(Center,-156,0,312,78,702,0,312,78);
        art.clock(day,minutes,0);
        art.sprite(Stretch,0,652,1,68,469,148,2,68);
        art.sprite(Left,0,652,544,68,468,148,544,68);
        art.sprite(Right,-408,652,408,68,610,333,408,68);
        f.draws.push_back(d);
        if(named){
            d.first=U(f.vertices.size());d.count=0;
            d.params.texel=ink;d.params.width=titleWidth;d.params.height=titleHeight;
            d.sampling|=linearFilter;
            art.sprite(Nameplate,-titleWidth/4,38-titleHeight/4,titleWidth/2,titleHeight/2,0,0,unitsW,unitsH);
            f.draws.push_back(d);
        }
        return true;
    }
    bool apply(Frame& f,int day,int minutes){
        if(!supported(f.dekPage))return false;
        if(offering(f.dekPage))return offer(f);
        if(f.dekPage==Frame::Masks)dekuEyes(f);
        const auto& sheet=pages[sheetIndex(f.dekPage)];
        if(!sheet)return false;
        if(f.dekPage==Frame::Map)return dungeon(f,sheet,day,minutes);
        if(book(f.dekPage))return notebook(f,sheet,day,minutes);
        // A normal inventory carries the shadow of the sliding left rail.
        // Don't claim an unrelated popup or modify the frozen scene capture.
        auto slot=std::find_if(f.draws.begin(),f.draws.end(),[&](const Draw& d){
            if(d.marker!=Frame::menuBatch || d.screen || d.mesh || d.params.flags!=2 ||
               d.params.width!=256 || d.params.height!=128 || d.count<6 ||
               Wide(d.first)+d.count>f.vertices.size())return false;
            auto v=f.vertices.data()+d.first;
            return std::abs(v[2].position[1]-v[0].position[1])>=239;
        });
        if(slot==f.draws.end())return false;
        U texel;
        if(!f.attach(sheet,width,height,texel))return false;
        const auto* edge=f.vertices.data()+slot->first;
        float slide=3*(std::min(edge[0].position[0],edge[1].position[0])-233.8f);
        if(std::abs(slide)<.01f)slide=0;
        float top=0,bottom=0;
        std::array<bool,4> emptyQuest{};
        // Remove only the old furniture. Keep item art, active cursors,
        // equip flashes, ammo counters, previews and descriptions live.
        for(auto& d:f.draws){
            if(d.marker!=Frame::menuBatch || d.screen || d.mesh || (d.params.flags&1) ||
               d.count%6 || Wide(d.first)+d.count>f.vertices.size())continue;
            U kept=0;
            for(U j=d.first;j<d.first+d.count;j+=6){
                Vertex* v=f.vertices.data()+j;
                float l=1e6f,t=l,r=-l,b=-l;
                for(int k=0;k<6;++k){
                    auto p=v[k].position;
                    l=std::min(l,p[0]);r=std::max(r,p[0]);t=std::min(t,p[1]);b=std::max(b,p[1]);
                }
                auto w=d.params.width,h=d.params.height;
                if(r-l>=399 && r-l<401 && b<=33 && b-t>31 && w==512 && h==128)top=t*3;
                if(t>=215 && l>=-16 && r<=140 && w>=256)
                    bottom=std::max(bottom,3*(t-225.3f));
                bool backdrop=b-t>=239 && r<=252 && (w==512 || w==256);
                bool heading=h!=512 && b<=40.1f && (r-l>=398 || (b<=28.1f && (l>=260 || (l>=0 && r<=160))));
                bool bindings=r<=154 && b<=62 && ((w==256 && h==128) || (w==512 && h==256));
                bool grid=r<=154 && t>=80 && t<90 && b-t>=109 && (w==256 || w==512) && h==256;
                bool mapHint=l>=370 && t>=113 && b<=149;
                if(backdrop || heading || bindings || grid || mapHint || t>=220 ||
                   (t>=215 && l<154 && r<=154))continue;
                // Empty event icons sample one transparent texel. Only
                // emboss those sockets, so real artwork is never obscured.
                if(f.dekPage==Frame::Gear && w==512 && h==512 && t>=26 && b<=65){
                    float x=(l+r)*.5f-slide/3;
                    int i=int(std::round((x-17.51f)/27.73f));
                    if(i>=0 && i<4 && std::abs(x-(17.51f+27.73f*i))<1)
                        emptyQuest[i]=std::all_of(v+1,v+6,[&](const Vertex& a){
                            return a.uv[0]==v[0].uv[0] && a.uv[1]==v[0].uv[1];
                        });
                }
                if(d.first+kept!=j)std::copy_n(v,6,f.vertices.data()+d.first+kept);
                kept+=6;
            }
            d.count=kept;
        }
        Brush art{f,*slot};
        auto& d=art.draw;
        d.marker=marker;d.first=U(f.vertices.size());d.count=0;
        d.params.texel=texel;d.params.width=width;d.params.height=height;
        // The panel sits below the game's sprites. Chrome is the last layer.
        // The inventory slides in from the left while the quick slots
        // arrive with the header. Keep the first vertex as the rail origin.
        if(f.dekPage==Frame::Gear){
            art.sprite(Left,slide,78,462,574,0,0,462,574);
            for(int i=0;i<4;i++)if(emptyQuest[i])
                art.sprite(Left,slide+100.53f+83.19f*i-30,3*(43.72f+questShift)-30,
                           60,60,468+64*i,430,60,60);
        }else{
            art.sprite(Left,slide,193,462,459,0,115,462,459);
            art.sprite(Left,0,78+top,462,115,0,0,462,115);
        }
        *slot=d;
        d.first=U(f.vertices.size());d.count=0;
        art.sprite(Stretch,0,top,1,78,677,0,3,78);
        art.sprite(Left,0,top,204,78,468,0,204,78);
        art.sprite(Center,-156,top,312,78,702,0,312,78);
        art.clock(day,minutes,top);
        if(f.dekPage!=Frame::Gear)for(int i=0;i<4;++i)
            art.sprite(Left,10+113.19f*i,83+top,38,34,468+i*40,228,38,34);
        art.sprite(Stretch,0,652+bottom,1,68,469,148,2,68);
        art.sprite(Left,0,652+bottom,544,68,468,148,544,68);
        art.sprite(Legend,0,652+bottom,460,68,468,278,460,68);
        art.sprite(Equip,472,652+bottom,350,68,468,350,350,68,f.dekPage==Frame::Gear?.43f:1.f);
        f.draws.push_back(d);
        return true;
    }
};
}
