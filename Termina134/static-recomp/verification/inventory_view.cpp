// SPDX-License-Identifier: GPL-2.0-or-later
#include "../mm_inventory.hpp"
#include "../mm_responsive.hpp"
#include <cassert>
using namespace saria;
using namespace saria::port;

// Synthetic material inputs exercise the compositor without any title art.
static void sprite(Frame& f,float x,float y,float w,float h,U sheet=512){
    Draw d{};
    d.marker=Frame::menuBatch;
    d.first=f.vertices.size();d.count=6;
    d.params.width=d.params.height=sheet;
    f.draws.push_back(d);
    for(int k:{0,1,2,2,1,3}){
        Vertex v{};
        v.position[0]=x+(k%2)*w;v.position[1]=y+(k/2)*h;
        v.uv[0]=1.f-k%2;v.uv[1]=float(k/2);
        v.color[3]=.5f;
        f.vertices.push_back(v);
    }
}
static void near(float a,float b){assert(std::abs(a-b)<.0001f);}
static void locationBanner(){
    for(float span:{320.f,400.f,240.f*16/9,560.f,240.f*32/9})
    for(U atlas:{256u,512u,768u,1024u}){
        Frame f;
        sprite(f,0,66,400,24,0);
        sprite(f,41,71,120,18,atlas); // shadow
        sprite(f,40,70,120,18,atlas); // name
        sprite(f,40,170,120,18,atlas); // unrelated text ends the group
        sprite(f,40,70,120,18,atlas);
        sprite(f,0,66,400,14,0); // cinematic strip
        LocationBanner banner;
        const float sx=400*std::min(1.f,span/400)/span;
        for(size_t i=0;i<f.draws.size();++i){
            auto& d=f.draws[i];
            d.params.flags=2;
            auto p=d.params;
            p.projection[0][3]=.75f;
            p.projection[1][0]=-.005f*sx;
            p.projection[1][3]=sx;
            p.projection[3][3]=1;
            banner.anchor(p,f,d,sx);
            assert(banner.active==(i<3));
            near(p.projection[1][3],i<3?1.f:sx);
            near(p.projection[1][0],-.005f*(i==0?1.f:sx));
            near(p.projection[0][3],.75f);
        }
    }
}
static void questLayout(){
    // Same centers as MenuCollect, plus a cursor corner and a counter.
    Frame f;f.dekPage=Frame::Gear;
    sprite(f,0,78,462,574);
    f.draws.back().marker=InventorySkin::marker;
    sprite(f,0,90,20,20);
    sprite(f,1,88,6,6,128);
    sprite(f,85,178,6,6,128);
    for(int i=0;i<4;i++)sprite(f,5.12f+i*27.73f,31.33f,24.78f,24.78f);
    sprite(f,13,32,6,6,128);
    sprite(f,190,169,176,42,256);
    for(float span:{320.f,240.f*16/9,560.f,240.f*32/9}){
        auto out=f.vertices;
        InventoryView(f,span).render(f,out.data());
        near(out[6].position[1],46);
        near(out[12].position[1],44);
        near(out[18].position[1],134);
        for(int i=0;i<4;i++){
            near(out[24+6*i].position[0],200-span/2+16+5.12f+i*27.73f);
            near(out[24+6*i].position[1],181.33f);
        }
        near(out[48].position[1],182);
        // The description retains its independent compact-screen scale.
        near(out[54].position[1],189-20*std::min(1.f,(span-156)/230));
    }
}
static void questDirections(){
    std::array<unsigned char,84> links;
    links.fill(255);
    int oldLeft[]={9,20,6,14};
    for(int i=0;i<4;i++){
        if(i)links[4*i]=i-1;
        if(i!=3)links[4*i+1]=i+1;
        links[4*i+2]=oldLeft[i];
        links[4*oldLeft[i]+3]=i;
    }
    auto unknown=links;
    unknown[8]=255;
    auto saved=unknown;
    assert(!InventorySkin::placeQuestLinks(unknown) && unknown==saved);
    assert(InventorySkin::placeQuestLinks(links));
    for(int i=0;i<4;i++){
        assert(links[4*links[4*i]+1]==i);
        assert(links[4*i+1]==255);
        assert(links[4*i+2]==(i?i-1:255));
        assert(links[4*i+3]==(i==3?255:i+1));
    }
    for(int i:{15,16,17,18,19,5,14})assert(links[4*i+1]<4);
}
static void maskPreview(){
    Frame f;
    InventorySkin skin;
    Draw d{};
    d.mode=SceneMode(SceneModes+1);d.mesh=1;d.count=30;d.vertexCount=12;d.sampling=127;
    d.params.width=d.params.height=32;
    d.params.flags=materialFlag|rigidLightFlag|((1+materialWords)<<2)|1;
    d.params.texel=preparedTexture|123;
    f.draws.push_back(d);
    f.pixels.resize(materialWords);
    f.pixels[0]=36;f.pixels[2]=0x100;f.pixels[layerStart]=d.params.texel;
    auto& alpha=f.pixels[offsetof(MaterialData,diffuse)/4+3];
    f.dekPage=Frame::Items;skin.apply(f,1,360);assert(!alpha);
    f.dekPage=Frame::Masks;
    f.pixels[0]=3;skin.apply(f,1,360);assert(!alpha);
    f.pixels[0]=36;skin.apply(f,1,360);assert(alpha==std::bit_cast<U>(1.f));
    alpha=std::bit_cast<U>(.42f);skin.apply(f,1,360);assert(alpha==std::bit_cast<U>(.42f));
}
static void inventoryClock(){
    for(int minutes:{0,367,651,1080,1439}){
        Frame f;
        InventorySkin::Brush brush{f,{}};
        brush.clock(1,minutes,0);
        const auto& d=brush.draw;
        int hour=(minutes/60+11)%12+1;
        assert(d.count==(hour>=10?42:36));
        for(float span:{320.f,400.f,240.f*16/9,560.f,240.f*32/9}){
            auto out=f.vertices;
            InventorySkin::layout(d,f,out.data(),span);
            auto center=[&](int a,int b){
                near((out[a].position[1]+out[b].position[1])/2,38.f/3);
                return (out[a].position[0]+out[b].position[0])/2;
            };
            near(center(0,5),200+span/2-177.f/3);
            near(center(6,11),200+span/2-107.f/3);
            near(center(12,d.count-1),200+span/2-48.f/3);
        }
    }
}
static void notebookLayout(){
    InventorySkin skin;
    skin.install(Frame::Notebook,std::vector<int32_t>(InventorySkin::width*InventorySkin::height,-1));
    for(auto page:{Frame::Notebook,Frame::Schedule}){
        Frame f;f.dekPage=page;
        assert(!skin.apply(f,1,360));
        sprite(f,-13.33f,0,426.66f,240,16);
        f.draws.front().params.flags=2;f.draws.front().params.height=256;
        sprite(f,-12.57f,49,216.53f,24);
        sprite(f,212,83,186,78);
        sprite(f,387.52f,209.23f,9.94f,9.94f);
        assert(skin.apply(f,2,780));
        for(float span:{320.f,400.f,426.67f,560.f,853.f}){
            PauseLayout pageLayout(f,span);
            auto out=f.vertices;
            pageLayout.upload(f,out.data());
            for(int i=6;i<12;i++)assert(out[i].position[0]>=pageLayout.left && out[i].position[0]<200);
            for(int i=12;i<24;i++){
                assert(out[i].position[0]>200 && out[i].position[0]<pageLayout.right);
                if(i>=18)assert(out[i].position[1]>217 && out[i].position[1]<240);
            }
        }
    }
}
static void scheduleDialog(){
    InventorySkin skin;
    skin.install(Frame::Notebook,std::vector<int32_t>(InventorySkin::width*InventorySkin::height,-1));
    Frame f;f.dekPage=Frame::Schedule;
    sprite(f,-13.33f,0,426.66f,240,16);
    f.draws.front().params.flags=2;f.draws.front().params.height=256;
    sprite(f,272,-13,128,28); // retiring native clock
    sprite(f,85,111,15,78);
    sprite(f,100,111,196,78);
    sprite(f,296,111,15,78);
    f.draws.resize(3);
    f.draws.back().params.height=256;f.draws.back().count=18;
    f.vertices[12].uv[0]=432.f/512;f.vertices[12].uv[1]=184.f/256;
    f.vertices[29].uv[0]=472.f/512;f.vertices[29].uv[1]=64.f/256;
    sprite(f,195,145,10,12,256);
    sprite(f,204,145,10,12,256);
    sprite(f,367,221,8,9,256);
    f.draws.pop_back();f.draws.back().count+=6;
    assert(skin.apply(f,1,651));
    for(float span:{320.f,400.f,426.67f,560.f,853.f}){
        auto out=f.vertices;
        PauseLayout(f,span).upload(f,out.data());
        near(out[6].position[1],-1000);
        assert(f.draws[2].count==6 && f.draws[2].marker==InventorySkin::marker);
        U j=f.draws[2].first;
        near((out[j].position[0]+out[j+5].position[0])/2,200);
        near((out[j].position[1]+out[j+5].position[1])/2,121.5f);
        assert(out[42].position[1]>220 && out[42].position[0]>200);
        near(out[30].position[1],out[36].position[1]);
        near(out[36].position[0]-out[30].position[0],9);
    }
}
static void retainedBackground(){
    for(auto marker:{Frame::menuBatch,InventorySkin::marker}){
        Frame f;
        // A world mesh and its dimmer precede the rail. The next mesh
        // is the animated item, which must not disappear with the room.
        f.draws.emplace_back().mesh=1;
        f.draws.emplace_back().count=4;
        sprite(f,0,0,154,240,256);
        f.draws.back().marker=marker;
        f.draws.emplace_back().mesh=2;
        for(float span:{320.f,240.f*16/9,560.f}){
            f.dekPage=Frame::Gear;
            assert(InventoryView(f,span).firstPanelDraw()==2);
            for(auto page:{Frame::Masks,Frame::Items}){
                f.dekPage=page;
                assert(InventoryView(f,span).firstPanelDraw()==0);
            }
        }
    }
}
int main(){
    retainedBackground();
    scheduleDialog();
    locationBanner();
    inventoryClock();
    for(auto page:{Frame::GiveItem,Frame::GiveMask}){
        InventorySkin skin{[](std::u32string_view,int w,int h)->std::shared_ptr<const Atlas>{
            return std::make_shared<Atlas>(w*h,0xffffffff);
        }};
        Frame f;
        f.dekPage=page;f.offerOffset=-10;
        sprite(f,-14,55,65,100); // plate
        sprite(f,5,70,19,19); // selectable item
        sprite(f,180,160,190,38); // live description
        for(auto& d:f.draws)d.params.flags=2;
        assert(skin.apply(f,0,0) && f.draws.size()==4);
        assert(f.draws[0].params.width==InventorySkin::giftW);
        near(f.vertices[f.draws[0].first].position[0],-22);
        assert(f.draws[1].count==0 && f.draws[2].count==6 && f.draws[3].count==6);
    }
    maskPreview();
    notebookLayout();
    questLayout();
    questDirections();
    for(auto page:{Frame::Map,Frame::Files,Frame::Notebook,Frame::None})
        assert(!InventoryView::handles(page));
    for(auto page:{Frame::Gear,Frame::Masks,Frame::Items}){
        assert(InventoryView::handles(page));
        Frame f;
        f.dekPage=page;
        sprite(f,0,0,400,32);
        sprite(f,6,4,144,24);
        sprite(f,272,0,128,28);
        // Feed an incomplete grid with just one icon. Offsetting the
        // input center proves the output uses the native slot position.
        float cx=page==Frame::Items?114.98f:page==Frame::Masks?119.0315f:87.7f;
        float cy=page==Frame::Items?182.44f:page==Frame::Masks?179.4988f:100.55f;
        sprite(f,cx-9,cy-11,20,20);
        sprite(f,398-60,228,60,10,128);
        for(float span:{320.f,240.f*16/9,560.f,240.f*32/9}){
            auto out=f.vertices;
            InventoryView(f,span).render(f,out.data());
            float left=200-span/2,right=200+span/2;
            near(out[0].position[0],left);near(out[1].position[0],right);
            near(out[6].position[0],left+4);near(out[13].position[0],right);
            near(out[18].position[0],left+16+cx-10);near(out[18].position[1],cy-10);
            near(out[25].position[0],right-5);
            for(size_t i=0;i<out.size();++i){
                near(out[i].uv[0],f.vertices[i].uv[0]);near(out[i].uv[1],f.vertices[i].uv[1]);
                near(out[i].color[3],.5f);
            }
        }
    }
}
