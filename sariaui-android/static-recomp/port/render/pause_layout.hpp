// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include "pause_art.hpp"
#include "hyrule.hpp"
#include "oot3d/pause_tabs.h"

namespace saria::port {
// SariaUI file and save screens have their own draw lists, independent
// of the pause header. Keep the foreground in its authored touch space.
struct DialogLayout {
    enum Layer { Content, Fill, Wallpaper, Sparks, Legend };
    bool files,save;
    float span;
    bool active()const{return files||save;}
    Layer layer(const Draw& d)const{
        const auto& p=d.params;
        if(!active() || d.screen || d.mesh || (p.flags&1) || p.projection[3][2])return Content;
        if(!p.width && d.count==4)return Fill;
        if(!(p.flags&2) || !d.count || d.count%6)return Content;
        // The save overlay uses the lower screen's 320-unit orthographic
        // projection. Its dimmer is a 64x8 strip in a padded sprite batch.
        if(save && p.width==64 && p.height==8)return Fill;
        if(files){
            if(p.width==512 && p.height==256 && d.count==24 && p.model[0][3]==0)return Wallpaper;
            if(p.width==8 && p.height==8 && p.model[0][3]==0 && d.count>=3000)return Fill;
            if(p.width==128 && p.height==64 && p.model[0][3]==0)return Sparks;
        }
        // QBF prompt replacement doubles the 256x512 lettering sheet,
        // independently of the button sheet. Match the authored pair at
        // both resolutions so neither half is centered or clipped as content.
        const bool buttons=p.width==256 && p.height==128;
        const bool labels=(p.width==256 && p.height==512) ||
                          (p.width==512 && p.height==1024);
        return buttons || labels ? Legend : Content;
    }
    void particles(const Frame& f,Vertex* out)const{
        if(!files || span==400)return;
        for(const auto& d:f.draws){
            if(layer(d)!=Sparks || Wide(d.first)+d.count>f.vertices.size())continue;
            for(U i=d.first;i<d.first+d.count;i+=6){
                float x=0;
                for(U j=i;j<i+6;j++)x+=f.vertices[j].position[0];
                const float shift=(x/6-200)*(span/400-1);
                for(U j=i;j<i+6;j++)out[j].position[0]=f.vertices[j].position[0]+shift;
            }
        }
    }
    void project(Draw::Constants& p,Layer layer)const{
        // Scale the decorative texture uniformly and crop excess vertically.
        const float k=layer==Wallpaper?std::max(1.f,span/625):1;
        const float dx=layer==Legend?1-400/span:0;
        for(int i=0;i<4;i++){
            p.projection[1][i]=p.projection[1][i]*400*k/span-dx*p.projection[3][i];
            p.projection[0][i]*=k;
        }
    }
};
// SariaUI authors controls in a 16:9 safe area, with a 400-unit native
// header. Use the output viewport here, never the 3D render target size.
// ScreenMap.pause() inverts the same anchors for direct touch.
struct PauseLayout {
    static constexpr float design=240.f*16/9;
    // Keep inventory cells square and the tab row on the bottom edge.
    // The preview fits the remaining column. Maps use the entire canvas.
    static constexpr float rail=152.f;
    float width,fit,side,gap,center;
    PauseLayout(float w,bool inventory):width(w),
        fit(std::min(1.f,inventory?(w-rail)/(design-rail):w/design)),
        side((w-design*fit)/2),gap(120*(1-fit)),
        center(inventory?rail*.5f*(1-fit):0){}
    struct Placement {
        float x{},y{};
        bool fillX{},fillY{},clip{},railSize{};
    };
    // The two sheets for buttons and text each batch the bottom legend
    // and the side arrow together. Move complete quads on the upload copy
    // only, leaving the game frame untouched for interpolation and reuse.
    void prompts(const Frame& f,Vertex* out)const{
        const auto& p=f.pause;
        for(const auto& d:f.draws){
            if(d.marker==Draw::pauseArt && d.count && Wide(d.first)+d.count<=f.vertices.size()){
                const float k=std::min(1.f,(width-rail-2)/250.f);
                // World parchment is shorter than the usable height at 4:3.
                // Its upper edge follows the same transform as the pins. Let
                // the header take up the gap without stretching its glyphs.
                // The first quad of chrome starts at the sliding header origin.
                const float top=f.vertices[d.first].position[1];
                const float paperTop=gap-fit*OOT3D::PausePrompts::PauseTabs::mapRise(width);
                const float extension=p.inventory || p.dungeon || p.customChart?0.f:
                    std::max(0.f,paperTop+1-29)*std::clamp(1+top/29,0.f,1.f);
                for(U i=d.first;i<d.first+d.count;++i){
                    const auto& v=f.vertices[i];
                    float x=v.position[0],y=v.position[1];
                    if(extension>0 && v.joints[0]!=PauseBrush::Chart && y<top+30){
                        if(v.joints[0]==PauseBrush::Across){
                            if(y>top+1)y+=extension;
                        }else y+=extension*.5f;
                    }
                    switch(v.joints[0]){
                    case PauseBrush::Dungeon:
                        x=width/2+(x-design/2)*fit;
                        y=120+(y-120)*fit;
                        break;
                    case PauseBrush::Chart:{
                        const float s=hyrule::State::scale(width);
                        x=width/2+x*s;
                        y=hyrule::State::mid+(y-hyrule::State::mid)*s;
                        break;
                    }
                    case PauseBrush::Right:x+=width;break;
                    case PauseBrush::Middle:x+=width/2;break;
                    case PauseBrush::Across:x*=width;break;
                    case PauseBrush::Actions:case PauseBrush::Equip:
                        if(k<.88f && p.inventory){
                            bool equip=v.joints[0]==PauseBrush::Equip;
                            x=(width+rail)/2+x+(equip?67:193);
                            y+=equip?6.1f:-6.1f;
                        }else{
                            float fit=p.inventory?k:1;
                            x=width+x*fit;y=227+(y-227)*fit;
                        }
                        break;
                    }
                    out[i].position[0]=200+x-width*.5f;
                    out[i].position[1]=y;
                }
                continue;
            }
            if(!side && !gap)continue;
            if(!d.marker || (d.marker!=p.icons && d.marker!=p.text) || d.screen ||
               d.mesh || (d.params.flags&1) || d.count%6 || Wide(d.first)+d.count>f.vertices.size())continue;
            for(U i=d.first;i<d.first+d.count;i+=6){
                const auto& v=f.vertices[i].position;
                const bool footer=v[1]>=190;
                const float dx=((footer?(p.inventory?center:side):(p.inventory?side:-side))-center)/fit;
                const float dy=footer?gap/fit:0;
                for(U j=i;j<i+6;++j){
                    out[j].position[0]=f.vertices[j].position[0]+dx;
                    out[j].position[1]=f.vertices[j].position[1]+dy;
                }
            }
        }
    }
    Placement place(const Frame::PauseLayers& p,const Draw& d,bool& panel)const{
        const U id=d.marker;
        if(id==Draw::pauseMap)
            return {0,-fit*OOT3D::PausePrompts::PauseTabs::mapRise(width),false,false,true};
        if(id==Draw::pauseArt){
            // Custom inventory plates start the rail even when the old
            // background tiles have been culled before traversal.
            if(p.inventory)panel=true;
            return {0,0,false,false,false,true};
        }
        if(id && (id==p.header || id==p.shadow)){
            panel=false;
            return {0,0,true,true};
        }
        if(id && id==p.title)return {(design-width)/2,0,false,false,false,true};
        if(id && id==p.tabs && p.inventory)return {(design-width)/2,0,false,false,true,true};
        if(id && (id==p.icons || id==p.text))return {center};
        if(id && id==p.corner)return {side,gap};
        // The parchment and its foreground are one centered, clipped
        // canvas. Revealing its overdraw exposes the seams between tiles.
        if(id && id==p.paper && !p.inventory && !p.dungeon)return {0,0,false,false,true};
        if(id && id==p.background){
            panel=p.inventory;
            return {panel?(design-width)/2:0,0,!panel,true,false,panel};
        }
        // Only the inventory passes between the background and header
        // travel with the left rail. The model and description stay centered
        // in the remaining space. Map art keeps its original proportions.
        return {panel?(design-width)/2:center,0,false,false,true,panel};
    }
    void project(Draw::Constants& params,Placement a)const{
        const float factor=a.railSize?1:fit;
        const float sx=a.fillX?1:400*factor/width,sy=a.fillY?1:factor;
        // ui.vert negates both coordinates and swaps the projection rows.
        for(unsigned k=0;k<4;++k){
            auto& m=params.projection;
            m[1][k]=m[1][k]*sx-m[3][k]*(2*a.x/width);
            m[0][k]=m[0][k]*sy-m[3][k]*(a.y/120);
        }
    }
};
}
