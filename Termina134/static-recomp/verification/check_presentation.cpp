// SPDX-License-Identifier: GPL-2.0-or-later
#include "../mm_camera.hpp"
#include "../mm_hud.hpp"
#include "../mm_overlay.hpp"
#include "../mm_inventory_skin.hpp"
#include <cassert>
#include <cstdio>
#include <limits>
using namespace saria;
using namespace saria::port;

static void overlayChecks(){
    auto label=[](int u,int t,float x=56.f){
        Vertex v{};
        v.uv[0]=u/256.f;v.uv[1]=1-t/256.f;v.color[3]=1;
        return InventorySkin::dungeonLabel(v,x,12,12);
    };
    for(int n=0;n<=9;++n)assert(label(113,76+12*n)==n);
    assert(label(108,196)==10 && label(125,187)==16);
    for(int i=0;i<5;++i)assert(label(132,104+12*i)==11+i);
    assert(label(152,184)==-1 && label(72,112)==-1); // Star and key
    for(int i=0;i<6;++i){
        assert(label(175,i*16,330)==17+i);
        assert(label(136,i*16,330)==23+i);
    }
    assert(label(113,76,330)==-1 && label(175,0)==-1 && label(0,0)==-1);
    Frame scene;
    const auto sprite=[&](U screen,U flags,U width,U height,U count){
        Draw d{};
        d.params.width=width;d.params.height=height;d.params.flags=flags;
        d.params.projection[3][3]=d.params.model[0][0]=d.params.model[1][1]=1;
        d.first=scene.vertices.size();d.count=count;d.screen=screen;
        scene.vertices.resize(d.first+count);
        scene.draws.push_back(d);
        return d.first;
    };
    const auto rect=[&](U index,float x,float y,float w,float h){
        for(U i=0;i<6;++i){
            auto& v=scene.vertices[index+i];
            v.position[0]=x+(i%2?.5f:-.5f)*w;
            v.position[1]=y+(i>=2?.5f:-.5f)*h;
            v.color[3]=1;
        }
    };
    U a=sprite(0,2,512,256,12);
    rect(a,365,210,40,40);rect(a+6,365,210,34,12);
    scene.vertices[a].uv[0]=8.f/512;scene.vertices[a].uv[1]=1;
    U map=sprite(1,8,512,1024,6);
    rect(map,160,120,160,160);
    U arrow=sprite(1,8,128,64,6);
    rect(arrow,150,140,12,12);
    scene.vertices[arrow+2].uv[0]=12.f/128;
    U hearts=sprite(1,2,512,256,12);
    rect(hearts,87,12,16,16);rect(hearts+6,103,12,16,16);
    U x=sprite(1,2,512,512,6);
    rect(x,295,97,42,42);
    MmOverlay::Layout layout;
    layout.touch=true;
    layout.face[MmOverlay::A]={350,100,22};
    layout.face[MmOverlay::X]={300,80,18};
    auto compose=[](Frame& f,const MmOverlay::Layout& layout){
        MmOverlay::importViews(f);
        auto result=MmOverlay::compose(f,layout);
        for(const auto& d:f.draws)assert(!d.screen);
        return result;
    };
    for(bool vanilla:{false,true}){
        auto test=scene;
        test.ownedForms=7;
        test.vertices.resize(test.vertices.size()+6);
        const auto start=U(test.vertices.size()-6);
        auto instrument=test.draws.back();
        instrument.first=start;
        test.draws.push_back(instrument);
        for(U i=0;i<6;i++){
            auto& v=test.vertices[start+i];
            v.position[0]=28+(i%2?21:-21);
            v.position[1]=212+(i>=2?21:-21);
            v.color[3]=1;
        }
        auto cfg=layout;
        cfg.touch=false;cfg.vanilla=vanilla;
        assert(compose(test,cfg).items==2);
        unsigned pads=0;
        for(auto& d:test.draws)if(d.marker==Frame::hudTL && d.params.width==ItemRings::tiles*ItemRings::side){
            auto b=MmOverlay::bounds(test.vertices.data()+d.first);
            assert(b.x==29 && b.y==52 && b.w==14);
            ++pads;
        }
        assert(pads==1);
    }
    // A sword swing can briefly hide the entire upper action sheet.
    // The sidebar still owns the HUD, even before acquiring the instrument.
    for(bool vanilla:{false,true}){
        auto test=scene;
        test.draws.erase(test.draws.begin());
        MmOverlay::Layout physical;
        physical.compact=true;physical.vanilla=vanilla;
        auto out=compose(test,physical);
        assert(out.gameplay && out.map==2 && (out.compactHud&1));
        unsigned cross=0,gem=0,slots=0;
        for(auto& d:test.draws){
            if(d.params.width!=ItemRings::tiles*ItemRings::side)continue;
            if(d.marker==Frame::hudTL && d.count==6)++cross;
            if(d.marker==Frame::hudBL && d.count==6)++gem;
            if(d.marker==Frame::hudTR && d.count==24){
                ++slots;
                for(unsigned i=0;i<4;++i){
                    auto verts=test.vertices.data()+d.first+i*6;
                    assert(std::abs(verts[1].position[0]-verts[0].position[0]-22.4f)<.001f);
                }
            }
        }
        assert(cross==1 && gem==1 && slots==1);
    }
    auto play=scene;
    auto stats=compose(play,layout);
    assert(stats.map==2 && stats.status==2 && stats.prompts==1 && stats.items==1);
    assert(play.draws.size()==6);
    auto noPins=scene;
    noPins.draws.erase(noPins.draws.begin()+2);
    MmOverlay::importViews(noPins);
    noPins.hudInput.sidebar=true;
    assert(MmOverlay::compose(noPins,layout).map==1);
    assert(noPins.draws[1].params.width==RadarPaper::side && noPins.draws[2].params.width==512);
    // The three taps follow only the chart. Original vertex colors,
    // player marker and draw counts reported to the HUD stay intact.
    for(bool touch:{true,false}){
        auto test=scene;
        auto cfg=layout;cfg.compact=true;cfg.touch=touch;cfg.setMap(110,60);
        assert(compose(test,cfg).map==2);
        const auto& sheet=test.draws[1];
        assert(sheet.params.width==RadarPaper::side && sheet.params.height==RadarPaper::side);
        assert(sheet.marker==(touch?Frame::hudTR:Frame::hudBR));
        assert(test.vertices[sheet.first].color[3]==.60f && sheet.uiState==9);
        assert(test.vertices[sheet.first+1].position[0]==392);
        assert(std::abs(test.vertices[sheet.first].position[0]-(392-200*cfg.mapSize))<.001f);
        const auto& chart=test.draws[5];
        assert(chart.params.width==512 && test.draws[6].params.width==128);
        for(int i=2;i<=4;i++){
            const auto& tap=test.draws[i];
            assert(tap.marker==(touch?Frame::hudTR:Frame::hudBR));
            assert(tap.params.model[1][3]>chart.params.model[1][3]);
            assert(tap.first!=chart.first && tap.first==test.draws[2].first && tap.uiState==9);
            assert(std::abs(test.vertices[tap.first].color[3]-.21f*.60f)<.001f);
        }
        assert(test.vertices[map].color[3]==1);
        assert(test.vertices[chart.first].color[3]==.60f);
    }
    for(int style=0;style<3;++style){
        auto test=scene;
        auto cfg=layout;
        cfg.touch=style==1;
        cfg.touchControls=style!=0;
        assert(compose(test,cfg).map==2);
        unsigned rings=0;
        for(const auto& d:test.draws){
            if(d.params.width!=ItemRings::tiles*ItemRings::side||d.params.height!=ItemRings::side)continue;
            if(d.marker==Frame::hudTL || d.marker==Frame::faceOverlay){
                assert(d.count==6);
                continue;
            }
            if(d.marker==Frame::hudBL){assert(d.count==6);continue;}
            assert(d.count==24 && d.marker==Frame::hudTR);
            for(unsigned i=d.first;i<d.first+d.count;++i){
                const auto& v=test.vertices[i];
                assert(v.position[0]>=300&&v.position[0]<=400&&v.position[1]>=0&&v.position[1]<=90);
            }
            ++rings;
        }
        assert(rings==(style?0:1));
        auto& radar=test.draws[2].params.model;
        assert(std::abs(radar[0][0]*256+radar[0][3]-392)<.001f);
        const float edge=radar[1][1]*(style?32:208)+radar[1][3];
        assert(std::abs(edge-(style?8:232))<.001f);
    }
    assert(play.draws[4].first==hearts && play.draws[4].count==12);
    assert(play.vertices[play.draws[2].first].color[3]==layout.mapOpacity);
    assert(play.vertices[play.draws[3].first].position[0]<144);
    assert(!memcmp(play.vertices.data()+map,scene.vertices.data()+map,
                   (scene.vertices.size()-map)*sizeof(Vertex)));
    auto verb=MmOverlay::bounds(play.vertices.data()+a+6);
    assert(verb.x==350 && verb.y==100 && verb.w==17);
    auto& m=play.draws.back().params.model;
    assert(std::abs(m[0][0]*295+m[0][3]-300)<.001f);
    assert(std::abs(m[1][1]*97+m[1][3]-80)<.001f);
    for(int reason=0;reason<5;++reason){
        auto copy=scene;
        auto cfg=layout;
        if(reason==0)copy.menu=true;
        if(reason==1)copy.title=true;
        if(reason==2)copy.draws[2].params.width=256;
        if(reason==3)cfg.face[0].size=std::numeric_limits<float>::quiet_NaN();
        if(reason==4)copy.draws[1].first=~0u;
        assert(!compose(copy,cfg).map);
        assert(copy.draws.size()==1 && copy.vertices.size()==scene.vertices.size());
    }
    layout.touch=false;
    layout.setMap(130,100);
    assert(layout.valid() && layout.mapOpacity==1 && layout.mapSize>.56f);
    layout.setMap(0,-10);
    assert(layout.valid() && layout.mapOpacity==0 && layout.mapSize>.26f);
    for(int id:{0,1}){
        auto visible=scene;
        auto cfg=layout;
        cfg.actions=true;
        visible.vertices[a].uv[0]=(id?48.f:8.f)/512;
        compose(visible,cfg);
        const auto& ring=visible.draws.front();
        assert(ring.params.width==ItemRings::tiles*ItemRings::side && ring.count==6);
        auto centre=MmOverlay::bounds(visible.vertices.data()+ring.first);
        auto label=MmOverlay::bounds(visible.vertices.data()+a+6);
        assert(centre.x==(id?267:302) && centre.y==23 && centre.w==31);
        assert(label.x==centre.x && label.y==centre.y && label.w>0);
        assert(MmOverlay::bounds(visible.vertices.data()+a).w==0);
    }
    auto pad=compose(scene,layout);
    assert(!pad.map && !pad.prompts && pad.items==1 && pad.status==2);
    assert(MmOverlay::bounds(scene.vertices.data()+a).w==0);
    assert(MmOverlay::bounds(scene.vertices.data()+a+6).w==0);

    // Dungeon room geometry lives on the original lower display. It must
    // survive the view boundary independently of the gameplay minimap.
    InventorySkin skin;
    skin.pages[InventorySkin::sheetIndex(Frame::Map)]=
        std::make_shared<Atlas>(InventorySkin::width*InventorySkin::height);
    for(int layers:{2,1,0}){
        scene.clear();
        scene.dekPage=Frame::Map;
        if(layers){
            sprite(1,8,512,1024,48);
            if(layers==2)sprite(1,16,128,64,108);
        }
        sprite(0,2,512,128,6);
        scene.draws.back().marker=Frame::menuBatch;
        assert(compose(scene,layout).panel);
        assert(skin.apply(scene,1,366));
        int seen=0;
        for(const auto& d:scene.draws){
            assert(!d.screen);
            if(d.marker!=InventorySkin::floorLayer)continue;
            assert(d.first==(seen?48u:0u) && d.count==(seen?108u:48u));
            assert(d.params.width==(seen?128u:512u));
            assert(d.params.model[0][3]==40 && d.params.model[1][3]==18.5f);
            ++seen;
        }
        assert(seen==layers);
    }

    // A live title spans several batches, including copies for the old
    // outline. Only the face contributes text. Reuse it across zooms and
    // discard it on mapless pages, including when a cached name exists.
    static int painted=0;
    skin.paintTitle=[](std::u32string_view name,int w,int h)->std::shared_ptr<const Atlas>{
        assert(name==(!painted?U"Woodfall Temple":U"Inverted Stone Tower Temple"));
        ++painted;
        return std::make_shared<Atlas>(w*h);
    };
    for(std::u32string_view name:{U"Woodfall Temple",U"Woodfall Temple",U"Inverted Stone Tower Temple",U""}){
        scene.clear();
        scene.dekPage=Frame::Map;
        if(!name.empty())sprite(1,8,512,1024,48);
        sprite(0,2,512,128,6);
        scene.draws.back().marker=Frame::menuBatch;
        assert(compose(scene,layout).panel);
        for(int pass=0;pass<2;++pass)for(unsigned i=0;i<name.size();++i){
            auto first=sprite(0,2,256,256,6);
            scene.draws.back().marker=Frame::menuBatch;
            rect(first,200+8.f*(float(i)-name.size()*.5f),19,13,15);
            auto* v=scene.vertices.data()+first;
            int cell=name[i]-32;
            v->color[0]=pass;
            v->uv[0]=float(cell%16)/16;
            v->uv[1]=1.f-(cell/16)*18.f/256;
            v[5].uv[0]=v->uv[0]+16.f/256;
            v[5].uv[1]=v->uv[1]-18.f/256;
        }
        assert(skin.apply(scene,1,366));
        const auto& ink=scene.draws.back();
        assert((ink.params.width==InventorySkin::titleWidth)==!name.empty());
        if(name.empty())continue;
        assert(ink.count==6 && ink.marker==InventorySkin::marker);
        for(float span:{270.f,320.f,432.f,560.f}){
            auto vertices=scene.vertices;
            InventorySkin::layout(ink,scene,vertices.data(),span);
            auto left=vertices[ink.first].position[0],right=vertices[ink.first+5].position[0];
            assert(left<right && std::abs(left+right-400)<.001f);
            assert(right<=200+span/2-72);
        }
    }
    assert(painted==2);

    // New files have no map. Two plates can be adjacent, with no
    // localized action on the first one.
    scene.clear();
    U ab=sprite(0,2,512,256,18);
    rect(ab,355,217,38,38);rect(ab+6,368,178,38,38);rect(ab+12,368,181,64,18);
    scene.vertices[ab].uv[0]=48.f/512;scene.vertices[ab].uv[1]=1;
    scene.vertices[ab+6].uv[0]=8.f/512;scene.vertices[ab+6].uv[1]=1;
    // First play frame after closing Items. The native clock and action
    // are already visible, but the lower HUD collector is still empty.
    scene.draws.front().marker=Frame::menuBatch;
    U clock=sprite(0,2,512,256,6);
    scene.draws.back().marker=Frame::menuBatch;
    rect(clock,200,224,135,14);
    scene.vertices[clock].uv[0]=336.f/512;scene.vertices[clock].uv[1]=1;
    for(bool vanilla:{false,true})for(bool actions:{false,true}){
        auto test=scene;
        auto cfg=layout;
        cfg.touch=cfg.touchControls=false;cfg.vanilla=vanilla;cfg.actions=actions;
        assert(compose(test,cfg).gameplay);
        assert(MmOverlay::bounds(test.vertices.data()+ab).w==0);
        assert(MmOverlay::bounds(test.vertices.data()+ab+6).w==0);
        assert((MmOverlay::bounds(test.vertices.data()+ab+12).w>0)==actions);
        if(actions){
            const auto& ring=test.draws.front();
            assert(ring.count==12 && ring.marker==Frame::hudTR);
        }
        assert(test.atlases.back()==ItemRings::sheet(vanilla));
    }
    auto exit=scene;
    layout.touch=true;
    layout.face[0]={311,126,20};
    auto resumed=compose(exit,layout);
    assert(resumed.gameplay && resumed.prompts==1 && !resumed.map && !resumed.items);
    assert(exit.draws[0].marker==Frame::faceOverlay && exit.draws[1].marker==Frame::menuBatch);
    assert(MmOverlay::bounds(exit.vertices.data()+ab+6).w==0);
    auto adjusted=MmOverlay::bounds(exit.vertices.data()+ab+12);
    assert(adjusted.x==311 && adjusted.y==126);
    auto clockOnly=scene;
    clockOnly.draws.erase(clockOnly.draws.begin());
    assert(compose(clockOnly,layout).gameplay);
    auto unknown=scene;
    for(auto& d:unknown.draws)d.marker=0;
    assert(!compose(unknown,layout).gameplay);
    U header=sprite(1,2,256,128,6);
    rect(header,160,19,192,38);
    U heart=sprite(1,2,512,256,6);
    rect(heart,88,8,12,12);
    layout.touch=true;
    layout.face[0]={360,312,26}; // in the portrait margin
    auto fresh=compose(scene,layout);
    assert(fresh.gameplay && !fresh.panel && fresh.status==1 && !fresh.map && fresh.prompts==1);
    assert(MmOverlay::bounds(scene.vertices.data()+ab).w==0);
    assert(MmOverlay::bounds(scene.vertices.data()+ab+6).w==0);
    assert(MmOverlay::bounds(scene.vertices.data()+ab+12).y==312);
    assert(scene.draws.front().marker==Frame::faceOverlay);

    scene.clear();
    U sheet=sprite(1,2,512,256,6);
    rect(sheet,240,120,160,240);
    scene.vertices[sheet].uv[0]=488.f/512;
    sprite(1,2,128,64,6);sprite(0,2,64,64,6);sprite(1,2,256,256,6);sprite(1,2,64,64,6);
    // A parchment board never substitutes for an upper view. This also
    // applies when map mode, prompt discovery or a transition is incomplete.
    auto dialog=compose(scene,layout);
    assert(!dialog.panel && !dialog.gameplay && scene.pausePage==Frame::None);
    assert(scene.panelFrom==~0u && scene.draws.size()==1 && scene.draws[0].first==sheet+12);
    for(auto page:{Frame::Gear,Frame::Masks,Frame::Items,Frame::Map,Frame::Notebook}){
        scene.clear();
        scene.dekPage=page;
        rect(sprite(0,2,512,256,6),200,120,400,240);
        rect(sprite(0,2,512,256,6),150,120,120,240);
        assert(compose(scene,layout).panel && scene.panelFrom==0);
        assert((scene.draws[0].marker==Frame::pauseCapture)==(page<=Frame::Items));
        assert(scene.draws[1].marker!=Frame::pauseCapture);
    }
    scene.clear();
    assert(scene.panelFrom==~0u);
    scene.dekPage=Frame::Modal;
    for(float y:{7.f,233.f,120.f}){
        sprite(0,2,0,0,4);
        auto& p=scene.draws.back().params;
        p.projection[1][0]=-.005f;
        p.model[0][0]=400;p.model[0][3]=200;
        p.model[1][1]=14;p.model[1][3]=y;
    }
    auto routed=compose(scene,layout);
    assert(routed.panel && scene.draws.size()==3);
    assert(scene.draws[0].params.projection[1][0]==-.005f);
    assert(scene.draws[1].params.projection[1][0]==-.005f);
    assert(scene.draws[2].params.projection[1][0]>-.005f);
}

