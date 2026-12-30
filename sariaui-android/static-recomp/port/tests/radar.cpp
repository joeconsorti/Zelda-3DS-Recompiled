// SPDX-License-Identifier: GPL-2.0-or-later
#include "../render/game_hud.hpp"
#include "../interpolation.hpp"
#include <cassert>
#include <cstdio>
using namespace saria;
using namespace saria::port;

static void slots(){
    // B followed by four mirrored pairs. Match the original HUD fade
    // without touching menu or touch batches.
    Frame source;
    Draw d{};
    d.count=54;d.params.width=d.params.height=256;
    auto& p=d.params;
    p.flags=2;p.model[0][0]=p.model[1][1]=p.projection[3][3]=1;
    p.projection[0][1]=-1.f/120;p.projection[0][3]=1;
    p.projection[1][0]=-1.f/200;p.projection[1][3]=1;
    source.draws.push_back(d);
    source.vertices.resize(54);
    for(unsigned i=0;i<54;++i){
        auto& v=source.vertices[i];
        v.color[3]=.7f;
        if(i<6){
            v.uv[0]=16.5f/256;v.uv[1]=246.5f/256;
            v.position[0]=257+20*(i%2);
            v.position[1]=13+20*(i%3!=0);
            continue;
        }
        v.uv[0]=(83+(i%2?18.5f:-18.5f))/256;
        v.uv[1]=(227.75f+(i%3?9.25f:-9.25f))/256;
        v.position[0]=300+20*((i-6)/12)+16*(i%2);
        v.position[1]=20+16*(i%3!=0);
    }
    for(unsigned mode=0;mode<4;++mode){
        auto f=source;
        f.menu=mode==2;
        if(mode==3)f.vertices[7].uv[0]=0;
        GameHud{false,48,0,mode==1}.apply(f);
        assert(f.draws.size()==(mode?1:2));
        for(unsigned i=0;i<54;++i)assert(f.vertices[i].color[3]==(mode?.7f:0.f));
        if(!mode){
            assert(f.draws[0].count==24 && f.atlases.back()==ItemRings::sheet());
            for(unsigned i=54;i<78;++i)assert(f.vertices[i].color[3]==.7f);
        }
    }
    for(bool vanilla:{false,true}){
        auto f=source;
        GameHud{false,48,0,false,true,vanilla}.apply(f);
        assert(f.draws[0].count==30 && f.atlases.back()==ItemRings::sheet(vanilla));
        constexpr unsigned order[]{5,1,2,0,3};
        for(unsigned k=0;k<5;k++){
            auto& v=f.vertices[f.draws[0].first+k*6];
            assert(std::abs(v.uv[0]*ItemRings::tiles-order[k])<.001f);
        }
        auto pad=source;
        pad.draws[0].count=30;pad.draws[0].params.height=128;
        pad.vertices[0].uv[0]=.5f/256;pad.vertices[0].uv[1]=127.5f/128;
        pad.vertices[5].uv[0]=103.5f/256;pad.vertices[5].uv[1]=24.5f/128;
        GameHud{false,48,0,false,false,vanilla}.apply(pad);
        assert(pad.draws.size()==2 && pad.draws.front().count==6);
        assert(pad.atlases.back()==ItemRings::sheet(vanilla));
        for(unsigned i=0;i<30;++i)assert(pad.vertices[i].color[3]==(i<6?0.f:.7f));
    }
    auto padded=source;
    std::copy(source.vertices.begin()+6,source.vertices.end(),padded.vertices.begin());
    std::fill(padded.vertices.begin()+48,padded.vertices.end(),Vertex{});
    GameHud{false,48,0}.apply(padded);
    assert(padded.draws.front().count==24);
    for(unsigned i=0;i<48;++i)assert(padded.vertices[i].color[3]==0);
    for(unsigned i=54;i<78;i+=6)
        assert(std::abs(padded.vertices[i+1].position[0]-padded.vertices[i].position[0]-17.92f)<.01f);
    // The action batch also carries the radar, including when B is parked.
    for(bool show:{false,true}){
        auto action=source;
        action.draws[0].count=48;
        auto& v=action.vertices;
        v[0].uv[0]=64.f/256;v[0].uv[1]=1;
        v[5].uv[0]=102.f/256;v[5].uv[1]=218.f/256;
        GameHud{false,48,0,false,show}.apply(action);
        assert(action.draws.size()==(show?2:1));
        for(int i=0;i<48;++i)assert(v[i].color[3]==(i<(show?6:12)?0.f:.7f));
        if(show){
            const auto& ring=action.draws[0];
            assert(ring.count==6);
            assert(std::abs(v[ring.first].uv[0]*ItemRings::tiles-ItemRings::actionA)<.001f);
        }
    }
    assert(*ItemRings::sheet(false)!=*ItemRings::sheet(true));
    puts("Item slots, touch and menu isolation, action button and fades passed");
}
static void ammo(){
    // This HUD format reserves two additional transparent glyph quads.
    Frame f;
    auto add=[&](U width,U height,U n){
        Draw d{};
        d.first=U(f.vertices.size());d.count=n;d.marker=617;
        d.params.width=width;d.params.height=height;
        auto& p=d.params;
        p.flags=2;p.model[0][0]=p.model[1][1]=p.projection[3][3]=1;
        p.projection[0][1]=-1.f/120;p.projection[0][3]=1;
        p.projection[1][0]=-1.f/200;p.projection[1][3]=1;
        for(U i=0;i<n;i++){
            Vertex v{};
            v.position[0]=380-3*(i/6.f>=1)+6*(i%2);
            v.position[1]=22+6*(i%6>=2);
            v.color[3]=i<12?1:0;
            v.uv[0]=(i<6?36.f:12.f)/256;
            v.uv[1]=i%6<2?1:116.f/128;
            f.vertices.push_back(v);
        }
        f.draws.push_back(d);
    };
    add(512,256,144);add(512,256,12);
    add(256,128,12);add(256,128,24);add(256,128,24);
    f.vertices.back().color[3]=1;
    GameHud{false,48,0}.apply(f);
    assert(f.draws.back().params.width==256 && f.draws.back().count==24);
    for(int i:{2,3}){
        auto& d=f.draws[f.draws.size()-i];
        assert(d.params.width==1024 && d.marker==0 && d.count>0);
    }
    puts("HD item counts with two and four reserved cells passed");
}
int main(){
    slots();ammo();
    for(bool top:{true,false})for(float w:{20.f,64.f,128.f})for(float h:{24.f,62.f,128.f}){
        const auto fit=OOT3D::RecompHUD::FitRadar(w,h,top);
        assert(fit.scale>0 && fit.scale<=2.5f);
        assert(w*fit.scale<=81.001f && h*fit.scale<=70.561f);
        assert(std::abs(fit.dx-w*fit.scale*.5f+43.5f)<.001f);
        assert(std::abs(fit.dy+(top?1:-1)*(h*fit.scale*.5f-38.28f))<.001f);
    }
    auto room=std::make_shared<Atlas>(128*128);
    for(int y=32;y<96;++y)for(int x=16;x<96;++x)(*room)[y*128+x]=0xff45967a;
    auto frame=[&](bool mirror,float x){
        Frame f;
        Draw layer{};
        assert(RadarPaper::make(f,layer,702,x,8,64,64,1));
        f.atlases.clear();f.atlasWords=0;
        assert(f.attach(room,layer.params));
        if(mirror)for(auto& v:f.vertices)v.uv[0]=1-v.uv[0];
        f.draws.push_back(layer);
        GameHud{false,64,702}.apply(f);
        assert(f.draws.size()==5 && f.atlases.size()==2);
        assert(f.atlases[1]==RadarPaper::sheet() && f.atlases[0]==room);
        assert(f.draws.back().params.texel==atlasTexture);
        assert(f.vertices[0].color[3]==.86f);
        auto& a=f.vertices[f.draws.front().first];
        assert(std::abs(a.position[0]-(x+(mirror?16:8)+20-43.5f))<.001f);
        assert(std::abs(a.position[1]-(40-38.28f))<.001f);
        auto& last=f.vertices[f.draws.front().first+5];
        assert(std::abs(last.position[0]-a.position[0]-87)<.001f);
        assert(std::abs(last.position[1]-a.position[1]-76.56f)<.001f);
        for(int i=0;i<4;i++)assert(f.draws[i].uiState==9);
        return f;
    };
    frame(true,182);
    auto old=frame(false,300),next=frame(false,304);
    old.draws.insert(old.draws.begin(),Draw{});
    Interpolator plan;
    assert(plan.prepare(old,next));
    for(int i=0;i<=16;++i){
        const auto& result=plan.at(i/16.f);
        assert(result.vertices[0].color[3]==.86f);
        assert(result.vertices[0].position[0]==300+i*.25f);
        assert(result.vertices[result.draws[1].first].color[3]==.86f*.21f);
    }
    const auto& paper=*RadarPaper::sheet();
    assert(paper.front()==0 && paper.back()==0 && (paper[64*128+64]>>24)>0);
    for(U px:paper)assert((px>>24)<255);
    puts("Radar plate, opacity, reflected bounds, texture reuse and moving shadow layers passed");
}
