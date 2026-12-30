// SPDX-License-Identifier: GPL-2.0-or-later
#include "../render/pause_layout.hpp"
#include <cassert>

using namespace saria::port;

int main(){
    for(bool inventory:{true,false})for(float span:{320.f,384.f,PauseLayout::design,480.f,560.f,240.f*32/9}){
        PauseLayout layout(span,inventory);
        DialogLayout dialog{!inventory,inventory,span};
        Draw sheet{};
        sheet.params.flags=2;sheet.count=504;
        sheet.params.width=64;sheet.params.height=8;
        assert((dialog.layer(sheet)==DialogLayout::Fill)==inventory);
        sheet.params.width=256;sheet.params.height=128;
        assert(dialog.layer(sheet)==DialogLayout::Legend);
        for(unsigned scale:{1u,2u}){
            sheet.params.width=256*scale;sheet.params.height=512*scale;
            assert(dialog.layer(sheet)==DialogLayout::Legend);
        }
        sheet.params.height=512; // square HD body font
        assert(dialog.layer(sheet)==DialogLayout::Content);
        sheet.params.width=256;sheet.params.height=128;
        sheet.params.projection[3][3]=1;
        dialog.project(sheet.params,DialogLayout::Legend);
        assert(std::abs((1+sheet.params.projection[1][3])*span/2-200)<.001f);
        Frame frame;
        auto& p=frame.pause;
        p.inventory=inventory;p.header=1;p.shadow=2;p.title=3;p.background=4;p.text=5;
        bool panel=false;
        Draw d{};
        d.marker=p.background;
        layout.place(p,d,panel);
        assert(panel==inventory);
        for(auto marker:{p.shadow,p.header,p.title}){
            d.marker=marker;
            auto anchor=layout.place(p,d,panel);
            assert(!panel);
            Draw::Constants c{};
            c.projection[1][0]=-1.f/200;
            c.projection[0][1]=-1.f/120;
            c.projection[3][3]=1;
            layout.project(c,anchor);
            if(marker!=p.title){
                // The two native ends of the bar must reach both clip edges.
                assert(std::abs(c.projection[1][0]*200+1)<1e-6f);
                assert(c.projection[1][3]==0 && c.projection[0][3]==0);
            }else{
                float left=span*.5f*(1+c.projection[1][0]*PauseLayout::design*.5f-c.projection[1][3]);
                assert(std::abs(left)<.001f);
                assert(std::abs(c.projection[1][0]*span-c.projection[0][1]*240)<1e-6f);
            }
        }
        d.marker=p.text;d.count=12;
        frame.draws.push_back(d);
        frame.vertices.resize(12);
        frame.vertices[0].position[1]=230;
        frame.vertices[6].position[1]=130;
        auto upload=frame.vertices;
        layout.prompts(frame,upload.data());
        auto first=upload;
        layout.prompts(frame,upload.data());
        assert(upload[6].position[0]==first[6].position[0]);
        assert(frame.vertices[6].position[0]==0);
        assert(std::abs(upload[6].position[0]*layout.fit+layout.center-
                        (inventory?layout.side:-layout.side))<.001f);
        assert(std::abs((upload[0].position[1]-230)*layout.fit-layout.gap)<.001f);
    }
}
