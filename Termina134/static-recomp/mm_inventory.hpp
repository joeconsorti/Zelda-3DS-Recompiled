// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include "port/frame.hpp"
#include "mm_inventory_skin.hpp"
#include <array>
#include <optional>

namespace saria::port {
// Native compositor for the three inventory tabs. The title provides the
// current sprite materials, glyph runs, selection animation and model.
// Emit into the Vulkan staging slice, in original painter order, so no
// readback, image cache or second screen-sized attachment is required.
class InventoryView {
    struct Point {float x,y;};
    struct Rect {
        float l,t,r,b;
        float width()const{return r-l;}
        float height()const{return b-t;}
        Point center()const{return {(l+r)*.5f,(t+b)*.5f};}
    };
    struct Grid {
        float x,y,unit;
        int columns;
        float first,pitch;
        Point place(float u,float v)const{return {x+unit*u,y+unit*v};}
        // Address by cell, never by draw order. Empty cells have no item
        // draw and the selected item is drawn last at its animated size.
        std::optional<Point> slot(Point p)const{
            // Allow for sub-cell variation in the skin. Never snap a flying
            // equip icon to an unrelated cell along its travel path.
            auto inSlot=[&](Point q){
                return std::abs(q.x-p.x)<2 && std::abs(q.y-p.y)<2;
            };
            if(!columns){
                constexpr Point gear[]={
                    {33,29},{180,29},{230,29}, {99,36},{53,77},{145,77},{99,116},
                    {185,128},{225,128},{28,168},{62,168},{96,168},{130,168},
                    {172,168},{205,168},{238,168}
                };
                for(auto pos:gear){
                    auto q=place(pos.x,pos.y);
                    if(inSlot(q))return q;
                }
            }else{
                float col=std::round(((p.x-x)/unit-first)/pitch);
                float row=std::round(((p.y-y)/unit-28)/48);
                auto q=place(first+pitch*col,28+48*row);
                if(col>=0 && col<columns && row>=0 && row<4 && inSlot(q))return q;
            }
            return {};
        }
        Rect plate(bool second)const{
            const float lo=columns==6?2:4,hi=columns==5?252:columns==6?256:258;
            const float split=columns==5?128:130;
            const auto a=place(columns && second?split:lo,0);
            const auto b=place(columns && !second?split:hi,200);
            return {a.x,a.y,b.x,b.y};
        }
    };
    static Grid gridFor(Frame::Page p){
        switch(p){
            case Frame::Gear:return {-11.3f,84.6f,.55f,0,0,0};
            case Frame::Masks:return {-10.9f,84.4f,.57f*.97f,6,25,42};
            default:return {-12.7f,84.4f,.57f,5,32,48};
        }
    }

    // Uniformly scaled panels, except for the continuous header strip.
    struct Panel {
        Point pivot,origin;
        float scale=1;
        Point at(Point p)const{
            return {origin.x+(p.x-pivot.x)*scale,origin.y+(p.y-pivot.y)*scale};
        }
    };
    const Frame::Page page;
    const Grid grid;
    const float width,left,right;
    const Panel label,clock,legend,detail;
    size_t sceneryEnd=0;
    float slide=0;
    bool gearSkin=false;
    // Tab width includes both halves of an active plate. A tab can also
    // supply just its text or its inactive skin.
    Rect tab(int i,bool half,bool trailing,float motion)const{
        constexpr float start[]={-14.9f,23.9f,76.6f};
        bool active=U(page)==U(i+1);
        float y=motion+(i==0?(active?219.36f:223.7f):(active?220.82f:225.3f));
        float h=i==0?22.32f:active?18.8928f:19.9924f;
        float w=i==0?33.48f:half?26.24f:52.48f;
        float x=start[i]+(trailing?w:0);
        return {x,y,x+w,y+h};
    }

