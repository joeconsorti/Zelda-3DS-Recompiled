// SPDX-License-Identifier: GPL-2.0-or-later
#include "oot3d/pause_tabs.h"
#include "../render/pause_layout.hpp"
#include "../render/pause_skin.hpp"
#include "../presentation.hpp"
#include <cassert>
using namespace OOT3D::PausePrompts;

using namespace saria::port;

static void checkSkin(){
    for(unsigned language:{0u,1u,2u})for(unsigned page:{256u,512u,0u,1024u}){
        Frame f;
        f.menu=true;
        f.menuId=page|5;
        f.pause.header=11;
        f.pause.tabs=12;
        f.pause.inventory=bool(page&768);
        f.pause.dungeon=bool(page&1024);
        PauseSkin skin;
        skin.language=language;
        assert(!skin.apply(f) && f.atlases.empty());
        f.vertices.resize(18);
        for(unsigned i=0;i<3;i++){
            Draw d{};
            d.marker=12-i;d.count=6;d.first=6*i;
            f.draws.push_back(d);
        }
        // If the sheet cannot fit in the frame, the ordinary UI survives.
        f.atlasWords=4194304;
        assert(!skin.apply(f) && f.draws[1].count==6);
        f.atlasWords=0;
        assert(skin.apply(f));
        assert(f.atlases.size()==1 && f.atlases.front()==PauseArt::get().sheet);
        assert(f.draws[2].count==6 && f.draws.back().marker==Draw::pauseArt);
        assert(f.vertices.size()<12288);
        for(float width:{320.f,384.f,PauseLayout::design,560.f,240.f*32/9}){
            PauseLayout layout(width,f.pause.inventory);
            if(page==0){
                const float rise=PauseTabs::mapRise(width);
                assert(120+(240-120-rise)*layout.fit>=PauseTabs::top+1.9f);
                assert(120+(227-120-rise)*layout.fit<PauseTabs::top);
                assert(120+(51-120-rise)*layout.fit>29);
            }
            auto out=f.vertices;
            layout.prompts(f,out.data());
            if(page==0){
                const float paperTop=layout.gap-layout.fit*PauseTabs::mapRise(width);
                const float headerEnd=out[f.draws.back().first+2].position[1];
                assert(headerEnd>=paperTop && headerEnd<=37.01f);
                assert(headerEnd<120+(51-120-PauseTabs::mapRise(width))*layout.fit);
            }
            for(const auto& d:f.draws)if(d.marker==Draw::pauseArt){
                for(unsigned i=d.first;i<d.first+d.count;++i){
                    const auto& v=out[i];
                    float x=v.position[0]-200+width/2;
                    assert(x>=-.01f && x<=width+.01f);
                    assert(v.position[1]>=-.01f && v.position[1]<=240.01f);
                    if(v.joints[0]==PauseBrush::Actions || v.joints[0]==PauseBrush::Equip)
                        assert(x>=PauseTabs::rail && v.position[1]>=PauseTabs::top);
                }
            }
        }
    }
}

static void checkQuantities(){
    // The units cell precedes the tens cell on both the main grid and
    // the equipped row. The inactive tens cell is parked offscreen.
    for(bool light:{false,true})for(bool hud:{false,true})for(int amount:{0,8,10,13,20,99}){
        PauseSkin skin;
        skin.light=light;
        Frame f;
        f.vertices.resize(12);
        Draw d{};
        d.count=12;
        auto& q=d.params;
        q.width=256;q.height=128;
        q.model[0][0]=q.model[1][1]=1;
        q.projection[1][0]=-1.f/200;
        q.projection[1][3]=.8f;
        q.projection[0][1]=-1.f/120;
        for(int i=0;i<12;++i){
            auto& v=f.vertices[i];
            v.position[0]=(i<6?0:(amount<10?400:-5))+(i%6==5?8:0);
            v.uv[0]=(i<6?amount%10:amount/10)*12.f/256;
            v.uv[1]=(i%6==5?116.f:128.f)/128;
            v.color[3]=1;
        }
        assert(skin.counter(f,d,42,hud) && d.marker==Draw::pauseArt && d.params.texel==42);
        assert(d.count==(amount>=10?24u:12u)); // shadow and ink only
        const auto& glyphs=PauseArt::get(light).glyphs;
        auto check=[&](unsigned end,int digit){
            const auto& v=f.vertices[end-6];
            const auto& glyph=glyphs['0'+digit];
            assert(v.uv[0]*PauseArt::width==glyph.x && (1-v.uv[1])*PauseArt::height==glyph.y);
        };
        check(d.first+d.count,amount%10);
        if(amount>=10)check(d.first+d.count-6,amount/10);
    }
}