int main(){
    overlayChecks();
    Memory ram;
    assert(ram.resize(false,0x100000));
    constexpr U context=0x72f444,play=0x801eca0,view=play+0x1f8;
    constexpr U camera=play+0x408,player=0x8040000;
    auto write=[&](U a,U b){assert(ram.put(a,b));};
    auto bits=[](float f){return std::bit_cast<U>(f);};
    MmCamera lens;
    assert(!lens.configure(ram,65));
    for(auto [address,word]:std::array<std::pair<U,U>,6>{{
        {0x18d3cc,0xe92d4010},{0x18d414,0xed940a06},{0x18d428,0xed940a06},
        {0x18d448,0xed940a13},{0x1dd0d8,0x00656b44},{0x18d524,0x3c8efa35}}})
        write(address,word);
    const auto& d=MM3D::CameraDistance::Retail;
    write(d.publish-0x18,0xe28d3028);write(d.publish-0x14,0xe28d2040);
    write(d.publish-0x10,0xe28d1034);write(d.publish-8,0xe59400a0);
    write(d.publish-4,0xe2800f7e);write(d.publish,0xeb000a7d);
    write(d.look_at,0xed910a00);write(d.look_at+4,0xedd20a00);
    write(d.collision,0xe92d47f0);write(d.collision+0x14,0xed2d8b06);
    assert(!lens.configure(ram,65));
    const auto& s=MM3D::CameraResponse::Retail;
    write(s.yaw-8,0xe1d411f4);write(s.pitch-12,0xe1d411f6);
    write(s.yaw,MM3D::CameraResponse::Word);write(s.pitch,MM3D::CameraResponse::Word);
    write(s.yaw+4,s.yaw_call);write(s.pitch+4,s.pitch_call);
    write(s.yaw+8,0xe1c401b4);write(s.pitch+8,0xe1c401b6);
    assert(!lens.configure(ram,44) && !lens.configure(ram,71));
    assert(lens.configure(ram,65));
    write(MM3D::CameraLive::CameraPointer,view);
    write(view+8,400);write(view+16,240);write(view+24,bits(45));
    write(0x72f5c0,context);write(context+0x16c,play);
    write(play+0x13c,0x402);write(play+0x20dc,player);
    write(player,0xff020000);write(camera+0xa0,play);write(camera+0xa4,player);
    write(camera+0x154,0x10007);write(camera+0x158,0x320000);
    const auto read=[&](){return lens.project(ram,view,ram.get(view+24));};
    assert(std::abs(std::bit_cast<float>(read())-65)<.001f);
    assert(ram.get(view+24)==bits(45));
    assert(lens.project(ram,view+4,bits(45))==bits(45));
    // Scripted cameras have an independent slider in DekUI v2.
    MM3D::CameraLive::desired_cutscene_fov=45.f;
    const auto excluded=[&](U at,U value){
        U saved=ram.get(at);
        write(at,value);assert(read()==bits(45));write(at,saved);
    };
    excluded(0x72f5c0,0xfffffffc);excluded(context+0x16c,0);
    excluded(view+8,320);excluded(view+12,1);excluded(view+16,200);
    excluded(play+0x13c,0x302);excluded(play+0xa78,1<<16);
    excluded(camera+0xa0,0);excluded(camera+0xa4,0);excluded(player,0);
    excluded(camera+0x154,0xa0007);excluded(camera+0x154,0x1b0007);
    excluded(camera+0x158,0x32000b);
    assert(lens.adjusted==1);
    {
        Frame frame;
        frame.draws.resize(5);
        for(auto& d:frame.draws){
            auto& p=d.params.projection;
            p[0][1]=2.41421356f;p[1][0]=-.6f*p[0][1];p[3][2]=-1;
        }
        frame.draws[1].screen=1;
        frame.draws[2].params.projection[3][2]=0;
        frame.draws[3].params.projection[0][1]=1.5f;
        frame.draws[4].params.projection[2][3]=5.001f;
        const auto copies=frame.draws;
        lens.observe(ram,view,bits(45));
        assert(ram.get(view+24)==bits(45) && lens.present(frame)==2);
        for(unsigned i=0;i<5;++i){
            auto d=frame.draws[i];
            if(i==0 || i==4){
                auto& p=d.params.projection;
                assert(std::abs(p[0][1]-1.56969f)<.0001f && std::abs(p[1][0]+.6f*p[0][1])<.0001f);
                p[0][1]=copies[i].params.projection[0][1];
                p[1][0]=copies[i].params.projection[1][0];
            }
            assert(!memcmp(&d,&copies[i],sizeof(d)));
        }
        assert(!lens.present(frame));
        write(camera+0x158,11);
        lens.observe(ram,view,bits(45));
        assert(!lens.present(frame));
        write(camera+0x158,0x320000);
    }
    for(U mode:{0,1,2,5,9,10,14,15,16,17,18,19,21,22,23,24,25,26,28,31}){
        write(camera+0x158,0x320000|mode);
        assert(std::abs(std::bit_cast<float>(read())-65)<.001f);
    }
    write(camera+0x158,0x320000);
    write(camera+0x154,0x500007);
    assert(std::abs(std::bit_cast<float>(read())-65)<.001f);
    excluded(camera+0x158,0x32000b);
    write(camera+0x154,0x10007);
    for(U setting:{8,9,10,18,19,22,23,24,26,27,28,29,65535})
        excluded(camera+0x154,setting<<16);
    MM3D::CameraLive::desired_cutscene_fov=60.f;
    for(U setting:{9,10}){
        write(camera+0x154,setting<<16);
        assert(std::abs(std::bit_cast<float>(read())-60)<.001f);
    }
    write(camera+0x154,0x10007);
    for(U mode:{3,4,6,7,8,11,12,13,20,65535})excluded(camera+0x158,mode);
    for(float f:{0.f,-1.f,70.f,90.f,180.f,std::numeric_limits<float>::quiet_NaN()})
        assert(MmCamera::adjust(bits(f),65)==bits(f));
    for(int target=45;target<=70;++target){
        float last=0;
        for(int i=1;i<=7000;++i){
            float f=i*.01f;
            float result=std::bit_cast<float>(MmCamera::adjust(bits(f),float(target)));
            assert(result>=last-.0001f && result<=70.0001f);
            if(target==45)assert(result==f);
            last=result;
        }
    }
    write(0x18d428,0);
    assert(!lens.configure(ram,65) && read()==bits(45));
    write(0x11661c,0x6b3700);write(0x1c5080,0x6b3700);
    write(0x1c5074,0xe59f0004);write(0x1c5078,0xe8bd8070);
    write(0x1267e8,0xe92d47f0);write(0x1267ec,0xe1a04000);
    write(0x1267f0,0xe1a06002);write(0x1267f4,0xe1a07001);
    Frame panelFrame;
    MmHud hud;
    assert(hud.configure(ram,100,100));
    assert(!hud.configure(ram,65,80));
    for(auto [address,word]:std::array<std::pair<U,U>,11>{{
        {0x1262bc,0xe3540000},{0x1262c0,0x0a000003},{0x1262c8,0xe2842008},
        {0x1262cc,0xe1a00005},{0x1262d0,0xeb003ab0},{0x1262d4,0xe5860000},
        {0x1262d8,0xe8bd8070},{0x161b54,0xe2840008},{0x161b58,0xeb0060e8},
        {0x161b5c,0xe28dd008},{0x161b60,0xecbd8b02}}})write(address,word);
    assert(hud.configure(ram,65,80));
    constexpr U panel=0x8050000,resource=panel+0x200;
    write(panel+4,resource);write(resource+0x18,resource+0x100);
    write(resource+0x100,0x00647548); // Hud
    constexpr U widget=panel+0x800,widgets=panel+0x500;
    write(panel+0x154,widgets);write(panel+0x158,2);
    write(widgets,widget);write(widgets+4,widget+0x200);
    write(widget+0x10,widget+0x400);
    std::memcpy(ram.at(widget+0x400,11),"gyro_group",11);
    write(widget+0xd4,0x41);write(widget+0x200+0xd4,1);
    hud.begin(ram,panel,1000,panelFrame);
    assert(ram.get(widget+0xd4)==0x40 && ram.get(widget+0x200+0xd4)==1);
    assert(!hud.balanced());
    hud.begin(ram,panel,900,panelFrame);
    hud.end(ram,0,900);hud.end(ram,panel,900);
    assert(!hud.balanced());
    assert(ram.get(widget+0xd4)==0x40);
    hud.end(ram,panel,1000);
    assert(ram.get(widget+0xd4)==0x41);
    assert(hud.balanced());
    hud.beginMessage(ram,panel);hud.beginMessage(ram,0);
    hud.endMessage(ram,0);hud.endMessage(ram,panel);
    assert(hud.balanced() && !hud.messageDraws && !hud.clockDraws);
    puts("Verified HUD routing, batching, native and gameplay lenses, camera exclusions, code guards and balanced layout scopes");
}