    // Identify the skin of a title sprite separately from its material.
    // Mixed batches can include text, backgrounds and multiple controls.
    Rect arrange(Rect r,const Draw::Constants& material)const{
        auto panel=[&](Panel region){
            auto a=region.at({r.l,r.t}),b=region.at({r.r,r.b});
            return Rect{a.x,a.y,b.x,b.y};
        };
        if(r.t>=0){
            if(r.b<=40.1f && r.width()>=398)
                return {200+(r.l-200)*width/400,r.t-5.81f,
                        200+(r.r-200)*width/400,r.b-5.81f};
            if(r.b<=28.1f && r.l>=260)return panel(clock);
            if(r.b<=28.1f && r.l>=0 && r.r<=160)return panel(label);
        }
        if(r.height()>=239)return panel({{233.8f,0},{left+154,0}});
        if(r.r>154){
            if(r.t>=220)return panel(legend);
            if(r.t>=113 && r.b<=149 && r.l>=370)return panel({{400,0},{right,0}});
            return panel(detail);
        }

        // The left rail is 154 units wide including its outer bleed.
        // Keep the binding row independent from the item grid.
        const float rail=left+16;
        auto dock=[&](Rect box){return Rect{rail+box.l,box.t,rail+box.r,box.b};};
        auto centered=[&](Point p){
            const float w=r.width()*.5f,h=r.height()*.5f;
            return dock({p.x-w,p.y-h,p.x+w,p.y+h});
        };
        const auto c=r.center();
        if(material.width==512 && material.height==512){
            if(c.y>78 && c.y<200){
                if(auto q=grid.slot({c.x-slide,c.y}))return centered({slide+q->x,q->y});
            }else if(c.y>=26 && c.y<70){
                for(int i=0;i<4;++i){
                    Point pos=page==Frame::Gear?Point{.4f+(29+47*i)*.59f,27.2f+28*.59f}:
                        Point{-14.3f+(32+68.6f*i)*.55f,26.2f+32*.55f};
                    // The bindings animate vertically, independently of the rail.
                    if(std::abs(pos.x-c.x)<.1f)return centered({pos.x,c.y});
                }
            }
        }
        if(std::abs(r.height()-200*grid.unit)<.5f && std::abs(r.t-grid.y)<2 &&
           std::abs(r.width()-grid.plate(false).width())<2){
            auto plate=grid.plate(c.x-slide>grid.place(128,0).x);
            plate.l+=slide;plate.r+=slide;
            return dock(plate);
        }
        if(r.t>=215 && r.l>=-16 && r.width()>=25 && r.width()<=53){
            int i=c.x<20?0:c.x<76?1:2;
            bool half=i>0 && r.width()<30;
            bool end=half && c.x>(i==1?50:103);
            auto base=tab(i,half,end,0);
            float motion=r.t-base.t;
            if(std::abs(base.l-r.l)<1 && std::abs(base.height()-r.height())<.1f)
                return dock(tab(i,half,end,motion));
        }
        // Keep moving icons, cursor slices, counters and transient effects
        // in panel space until the title finishes its animation.
        return {rail+r.l,r.t,rail+r.r,r.b};
    }
public:
    static bool handles(Frame::Page p){return p==Frame::Gear || p==Frame::Masks || p==Frame::Items;}
    // Gear draws the room and a dimmer before the first panel batch.
    // Its item preview comes after that boundary and must stay live.
    size_t firstPanelDraw()const{return sceneryEnd;}
    InventoryView(const Frame& f,float span):page(f.dekPage),grid(gridFor(page)),
        width(span),left(200-.5f*span),right(200+.5f*span),
        label{{6,4},{left+4,2.29f},.83f},clock{{400,14},{right,12.45f},.83f},
        legend{{398,233},{right-5,233},std::min(1.32f,(span-162)/164)},
        detail{{273,189},{276,189},std::min(1.f,(span-156)/230)}{
        if(!handles(page))return;
        // The decorative shadow tracks the slide even on empty inventories.
        // Use one offset for the entire panel so rows stay registered.
        bool started=false;
        for(auto& d:f.draws){
            if(d.marker==InventorySkin::marker){
                gearSkin=page==Frame::Gear;
                slide=f.vertices[d.first].position[0]/3;
                break;
            }
            if(d.marker!=Frame::menuBatch){
                if(!started && page==Frame::Gear)++sceneryEnd;
                continue;
            }
            started=true;
            if(d.mesh || d.params.flags&1 || d.count<6 || Wide(d.first)+6>f.vertices.size())continue;
            auto* v=f.vertices.data()+d.first;
            float x=v->position[0],t=v->position[1],b=t;
            for(int i=1;i<6;++i){
                x=std::min(x,v[i].position[0]);
                t=std::min(t,v[i].position[1]);b=std::max(b,v[i].position[1]);
            }
            if(b-t>=239 && d.params.width==256 && d.params.height==128){
                slide=x-233.8f;
                if(std::abs(slide)<.001f)slide=0;
            }
            break;
        }
    }