static void checkDungeon(){
    // During a floor change the parchment and foreground may arrive
    // independently. Multi-room atlases mix current and unvisited rooms.
    for(unsigned front:{0u,150u,300u})for(int pages:{0,1,2})for(float green:{.245f,.25f,.9f}){
        Frame f;
        auto add=[&](unsigned w,unsigned h,unsigned count){
            Draw d{};
            d.params.width=w;d.params.height=h;
            d.first=f.vertices.size();d.count=count;
            f.vertices.resize(d.first+count);
            f.draws.push_back(d);
            return d.first;
        };
        for(int i=0;i<pages;++i)add(1024,512,6);
        add(512,256,!pages && front==150?150:144);
        unsigned room=add(128,256,84);
        for(unsigned j=0;j<84;++j){
            auto& c=f.vertices[room+j].color;
            if(j>=6 && j<12){c[1]=green;c[2]=.8f*green;}
            c[3]=.75f;
        }
        if(front)add(512,256,front);
        PauseSkin{}.dungeon(f,42);
        assert(f.draws[pages].marker==Draw::pauseArt);
        for(int i=0;i<pages;++i)assert(!f.draws[i].count);
        assert(!f.draws[pages+1].count);
        if(front)assert(f.draws.back().count==150);
        for(unsigned j=0;j<84;++j){
            auto& c=f.vertices[room+j].color;
            assert(c[1]==(j>=6 && j<12?.89f:0.f) && c[3]==.75f);
        }
    }
}

