// SPDX-License-Identifier: GPL-2.0-or-later
#include "../../mm_responsive.hpp"
#include <cassert>
using namespace saria::port;

int main(){
    Draw badge{};
    badge.count=4;
    auto& sprite=badge.params;
    sprite.width=64;sprite.height=16;
    sprite.model[0][0]=64;sprite.model[1][1]=16;
    sprite.model[0][3]=367;sprite.model[1][3]=231;
    assert(ScreenEffects::revision(badge));
    sprite.model[1][3]=120;
    assert(!ScreenEffects::revision(badge));
    Frame frame;
    frame.dekPage=Frame::Files;
    assert(FileLayout::active(frame));
    frame.dekPage=Frame::Details;
    assert(FileLayout::active(frame));
    frame.dekPage=Frame::FilePrompt;
    assert(FileLayout::active(frame));
    frame.dekPage=Frame::Gear;
    assert(!FileLayout::active(frame));
    frame.vertices.resize(6);
    Draw d{};
    d.count=6;d.marker=Frame::fileParticles;
    frame.draws.push_back(d);
    for(unsigned i=0;i<6;i++)frame.vertices[i].position[0]=i%2?318:298;
    for(float w:{320.f,240.f*16/9,560.f,240.f*32/9}){
        // The native 14-unit bars must enclose the same 16:9 action
        // area on taller displays, and cover the full width on wider ones.
        for(float h:{1.f,7.f,14.f})for(bool top:{true,false}){
            Draw bar{};
            bar.count=4;
            auto& m=bar.params.model;
            m[0][0]=400;m[0][3]=200;m[1][1]=h;m[1][3]=top?h/2:240-h/2;
            assert(ScreenEffects::letterbox(bar.params,bar,w));
            const auto size=m[1][1];
            assert(std::abs(m[1][3]-(top?size/2:240-size/2))<.001f);
            const float expected=w==320.f?40.5f:14.f;
            assert(std::abs(size-h*expected/14)<.001f);
            m[1][3]=120;
            assert(!ScreenEffects::letterbox(bar.params,bar,w));
        }
        FileLayout layout(w);
        auto upload=frame.vertices;
        layout.particles(frame,upload.data());
        assert(std::abs(upload[0].position[0]-(190+w/4))<.001f);
        assert(std::abs(upload[1].position[0]-upload[0].position[0]-20)<.001f);
        assert(frame.vertices[0].position[0]==298);
        for(auto layer:{FileLayout::Legend,FileLayout::Card,FileLayout::Paper}){
            Draw::Constants p{};
            p.projection[1][0]=-2.f/432;p.projection[0][1]=-2.f/240;p.projection[3][3]=1;
            layout.project(p,layer);
            assert(std::abs(p.projection[1][0]*w-p.projection[0][1]*240)<.0001f);
            if(layer==FileLayout::Legend)
                assert(std::abs((1+p.projection[1][3])*w/2-208)<.001f);
            if(layer==FileLayout::Paper)assert(-p.projection[1][0]*320>=.9999f);
        }
    }
}