    void render(const Frame& f,Vertex* dst)const{
        for(const auto& d:f.draws){
            if(d.marker==InventorySkin::marker){
                InventorySkin::layout(d,f,dst,width);
                continue;
            }
            if(d.marker!=Frame::menuBatch || d.mesh || d.params.flags&1 || d.count%6 ||
               Wide(d.first)+d.count>f.vertices.size())continue;
            for(U k=d.first;k<d.first+d.count;k+=6){
                const auto* sprite=f.vertices.data()+k;
                Rect box{sprite->position[0],sprite->position[1],sprite->position[0],sprite->position[1]};
                for(int j=1;j<6;++j){
                    auto p=sprite[j].position;
                    box={std::min(box.l,p[0]),std::min(box.t,p[1]),std::max(box.r,p[0]),std::max(box.b,p[1])};
                }
                Rect target=arrange(box,d.params);
                // Classify in the original layout before moving the entire
                // group, including cursor slices, heart pieces and counts.
                if(gearSkin && box.r<=154 && box.l>=slide-16 && box.t>=24 && box.b<=210){
                    float dy=box.center().y<71?InventorySkin::questShift:InventorySkin::gearShift;
                    target.t+=dy;
                    target.b+=dy;
                }
                // Handle reversed and rotated sprites without changing UV,
                // depth, per-corner tint or triangle winding.
                auto axis=[](float x,float a,float b,float lo,float hi){
                    if(x==a)return lo;
                    if(x==b)return hi;
                    return lo+(x-a)*(hi-lo)/(b-a);
                };
                for(int j=0;j<6;++j){
                    auto p=dst[k+j].position;
                    auto v=sprite[j].position;
                    p[0]=axis(v[0],box.l,box.r,target.l,target.r);
                    p[1]=axis(v[1],box.t,box.b,target.t,target.b);
                }
            }
        }
    }

    void project(Draw::Constants& p,const Draw& d,size_t index)const{
        const bool sprite=d.marker==Frame::menuBatch || d.marker==InventorySkin::marker;
        const bool scenery=!sprite && (index<sceneryEnd || d.marker==Frame::pauseCapture);
        if(scenery && !(p.flags&1) && !p.projection[3][2]){
            for(float& a:p.projection[1])a*=432.f/400;
            return;
        }
        float scale=sprite?1.f:scenery?std::min(1.f,width/400):detail.scale;
        float dx=sprite || scenery?0:detail.at({200,0}).x-200;
        float dy=sprite || scenery?0:32*(scale-1);
        for(int col=0;col<4;++col){
            float w=p.projection[3][col];
            p.projection[1][col]=(432*scale*p.projection[1][col]-2*dx*w)/width;
            p.projection[0][col]=scale*p.projection[0][col]-dy*w/120;
        }
    }
};
}
