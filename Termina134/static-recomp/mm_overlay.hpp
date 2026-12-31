// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include <array>
#include "port/frame.hpp"
#include "port/render/radar_paper.hpp"
#include "port/render/item_rings.hpp"
#include "oot3d/recomp_hud_metrics.h"

namespace saria::port {
// AOT HUD collector and top-view compositor. Only the compiled lower
// pass can supply HUD sprites. DekUI owns menu layout on the upper pass.
// A draw that looks like a menu is never authorization to show a screen.
struct MmOverlay {
    enum Slot { A, B, X, Y };
    struct Anchor { float x,y,size; };
    // Positions in the authored 400 x 240 upper display. A frontend can
    // replace these with its actual editable button centers.
    struct Layout {
        Anchor face[4]={{367.8f,141.12f,17.688f},{352,156.9f,17.688f},
                        {352,125.34f,17.688f},{336.2f,141.12f,17.688f}};
        Anchor padRight{49,176,16};
        bool twoHeartRows=false;
        Anchor shoulder[2]={{38,125,16},{362,125,16}};
        float mapSize=.435f,mapOpacity=.86f;
        bool touch=false,padVisible=true,touchControls=false,compact=false,atlas=false,actions=false,vanilla=false;
        void setMap(int size,int opacity){
            mapSize=.435f*(std::clamp(size,60,130)/100.f);
            mapOpacity=std::clamp(opacity,0,100)/100.f;
        }
        bool valid()const{
            if(!(mapSize>=.2f && mapSize<=.6f && mapOpacity>=0 && mapOpacity<=1))return false;
            if(!(padRight.x>=-768 && padRight.x<=1168 && padRight.y>=-768 && padRight.y<=1008 &&
                 padRight.size>=4 && padRight.size<=152))return false;
            for(auto p:{face[0],face[1],face[2],face[3],shoulder[0],shoulder[1]})if(!(p.x>=-768 && p.x<=1168 && p.y>=-768 && p.y<=1008 &&
                                  p.size>=4 && p.size<=152))return false;
            return true;
        }
    };
    struct Stats {unsigned map{},status{},items{},prompts{};bool panel{},gameplay{};unsigned shoulderMask{},compactHud{};};
    struct Box {float x,y,w,h;};
    static bool flat(const Draw& d){
        return !(d.params.flags&1) && !d.params.projection[3][2] &&
               d.params.projection[3][3]==1 && d.params.model[0][0]==1 &&
               d.params.model[1][1]==1 && d.params.model[0][3]==0 && d.params.model[1][3]==0;
    }
    static bool batch(const Draw& d){
        return d.params.flags==2 && d.count && !(d.count%6) && flat(d);
    }
    static Box bounds(const Vertex *v){
        float l=v->position[0],t=v->position[1],r=l,b=t;
        for(unsigned i=1;i<6;++i){
            l=std::min(l,v[i].position[0]);r=std::max(r,v[i].position[0]);
            t=std::min(t,v[i].position[1]);b=std::max(b,v[i].position[1]);
        }
        return {(l+r)*.5f,(t+b)*.5f,r-l,b-t};
    }
    // Positive Y is down on both screens. Keep the portrait projection's
    // vertical row, and change the horizontal extent from 320 to 400.
    static Draw place(Draw d,float scale,float x,float y){
        d.screen=0;
        d.params.projection[1][0]=-.005f;
        d.params.model[0][0]=d.params.model[1][1]=scale;
        d.params.model[0][3]=x;d.params.model[1][3]=y;
        return d;
    }
    // The radar submits four corners per marker joined by degenerate
    // triangles. Keep each center and its rotation, but give small pins
    // and the player arrow a minimum footprint on the smaller map.
    static void markers(Vertex* v,U count,float scale){
        if(count%6)return;
        for(U j=0;j<count;j+=6){
            Vertex* q=v+j;
            const float x=(q[0].position[0]+q[3].position[0])*.5f;
            const float y=(q[0].position[1]+q[3].position[1])*.5f;
            float size=std::abs(q[2].uv[0]-q[0].uv[0])*128;
            if(!(std::abs(size-12)<.01f || std::abs(size-8)<.01f))continue;
            const float grow=std::clamp((size>10?.76f:.58f)/scale,1.f,2.5f);
            for(U k=0;k<4;++k){
                q[k].position[0]=x+(q[k].position[0]-x)*grow;
                q[k].position[1]=y+(q[k].position[1]-y)*grow;
            }
            if(j)q[-1]=q[0];
            q[4]=q[3];
        }
    }
    // Remap clip coordinates without touching the game's model matrices.
    // This works for the 3D preview, the map and the perspective cursor.
    static void viewport(Draw& d,float width,float scale,float x,float y){
        auto& p=d.params.projection;
        for(int j=0;j<4;++j){
            p[1][j]=p[1][j]*(width*scale/400)+(1-(2*x+width*scale)/400)*p[3][j];
            p[0][j]=p[0][j]*scale+(1-(2*y+240*scale)/240)*p[3][j];
        }
    }
    // Finish the SDK view before it enters the output frame. Copy only
    // recognized HUD fragments. Geometry and texture offsets remain valid
    // until this submission ends, including deferred texture uploads.
    static void collect(Frame& f,size_t first){
        auto& in=f.hudInput;
        // A later lower-screen effects pass may be empty. Frame::clear
        // resets the collector once per submission, never between passes.
        auto readable=[&](const Draw& d){
            return d.screen==1 && d.count && !(d.params.flags&1) &&
                   Wide(d.first)+d.count<=f.vertices.size() && flat(d);
        };
        for(size_t i=first;i<f.draws.size();++i){
            const auto& d=f.draws[i];
            if(!readable(d))continue;
            const auto w=d.params.width,h=d.params.height;
            if(uiOffset(d.params.flags) && w==512 && (h==512 || h==1024) &&
               d.count<=1024){
                // A floor other than the player's can have no marker batch.
                // Preserve the room strip even when it is the last draw.
                if(!in.hasRadar && (!in.hasFloor || h==1024)){in.radar[0]=d;in.hasFloor=true;}
                if(i+1==f.draws.size())continue;
                const auto& next=f.draws[i+1];
                if(readable(next) && next.count<=1024 && uiOffset(next.params.flags) &&
                   next.params.width==128 && next.params.height==64){
                    in.radar[0]=d;in.radar[1]=next;in.hasRadar=true;
                }
            }
            if(!batch(d))continue;
            if(w==256 && h==128){
                for(U j=0;j<d.count;j+=6){
                    const auto b=bounds(&f.vertices[d.first+j]);
                    if(b.x==160 && b.y==19 && b.w==192 && b.h==38)in.sidebar=true;
                }
            }else if((w==512 && (h==256 || h==512)) || (w==128 && h==128)){
                // No background or complete sheet, even when batched with icons.
                const auto start=in.sprites.size();
                for(U j=0;j<d.count && in.sprites.size()<128;j+=6){
                    const auto b=bounds(&f.vertices[d.first+j]);
                    if(!(b.w>0 && b.w<=162 && b.h>0 && b.h<=42))continue;
                    if(in.sprites.size()>start && in.sprites.back().first+in.sprites.back().count==d.first+j){
                        in.sprites.back().count+=6;continue;
                    }
                    auto& icon=in.sprites.emplace_back(d);
                    icon.first+=j;icon.count=6;
                }
            }
        }

    }
    // Recorded inputs and native tests can contain mixed streams. Consume
    // them at the same boundary as a live HUD pass, before composition.
    static void importViews(Frame& f){
        f.hudInput.clear();
        collect(f,0);
        std::erase_if(f.draws,[](const Draw& d){return d.screen!=0;});
    }
    static Stats compose(Frame& f,const Layout& layout){
        Stats out{};
        if(f.menu || f.title || !layout.valid())return out;
        const size_t n=f.draws.size();
        // Validate UI spans even for a partially authored page. Meshes
        // index separate vertex storage.
        for(const auto& d:f.draws)
            if(!(d.params.flags&1) && Wide(d.first)+d.count>f.vertices.size())return out;
        if(f.dekPage){
            f.pausePage=f.dekPage;f.panelFrom=0;
            // Retain the top camera and use ordinary gameplay controls for
            // instrument notes. The routed prompt already supplies the help.
            if(f.pausePage==Frame::Instrument){
                f.pausePage=Frame::None;
                return out;
            }
            const bool grid=f.pausePage==Frame::Items || f.pausePage==Frame::Masks;
            f.pauseTabs=grid || f.pausePage==Frame::Gear;
            bool model=false,banner=false;
            for(auto& d:f.draws){
                // Opening the Notebook immediately on arrival can leave the
                // gameplay location banner on top of the event list.
                if((f.pauseTabs || f.pausePage==Frame::Notebook || f.pausePage==Frame::Schedule) && batch(d)){
                    const auto b=bounds(&f.vertices[d.first]);
                    // Gear shares the same low-resolution photo as Items and
                    // Masks. Only tag the photo, never other UI atlas draws.
                    if(f.pauseTabs && d.count==6 && d.params.width==512 && d.params.height==256 &&
                       std::abs(b.w-400)<.5f && std::abs(b.h-240)<.5f)
                        d.marker=Frame::pauseCapture;
                    if(!d.params.width){
                        // A separate untextured plate ends the title batch.
                        banner=b.w==400 && b.h==24;
                        if(banner){d.count=0;continue;}
                    }
                    if(banner && d.params.width==256 && d.params.height==256){d.count=0;continue;}
                    banner=false;
                }
                if(f.pausePage==Frame::Gear && !d.params.width && !d.params.projection[3][2] && !(d.params.flags&1))
                    model=true;
                if((grid || model) && (d.params.flags&1))viewport(d,400,.87f,110,11);
                // The routed reset screen retains the scene's letterbox bars.
                // Those quads must span the canvas, including its new margins.
                if(f.dekPage==Frame::Modal && !(d.params.flags&1) && !d.params.width &&
                   !d.params.height && d.count==4 && !d.params.projection[3][2]){
                    const auto& m=d.params.model;
                    const float height=std::abs(m[1][1]);
                    if(m[0][0]==400 && m[0][3]==200 && height<=120 &&
                       (2*m[1][3]==height || 2*(240-m[1][3])==height))continue;
                }
                // Include all 16 units either side of DekUI's nominal viewport.
                for(float& value:d.params.projection[1])value*=400.f/432;
            }
            std::erase_if(f.draws,[](const Draw& d){return !d.count;});
            out.panel=true;
            return out;
        }
        const auto& in=f.hudInput;
        if(n+128>65536)return {};
        // On unpause the upper Hud batch can precede the sidebar and
        // radar by a frame. Apply the current anchors immediately. The
        // lower pass may also outlive the upper action prompt during a swing.
        const bool upperOnly=!in.sidebar && !in.hasRadar;
        bool hud=false;
        float hudOpacity=0;
        for(const auto& d:f.draws){
            if(d.screen || !batch(d) || d.params.width!=512 || d.params.height!=256)continue;
            if(upperOnly && d.marker!=Frame::menuBatch)continue;
            for(U j=0;j<d.count;j+=6){
                const auto* v=&f.vertices[d.first+j];
                if(v->uv[1]!=1)continue;
                auto b=bounds(v);
                const float x=v->uv[0]*512;
                if((b.x>=320 && (x==8 || x==48)) || (b.y>200 && x==336)){hud=true;hudOpacity=std::max(hudOpacity,v->color[3]);}
            }
        }
        bool wallet=false;
        for(const auto& d:in.sprites){
            if(d.params.width!=512 || d.params.height!=256)continue;
            for(U j=0;j<d.count;j+=6){
                const auto* v=&f.vertices[d.first+j];
                auto b=bounds(v);
                bool icon=b.x==11 && b.y==80 && b.w==18;
                wallet|=icon;
                if(icon || (b.y<38 && b.x>=78 && b.x<=242 && b.w<=162 && b.h<=20)){
                    if(!upperOnly && v->color[3]>0)hud=true;
                    hudOpacity=std::max(hudOpacity,v->color[3]);
                }
            }
        }
        if(!hud)return {};
        out.gameplay=f.gameplay=true;
        // Replace only the ordinary clock, identified by its frame sprite.
        // Keep special timers and the final countdown on the native path.
        if(layout.compact){
            auto clock=[&](const Draw& d){
                if(d.screen || !batch(d) || d.marker!=Frame::menuBatch ||
                   d.params.width!=512 || d.params.height!=256 ||
                   Wide(d.first)+d.count>f.vertices.size())return false;
                auto pos=f.vertices[d.first].position;
                return pos[1]>=200 && pos[0]>=80 && pos[0]<=320;
            };
            for(const auto& d:f.draws)if(clock(d)){
                auto uv=f.vertices[d.first].uv;
                if(uv[0]*512==336 && uv[1]==1){out.compactHud|=8;break;}
            }
            if(out.compactHud & 8){
                for(const auto& d:f.draws)if(clock(d))
                    for(U i=0;i<d.count;++i){
                        auto& v=f.vertices[d.first+i];
                        if(v.position[1]>=190)v.color[3]=0;
                    }
            }
        }
        // Acquiring a map is optional. A missing radar must not suppress
        // hearts, currency, shortcuts or the independently authored clock.
        // The lower screen can submit the floor without any arrows. Only
        // accept an unpaired strip on the gameplay sidebar, never on menus.
        const bool floorOnly=in.sidebar && in.hasFloor && !(in.radar[0].params.flags&2);
        const U pins=in.hasRadar?in.radar[1].count:0;
        if((in.hasRadar || floorOnly) && layout.mapOpacity>0 &&
           f.vertices.size()+f.sharedVertices+in.radar[0].count+pins<=1048576)
        for(size_t i=0;i<(in.hasRadar?2u:1u);++i){
            const float s=layout.mapSize;
            auto d=place(in.radar[i],s,392-256*s,(layout.touchControls || layout.touch)?8-32*s:232-208*s);
            if(i!=0 || layout.mapOpacity<1){
                const U original=d.first;
                d.first=U(f.vertices.size());
                f.vertices.resize(d.first+d.count);
                for(U j=0;j<d.count;++j){
                    auto& v=f.vertices[d.first+j];
                    v=f.vertices[original+j];
                    if(i==0)v.color[3]*=layout.mapOpacity;
                }
            }
            if(i!=0)markers(&f.vertices[d.first],d.count,s);
            d.marker=(layout.touchControls || layout.touch)?Frame::hudTR:Frame::hudBR;
            d.sampling|=linearFilter;
            if(!i && f.vertices.size()+f.sharedVertices+6+pins<=1048576){
                // The west approach extends 24 units past the central square.
                const float side=176*s,width=200*s;
                const float top=(layout.touchControls || layout.touch)?8.f:232-side;
                float opacity=0;
                for(U j=0;j<d.count;++j)opacity=std::max(opacity,f.vertices[d.first+j].color[3]);
                Draw paper;
                if(RadarPaper::make(f,paper,d.marker,392-width,top,width,side,opacity))
                    f.draws.push_back(paper);
            }
            // Reuse the chart's alpha silhouette, never its pins. All three
            // shadow samples share one vertex range and follow the same anchor.
            if(i==0 && layout.compact &&
               f.vertices.size()+f.sharedVertices+d.count+pins<=1048576){
                auto shadow=d;
                shadow.uiState=9; // Blend only, never occlude the map with its own shadow.
                shadow.first=U(f.vertices.size());
                f.vertices.resize(shadow.first+d.count);
                for(U j=0;j<d.count;++j){
                    auto& v=f.vertices[shadow.first+j];
                    v=f.vertices[d.first+j];
                    v.color[0]=v.color[1]=v.color[2]=0;
                    v.color[3]*=.21f;
                }
                for(int tap=-1;tap<=1;++tap){
                    shadow.params.model[0][3]=d.params.model[0][3]+tap*.55f;
                    shadow.params.model[1][3]=d.params.model[1][3]+(tap?1.45f:.8f);
                    f.draws.push_back(shadow);
                }
            }
            f.draws.push_back(d);
            if(layout.compact)out.compactHud|=4;
            ++out.map;
        }
        const bool physical=!layout.touch&&!layout.touchControls;
        // Controller shortcuts share OOT3D's upper-left anchor. Touch
        // controls continue to follow the editable Android pad.
        const Anchor padRight=physical?Anchor{44,layout.twoHeartRows?61.f:52.f,15}:layout.padRight;
        const U padMarker=layout.touch?Frame::faceOverlay:Frame::hudTL;
        float actionAlpha[2]{};
        size_t actionLayer=n;
        for(size_t i=0;i<n;++i){
            Draw d=f.draws[i];
            if(!batch(d))continue;
            const U width=d.params.width,height=d.params.height;
            if(!d.screen && f.tatl && f.tatlWidth>0){
                for(U j=0;j<d.count;j+=6){
                    auto* v=&f.vertices[d.first+j];
                    const auto b=bounds(v);
                    if(std::abs(b.x-f.tatlX)>.5f || std::abs(b.y-f.tatlY)>.5f ||
                       std::abs(b.w-f.tatlWidth)>.5f || std::abs(b.h-f.tatlHeight)>.5f)continue;
                    // Isolate the icon, even if it shares a draw with the clock.
                    if(f.vertices.size()+f.sharedVertices+6>1048576 || f.draws.size()>=n+127)break;
                    auto p=padRight;
                    // Keep the instrument visible while the ZR + Right hint is active.
                    p.y+=p.size;
                    const float s=p.size/std::max(b.w,b.h);
                    Draw icon=d;icon.first=U(f.vertices.size());icon.count=6;
                    icon.marker=padMarker;
                    std::array<Vertex,6> moved;
                    for(U k=0;k<6;k++){
                        moved[k]=v[k];
                        auto pos=moved[k].position;
                        pos[0]=p.x+(pos[0]-b.x)*s;pos[1]=p.y+(pos[1]-b.y)*s;
                        v[k].position[0]=v[k].position[1]=0;
                    }
                    f.vertices.insert(f.vertices.end(),moved.begin(),moved.end());
                    f.draws.push_back(icon);++out.prompts;
                }
            }
            if(!d.screen && width==512 && height==256){
                // Match the authored A/B backgrounds independently. The
                // game omits the verb entirely while Link is standing.
                for(U j=0;j<d.count;j+=6){
                    Vertex* v=&f.vertices[d.first+j];
                    Box base=bounds(v);
                    int id=std::abs(v->uv[0]*512-8)<.01f?A:std::abs(v->uv[0]*512-48)<.01f?B:-1;
                    if(id<0 || base.x<320 || std::abs(v->uv[1]*256-256)>.01f ||
                       !(base.w>=20 && base.w<=56 && base.h>=20 && base.h<=56))continue;
                    // An empty B slot often directly precedes the A plate
                    // in the very same batch. Hide both plates independently.
                    Box label=j+6==d.count?Box{}:bounds(v+6);
                    const bool alone=std::abs(label.x-base.x)>3 || std::abs(label.y-base.y)>7 ||
                        !(label.w>0 && label.h>0 && label.w<=80 && label.h<=26);
                    if(physical){
                        f.draws[i].marker=Frame::hudTR;
                        const float x=id==A?ItemRings::actionX:ItemRings::swordX;
                        if(layout.actions){
                            actionLayer=std::min(actionLayer,i);
                            actionAlpha[id]=std::max(actionAlpha[id],v->color[3]);
                        }
                        // Collapse the plate before the HD verb pass. Keep
                        // the live label centred inside the optional ring.
                        for(U k=0;k<6;++k){
                            v[k].position[0]=v[k].position[1]=0;
                            if(alone)continue;
                            auto pos=v[k+6].position;
                            const float scale=std::min(.65f,26.f/label.w);
                            pos[0]=layout.actions?x+(pos[0]-label.x)*scale:0;
                            pos[1]=layout.actions?ItemRings::actionY+(pos[1]-label.y)*scale:0;
                        }
                        if(!alone)j+=6;
                        continue;
                    }
                    if(!layout.touch){
                        f.draws[i].marker=Frame::hudTR;
                        const float cx=374,cy=id==A?142:173;
                        for(U k=0;k<(alone?6u:12u);++k){
                            auto pos=v[k].position;
                            pos[0]=cx+(pos[0]-base.x)*.65f;
                            pos[1]=cy+(pos[1]-base.y)*.65f;
                        }
                        if(!alone)j+=6;
                        continue;
                    }
                    f.draws[i].marker=Frame::faceOverlay;
                    const auto p=layout.face[id];
                    const float s=p.size/44.f;
                    for(U k=0;k<6;++k){
                        v[k].position[0]=v[k].position[1]=0;
                        if(alone)continue;
                        auto pos=v[k+6].position;
                        pos[0]=(pos[0]-label.x)*s+p.x;
                        pos[1]=(pos[1]-label.y)*s+p.y;
                    }
                    if(alone)continue;
                    ++out.prompts;
                    j+=6;
                }
                continue;
            }
        }
        // One coordinate per physical slot for the ring, sprite and digits.
        // The touch overlay has its own independently configurable targets.
        namespace metric=OOT3D::RecompHUD;
        constexpr float k=metric::ItemScale,cx=metric::ItemX,cy=metric::ItemY+k;
        constexpr Anchor padSlots[]={{cx,cy+metric::ItemDY,18*k},{cx,cy-metric::ItemDY,21*k},
                                     {cx-metric::ItemDX,cy,21*k},{cx+metric::ItemDX,cy,18*k}};
        // Insert behind the live verbs, after walking all original draws.
        if(actionLayer<n && f.draws.size()<n+127){
            ItemRings::Batch actions;
            if(actions.begin(f,Frame::hudTR,layout.vanilla)){
                for(int id:{A,B})if(actionAlpha[id]>0)
                    actions.add(f,id==A?ItemRings::actionA:ItemRings::actionB,
                        id==A?ItemRings::actionX:ItemRings::swordX,
                        ItemRings::actionY,ItemRings::actionSize,actionAlpha[id]);
                if(actions.d.count)f.draws.insert(f.draws.begin()+actionLayer,actions.d);
            }
        }
        if(physical&&hudOpacity>0&&f.draws.size()<n+127){
            ItemRings::Batch rings;
            if(rings.begin(f,Frame::hudTR,layout.vanilla)){
                for(unsigned i=0;i<4;++i){
                    const auto p=padSlots[i];
                    rings.add(f,i,p.x,p.y-k,metric::Ring,hudOpacity);
                }
                f.draws.push_back(rings.d);
            }
        }
        // Neither the cross nor the wallet depends on owning an instrument.
        if(physical && layout.padVisible && hudOpacity>0 && f.draws.size()<n+127){
            ItemRings::Batch cross;
            if(cross.begin(f,padMarker,layout.vanilla)){
                cross.add(f,ItemRings::pad,padRight.x-padRight.size,padRight.y,14,hudOpacity);
                f.draws.push_back(cross.d);
            }
        }
        if(layout.compact && hudOpacity>0 && f.draws.size()<n+127){
            ItemRings::Batch jewel;
            if(jewel.begin(f,Frame::hudBL,layout.vanilla)){
                jewel.add(f,ItemRings::gem,15.7f,224,13,hudOpacity);
                f.draws.push_back(jewel.d);
                if(wallet)++out.status;
            }else wallet=false;
        }else wallet=false;
        bool formIcons=false;
        for(const Draw& d:in.sprites){
            const size_t start=f.draws.size();
            const U width=d.params.width,height=d.params.height;
            for(U j=0;j<d.count;j+=6){
                Draw icon=d;icon.first+=j;icon.count=6;
                auto b=bounds(&f.vertices[icon.first]);
                // The item atlas has twelve 42px cells per row. Row index four starts
                // with Deku, Goron and Zora. Use the instrument quad's UV orientation.
                if(!formIcons && width==512 && height==512 && b.w==42 && b.h==42 &&
                   b.x==28 && b.y==212 && (layout.touch || !layout.touchControls) && layout.padVisible && f.ownedForms &&
                   f.vertices.size()+f.sharedVertices+18<=1048576 && f.draws.size()+3<n+127){
                    formIcons=true;
                    const auto p=padRight;
                    const float step=physical?p.size:p.size/(.36f*3),s=p.size/42;
                    const auto* source=&f.vertices[icon.first];
                    float u=1,v=0;
                    for(int k=0;k<6;++k){u=std::min(u,source[k].uv[0]);v=std::max(v,source[k].uv[1]);}
                    for(U slot=0;slot<3;++slot){
                        if(!(f.ownedForms&(1u<<slot)))continue;
                        auto mask=place(icon,s,p.x-step*(slot==2?2:1)-s*b.x,
                            p.y+(slot==0?step:slot==1?-step:0)-s*b.y);
                        mask.first=U(f.vertices.size());mask.marker=padMarker;
                        mask.sampling|=linearFilter;
                        for(int k=0;k<6;++k){
                            auto q=f.vertices[icon.first+k];
                            q.uv[0]+=slot*42.f/512-u;q.uv[1]+=344.f/512-v;
                            q.color[0]=q.color[1]=q.color[2]=1;
                            f.vertices.push_back(q);
                        }
                        f.draws.push_back(mask);
                    }
                }
                if(width==512 && height==256 && b.y<38 && b.x>=78 && b.x<=242 &&
                   b.w<=162 && b.h<=20){
                    if(layout.compact){out.compactHud|=1;continue;}
                    icon=place(icon,.6f,8-78*.6f,6);icon.marker=Frame::hudTL;++out.status;
                }else if((width==512 && height==256 && b.x==11 && b.y==80 && b.w==18) ||
                         (width==128 && height==128 && b.y==81 && b.x>=24 && b.x<=50)){
                    // Preserve the live numeric sheet for DekText.
                    if(wallet && width==512)continue;
                    icon=place(icon,.7f,8,168);icon.marker=Frame::hudBL;++out.status;
                }else if(width==512 && height==512 && b.w==42 && b.h==42 &&
                         b.x==28 && b.y==212 && (layout.touch || !layout.touchControls) && layout.padVisible){
                    // Reuse the form-specific icon and its native enabled tint,
                    // never the surrounding lower-screen button or its label.
                    const auto p=padRight;
                    const float s=p.size/42.f;
                    icon=place(icon,s,p.x-s*b.x,p.y-s*b.y);
                    icon.marker=padMarker;
                    ++out.items;
                }else if(width==512 && height==512 && b.w==42 && b.h==42 &&
                         ((b.x==295 && b.y==97) || (b.x==283 && b.y==146))){
                    const bool x=b.y==97;
                    const Anchor p=layout.touch?layout.face[x?X:Y]:physical?padSlots[x?1:2]:Anchor{x?379.f:352.f,layout.compact&&!layout.touchControls?65.f:107.f,23};
                    const float s=p.size/45.f;
                    icon=place(icon,s,p.x-s*b.x,p.y-s*b.y);
                    if(layout.touch)icon.marker=Frame::faceOverlay;
                    ++out.items;
                }else if(width==512 && height==512 && b.w==42 && b.h==42 &&
                         b.x==292 && (b.y==28 || b.y==212)){
                    const unsigned slot=b.y==28?0:1;
                    const auto p=layout.touch?layout.shoulder[slot]:physical?padSlots[slot?3:0]:Anchor{slot?383.f:316.f,layout.compact&&!layout.touchControls?10.f:79.f,16.8f};
                    const float s=p.size/42.f;
                    icon=place(icon,s,p.x-b.x*s,p.y-b.y*s);
                    if(layout.touch){
                        icon.marker=Frame::faceOverlay;
                        out.shoulderMask|=1u<<slot;
                        ++out.items;
                    }
                }else if(width==128 && height==128 && b.w<=16 && b.h<=24 &&
                         b.x>260 && b.x<320 && (b.y<=55 || b.y>=187)){
                    const unsigned slot=b.y<=55?0:1;
                    const auto p=layout.touch?layout.shoulder[slot]:physical?padSlots[slot?3:0]:Anchor{slot?383.f:316.f,layout.compact&&!layout.touchControls?10.f:79.f,16.8f};
                    const float s=p.size/42.f;
                    icon=place(icon,s,p.x-292*s,p.y-(slot?212:28)*s);
                    if(layout.touch)icon.marker=Frame::faceOverlay;
                }else if(width==128 && height==128 && b.w<=16 && b.h<=24 &&
                         b.x>240 && b.x<320 && b.y>45 && b.y<188){
                    const bool x=b.y<139;
                    const Anchor p=layout.touch?layout.face[x?X:Y]:physical?padSlots[x?1:2]:Anchor{x?379.f:352.f,layout.compact&&!layout.touchControls?65.f:107.f,23};
                    const float s=p.size/45.f;
                    icon=place(icon,s,p.x-s*(x?295:283),p.y-s*(x?97:146));
                    if(layout.touch)icon.marker=Frame::faceOverlay;
                }else continue;
                // Preserve each source batch's topology and texture. Adjacent
                // hearts and digits often share the same transform.
                if(icon.marker!=Frame::faceOverlay && icon.marker!=Frame::hudTL &&
                   icon.marker!=Frame::hudBL)icon.marker=Frame::hudTR;
                if(f.draws.size()>start){
                    auto& last=f.draws.back();
                    const auto& a=last.params.model;
                    const auto& b=icon.params.model;
                    if(last.marker==icon.marker && last.first+last.count==icon.first && a[0][0]==b[0][0] &&
                       a[0][3]==b[0][3] && a[1][3]==b[1][3]){
                        last.count+=icon.count;
                        continue;
                    }
                }
                if(f.draws.size()>=n+127)return out;
                icon.sampling|=linearFilter;
                f.draws.push_back(icon);
            }
        }
        return out;
    }
};
}