static void checkHyrule(){
    using namespace hyrule;
    // Store source addresses as pixels so both bilinear guard strips can
    // be checked without the artist's JPEG or a running game.
    auto paper=Paper::decode([](int start,unsigned* dst,int count){
        for(int j=0;j<count;++j)dst[j]=start+j;
        return true;
    });
    assert(paper);
    for(int tile=0;tile<4;++tile)for(int y:{0,1,Paper::h,Paper::h+1})
        for(int x:{0,1,Paper::w,Paper::w+1}){
            int sx=std::clamp(tile%2*Paper::w+x-1,0,Paper::width-1);
            int sy=std::clamp(tile/2*Paper::h+y-1,0,Paper::height-1);
            assert((*paper->tiles[tile])[y*Paper::pitch+x]==unsigned(sy*Paper::width+sx));
        }
    assert(!Paper::decode([](int,unsigned*,int){return false;}));
    // Both HD weights must cover all localized location labels.
    for(bool light:{false,true}){
        const auto& sheet=PauseArt::get(light);
        for(const auto& place:places)for(auto name:place.names)for(auto c:name)
            assert(c==' ' || (c<sheet.glyphs.size() && sheet.glyphs[c].advance));
    }
    for(bool pressure:{true,false}){
        Frame f;
        f.menu=true;
        f.menuId=5;
        f.pause.background=1;
        f.pause.header=2;
        f.vertices.resize(18);
        for(unsigned j=0;j<3;++j){
            Draw d{};
            d.first=j*6;d.count=6;d.marker=j+1;
            f.draws.push_back(d);
        }
        // The old paper texture may also serve a surviving layer.
        auto original=std::make_shared<Atlas>(1024*512);
        auto& old=f.draws[0].params;
        old.width=1024;old.height=512;
        assert(f.attach(original,1024,512,old.texel));
        f.draws[2].params.texel=old.texel;
        if(pressure)f.pixels.resize(2*1048576);
        PauseSkin skin;
        skin.paper=paper;
        skin.chart={10,4095,4,2,true};
        bool active=false;
        assert(skin.apply(f,&active));
        assert(active==!pressure && active==f.pause.customChart);
        assert(f.atlases[0]==original && f.draws[2].count==6);
        assert((f.draws[0].count==0)==active);
        assert(f.vertices.size()<12288);
        assert(f.atlasWords+f.pixels.size()<=4194304);
        if(active){
            // One game frame, 120 display pulses. Input must change the
            // rendered crop without a second submission or interpolation.
            auto state=skin.chart;
            view.reset();view.frame(state);view.publish(state);
            Presentation queue;
            auto words=f.atlasWords;
            queue.submit(f,1);
            float baseScale=0;
            for(int i=0;i<120;++i){
                if(i==2)view.gesture(state.pin(10),state.pin(10),2);
                auto out=queue.next(1000000000ll+i*8333333ll,8333333,i<60,Chart::refresh);
                assert(out.frame && !out.generated && out.frame->atlasWords==words);
                auto& frame=*out.frame;
                assert(frame.vertices.size()<12288);
                // The leading UV may stay pinned at the tile edge.
                // Pixels per unit of texture must double, even mirrored.
                auto* tile=&frame.vertices.at(frame.mapLayer.vertex);
                float dx=0,du=0;
                for(int j=1;j<6;j++){
                    dx=std::max(dx,std::abs(tile[j].position[0]-tile[0].position[0]));
                    du=std::max(du,std::abs(tile[j].uv[0]-tile[0].uv[0]));
                }
                assert(dx>0 && du>0);
                if(i==0)baseScale=dx/du;
                assert(std::abs(dx/du/baseScale-(i<2?1:2))<.001f);
            }
            State rendered;
            assert(view.sample(rendered) && rendered.zoom()==2);
            view.reset();queue.invalidate();
            assert(!queue.next(2000000000,8333333,true,Chart::refresh).frame);
        }
    }
    for(bool mirror:{false,true}){
        State map{6,4095,0,0,mirror};
        ChartView view;
        view.frame(map);view.publish(map);
        auto pivot=map.pin(6);
        view.gesture(pivot,pivot,2.25f);
        view.frame(map);view.publish(map);
        assert(std::abs(map.pin(6).x-pivot.x)<.001f && std::abs(map.pin(6).y-pivot.y)<.001f);
        Point target{pivot.x+14,pivot.y-9};
        view.gesture(pivot,target,1);
        view.frame(map);view.publish(map);
        assert(std::abs(map.pin(6).x-target.x)<.001f && std::abs(map.pin(6).y-target.y)<.001f);
        assert(view.contact(target));
        view.gesture(target,{-9999,9999},8);
        view.frame(map);view.publish(map);
        assert(map.zoom()==4 && map.crop().x==.75f && map.crop().y==0);
        view.reset();view.frame(map);
        assert(map.zoom()==1 && !view.contact(target));
    }
    for(float span:{320.f,360.f,400.f,426.66667f,480.f,560.f,640.f,853.33333f})
        for(bool mirror:{false,true})for(unsigned z=0;z<4;++z)for(unsigned i=0;i<places.size();++i){
            State board{i,4095,0,z,mirror};
            auto screen=[span](Point local){
                float k=State::scale(span);
                return State::logical(std::floor(120.f*16/9+k*local.x)+.5f,
                    std::floor(State::mid+k*(local.y-State::mid))+.5f,span);
            };
            auto preview=board.preview();
            auto pin=board.landmark(i);
            assert(preview.x>=0 && preview.y>=0 && preview.x+preview.w<=1.00001f && preview.y+preview.h<=1.00001f);
            assert(std::abs((preview.w*Paper::width)/(preview.h*Paper::height)-87.f/50)<.00001f);
            assert(pin.x>preview.x && pin.x<preview.x+preview.w && pin.y>preview.y && pin.y<preview.y+preview.h);
            assert(State::inside(board.pin(i),12));
            assert(-State::left*State::scale(span)<=span/2-4.99f);
            auto hit=screen(board.pin(i));
            auto result=board.contact(hit);
            assert(result && std::abs((*result)[0]*320-(mirror?320-places[i].u:places[i].u))<.01f);
            assert(std::abs((*result)[1]*240-places[i].v)<.01f);
            // A zoomed map can still show other pins. Test off-centre
            // contacts, including clipped edges and the mirrored layout.
            for(unsigned j=0;j<places.size();++j){
                auto point=board.pin(j);
                if(!State::inside(point,6))continue;
                auto other=board.contact(screen(point));
                assert(other);
                assert(std::abs((*other)[0]*320-(mirror?320-places[j].u:places[j].u))<.01f);
                assert(std::abs((*other)[1]*240-places[j].v)<.01f);
            }
            board.visible=0;
            assert(!board.contact(hit));
            assert(State::zoomKey(screen({State::minusX,State::zoomY}))==State::smaller);
            assert(State::zoomKey(screen({State::plusX,State::zoomY}))==State::bigger);
            assert(!State::zoomKey(hit));
        }
}

int main() {
    checkDungeon();
    checkHyrule();
    checkQuantities();
    checkSkin();
    for (bool map : {false, true}) {
        PauseTabs tabs{map};
        assert(!tabs.hit(-1, 224) && !tabs.hit(152, 225));
        assert(!tabs.hit(20, 213) && !tabs.hit(50, 240));
        assert(tabs.step(Page::Gear, -1) == Page::Gear);
        assert(tabs.step(Page::Items, -1) == Page::Gear);
        assert(tabs.step(Page::Gear, 1) == Page::Items);
        assert(tabs.step(Page::Items, 1) == (map ? Page::Map : Page::Items));
        if (map) {
            assert(tabs.step(Page::Map, -1) == Page::Items);
            assert(tabs.step(Page::Map, 1) == Page::Map);
        }
        for (unsigned i = 0; i < tabs.count(); ++i) {
            assert(tabs.hit(tabs.edge(i), 214) == tabs.order[i]);
            assert(tabs.hit(tabs.edge(i+1) - .01f, 239) == tabs.order[i]);
        }
        assert(tabs.hit(151, 225) == (map ? Page::Map : Page::Items));
    }
}
