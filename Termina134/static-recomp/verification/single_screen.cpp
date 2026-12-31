// SPDX-License-Identifier: GPL-2.0-or-later
// Compile with the actual session contract. No game files or GPU required.
#include "../port/presentation.hpp"
#include "../mm_overlay.hpp"
#include <cassert>
#include <cstdio>
using namespace saria;
using namespace saria::port;
namespace {
Frame pose(float x){
    static const auto mesh=std::make_shared<Geometry>();
    static constexpr float unit[12]={1,0,0,0,0,1,0,0,0,0,1,0};
    Frame f;
    f.mainFinished=true;
    f.meshes.push_back(mesh);
    Draw d{};
    d.params.flags=1|materialFlag|rigidLightFlag|((materialWords+1)<<2);
    d.mesh=1;d.marker=1;d.count=3;
    std::memcpy(d.params.model,unit,48);
    d.params.model[0][3]=x;
    f.pixels.resize(materialWords);
    std::memcpy(f.pixels.data()+cameraIndex,unit,48);
    f.pixels[cameraIndex+3]=std::bit_cast<U>(x*.25f);
    f.draws.push_back(d);
    return f;
}
}
int main(){
    {
        Presentation names;
        auto files=pose(1);
        files.dekPage=Frame::Files;
        assert(names.submit(files,1));
        auto shown=names.next(0,8333333);
        assert(shown.frame && shown.frame->dekPage==Frame::Files);
        for(int i=0;i<36;++i){
            if(i==30)names.invalidate();
            auto stale=pose(2);stale.dekPage=Frame::Files;stale.namePrompt=true;
            assert(names.submit(stale,i+2));
            assert(!stale.namePrompt);
            auto frame=names.next((i+1)*33333333LL,8333333);
            assert(!frame.frame || (i<30 && !frame.frame->namePrompt));
        }
        auto saved=pose(3);saved.dekPage=Frame::FilePrompt;
        assert(names.submit(saved,39));
        auto current=names.next(37*33333333LL,8333333);
        assert(current.frame && current.frame->dekPage==Frame::FilePrompt && !current.generated);
    }
    Presentation queue;
    constexpr int64_t tick=8333333;
    Frame blank;
    assert(!queue.submit(blank,0));
    assert(!queue.next(0,tick).frame);
    // A mixed or unclassified frame cannot displace the last safe view.
    auto main=pose(0);
    assert(queue.submit(main,2));
    for(unsigned screen:{1u,2u,3u,4u,31u,32u,~0u}){
        auto corrupt=pose(7);
        corrupt.draws.back().screen=screen;
        assert(!queue.submit(corrupt,3));
    }
    for(unsigned tag:{0u,1u,2u}){
        auto legacy=pose(8);
        legacy.panelFrom=tag;
        legacy.pausePage=Frame::Modal;
        assert(!queue.submit(legacy,3));
    }
    auto initial=queue.next(tick,tick);
    assert(initial.frame && initial.frame->draws.front().params.model[0][3]==0);
    auto other=pose(1);
    assert(queue.submit(other,4));
    unsigned generated=0;
    for(int i=2;i<=7;i++){
        auto out=queue.next(i*tick,tick);
        if(!out.frame)continue;
        assert(out.frame->singleScreenReady());
        generated+=out.generated;
    }
    assert(generated);
    queue.invalidate();
    assert(!queue.valid(initial.epoch));
    assert(!queue.next(8*tick,tick).frame);
    // Exercise every authored page, malformed background batches, missing
    // vertices, and mixed startup frames. No bottom sprite may become a page.
    for(unsigned tag=0;tag<=34;tag++){
        for(unsigned flags=0;flags<32;flags++){
            auto f=pose(0);
            f.menu=flags&1;f.title=flags&2;
            f.dekPage=Frame::Page(tag);
            f.vertices.resize(6);
            Draw board{};
            board.screen=1;board.first=flags&4?~0u:0;board.count=6;
            board.params.flags=2;board.params.width=512;board.params.height=256;
            board.params.model[0][0]=board.params.model[1][1]=board.params.projection[3][3]=1;
            for(unsigned i=0;i<6;i++){
                auto& v=f.vertices[i];
                v.position[0]=(i%2)?320:160;v.position[1]=(i>2)?240:0;
                v.uv[0]=488.f/512;
            }
            for(int i=0;i<5;i++)f.draws.insert(f.draws.begin()+(flags&8?1:0),board);
            MmOverlay::Layout layout;
            if(flags&16)layout.mapSize=0;
            MmOverlay::importViews(f);
            MmOverlay::compose(f,layout);
            assert(f.draws.size()==1 && f.draws[0].mesh==1);
            assert(f.singleScreenReady()==(tag<=Frame::GiveMask || tag==Frame::FilePrompt));
            assert(tag || (!f.pausePage && f.panelFrom==~0u));
        }
    }
    // A gameplay area title must not cover the Notebook when opened
    // immediately upon entering town. Other plates must survive.
    for(auto page:{Frame::None,Frame::Notebook,Frame::Schedule}){
        Frame f;
        f.dekPage=page;
        for(float height:{24.f,12.f}){
            Draw banner{};
            banner.params.flags=2;banner.first=f.vertices.size();banner.count=6;
            banner.params.projection[3][3]=1;
            banner.params.model[0][0]=banner.params.model[1][1]=1;
            for(int k=0;k<6;++k){
                auto& v=f.vertices.emplace_back();
                v.position[0]=(k&1)?400:0;v.position[1]=k<3?0:height;
            }
            f.draws.push_back(banner);
            auto& letters=f.draws.emplace_back(banner);
            letters.params.width=letters.params.height=256;
        }
        MmOverlay::compose(f,{});
        assert(f.draws.size()==(page==Frame::None?4:2));
        assert(f.draws.front().first==(page==Frame::None?0:6));
    }
    std::puts("PASS output fence, empty startup, 1120 upper-view variants, interpolation, surface loss");
}
