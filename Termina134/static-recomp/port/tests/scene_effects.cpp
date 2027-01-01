// SPDX-License-Identifier: GPL-2.0-or-later
#include "../materials.hpp"
#include "../render/sun.hpp"
#include "../render/actor_visibility.hpp"
#include "../render/meadow.hpp"
#include <cassert>
#include <cstdio>
using namespace saria;
using namespace saria::port;

int main(){
    {
        struct Memory {
            U data[256]{};
            U get(U p)const{return data[p/4];}
        } ram;
        constexpr U actor=32,player=512,pos=0x24,clip=0xf0;
        auto bits=[](float v){return std::bit_cast<U>(v);};
        auto fl=[](U w){return std::bit_cast<float>(w);};
        ram.data[actor/4]=1<<16;
        ram.data[(actor+pos)/4]=bits(2200);
        visibility::viewport(400.f);
        // Keep the same building casting through a full orbit. Only the
        // comparison registers should change, including behind the camera.
        for(int angle=0;angle<360;angle++){
            float a=angle*.01745329252f,x=3600*std::sin(a),z=2200*std::cos(a);
            ram.data[(actor+clip)/4]=bits(x);
            ram.data[(actor+clip+4)/4]=bits(-700);
            ram.data[(actor+clip+8)/4]=bits(z);
            U w=bits(z),radius=bits(30);
            visibility::drawBounds(ram,actor,player,pos,clip,w,radius,bits(1400));
            assert(z>-fl(radius) && z<1400+fl(radius) && std::abs(x)<fl(w) && fl(w)>700);
        }
        ram.data[actor/4]=4<<16;
        U w=bits(100),radius=bits(30);
        visibility::viewport(240.f*32/9);
        visibility::drawBounds(ram,actor,player,pos,clip,w,radius,bits(1400),.8f);
        assert(fl(w)>266 && fl(w)<267 && radius==bits(30));
        visibility::viewport(400);
        ram.data[actor/4]=6<<16;
        // Widescreen props remain visible with shadows off. A prop
        // behind the camera then needs no extra draw submission.
        visibility::viewport(800,false);
        w=bits(100);
        visibility::drawBounds(ram,actor,player,pos,clip,w,radius,bits(1400));
        assert(w==bits(200) && radius==bits(30));
        visibility::viewport(400);
        ram.data[(actor+pos)/4]=bits(4000);
        w=bits(-30);
        visibility::drawBounds(ram,actor,player,pos,clip,w,radius,bits(1400));
        assert(w==bits(-30) && radius==bits(30));
        Frame page;
        for(auto kind:{Frame::Instrument,Frame::Songs,Frame::GiveItem}){
            page.dekPage=kind;page.panelFrom=0;
            assert(page.liveOverlay());
        }
        page.dekPage=Frame::Items;
        assert(!page.liveOverlay());
    }
    // River edge with the Kokiri projection, well behind a bridge support.
    constexpr auto depth=[](float z){return 1.0006f-7.004f/z;};
    constexpr auto river=sceneDepthBias(0xfe000123u);
    static_assert(river==-2 && sceneDepthBias(0x02000000u)==2 && sceneDepthBias(0xffffu)==0);
    static_assert(depth(900)-512.f/65535 < depth(550));
    static_assert(depth(900)+river/65535 > depth(550));
    static_assert(depth(900)+river/65535 < depth(900));

    float world[3][4]={{1,0,0,0},{0,1,0,0},{0,0,1,0}};
    float empty[3][4]{};
    assert(Sun::valid(world) && !Sun::valid(empty));
    world[1][3]=NAN;
    assert(!Sun::valid(world));
    world[1][3]=0;
    // A receiver and an occluder 2000 units sunward share the same XY.
    // A camera translation must not shift that receiver in the atlas.
    for(U clock:{0x4000u,0x8000u,0xc000u}){
        float focus[3]{50,15,10};
        Sun fixed,moved,detail;
        fixed.fit(world,1024,false,clock,focus);
        detail.fit(world,512,true,clock,focus);
        assert((clock!=0x4000 || fixed.east>.9f) && (clock!=0xc000 || fixed.east<-.9f));
        if(clock==0x8000)assert(fixed.elevation>.9f);
        float eye[3][4]={{1,0,0,-140},{0,1,0,123},{0,0,1,301}};
        moved.fit(eye,1024,false,clock,focus);
        for(int i=0;i<3;i++){
            auto value=moved.axis[i][3];
            for(int j=0;j<3;j++)value-=eye[j][3]*moved.axis[i][j];
            assert(std::abs(value-fixed.axis[i][3])<1e-5f);
            float offset=0;
            for(int j=0;j<3;j++)offset-=2000.f*4800.f*fixed.axis[2][j]*fixed.axis[i][j];
            if(i<2)assert(std::abs(offset)<1e-5f);
            else assert(offset<0 && fixed.axis[2][3]+offset>0);
        }
        for(int j=0;j<4;j++)assert(fixed.axis[2][j]==detail.axis[2][j]);
    }
    for(U level=1;level<=6;level++){
        U resolution=Sun::size(240*level);
        assert(resolution==std::min(240*level,1024u));
        Sun sun;
        sun.fit(world,resolution);
        for(U i=0;i<2;i++){
            float shift=sun.axis[i][3]*resolution*.5f;
            assert(std::abs(shift-std::round(shift))<.001f);
        }
    }

    for(U size:{256u,512u,768u,1024u,1536u,2048u}){
        assert(Sun::size(480,size)==size);
        Sun scene,actors;
        scene.fit(world,size);
        actors.fit(world,Sun::detail(size),true);
        for(U i=0;i<4;i++)assert(scene.axis[2][i]==actors.axis[2][i]);
        assert(Sun::detail(size)<=size);
    }
    std::vector<uint16_t> indices(Meadow::indexBytes/2);
    Meadow::writeIndices(reinterpret_cast<unsigned char*>(indices.data()));
    for(U i=0;i<Meadow::blockRoots;i++){
        const U near=i*Meadow::ribbonIndices;
        assert(indices[near+8]==indices[near+17] && indices[near+8]==i*Meadow::vertexStride+4);
        for(U j=0;j<Meadow::ribbonIndices;j++){
            auto corner=Blades::Topology[j];
            assert(indices[near+j]==i*Meadow::vertexStride+(corner==9?4:corner));
        }
        for(U j=0;j<6;j++)assert(indices[Meadow::cardStart+i*6+j]==i*Meadow::vertexStride+Blades::Topology[j]);
        for(U j=0;j<3;j++)assert(indices[Meadow::distantStart+i*3+j]==i*Meadow::vertexStride+Meadow::distantCorners[j]);
        const U start=Meadow::detailedStart+i*Meadow::detailedIndices;
        for(U j=0;j<Meadow::detailedIndices;j+=3){
            const auto* tri=&indices[start+j];
            for(U k=0;k<3;k++){
                assert(tri[k]/Meadow::vertexStride==i);
                auto v=tri[k]%Meadow::vertexStride;
                assert(v>=16 && v<=53 && (v<41)==(j<69));
                assert(tri[k]!=tri[(k+1)%3]);
            }
        }
        const U medium=Meadow::mediumStart+i*Meadow::mediumIndices;
        for(U j=0;j<Meadow::mediumIndices;j+=3){
            const auto* tri=&indices[medium+j];
            for(U k=0;k<3;k++){
                assert(tri[k]/Meadow::vertexStride==i);
                auto v=tri[k]%Meadow::vertexStride;
                assert(v>=16 && v<=53 && (v<41)==(j<33));
                assert((v-(v<41?16:41))%4<2);
                assert(tri[k]!=tri[(k+1)%3]);
            }
        }
        assert(indices[medium+32]%Meadow::vertexStride==40);
        assert(indices[medium+47]%Meadow::vertexStride==53);
    }
    Meadow::Source maze{"",1,0,true};
    const unsigned char leaf[]={44,65,8,255};
    assert(!maze.coverage(.25f,.25f,leaf) && !maze.coverage(.75f,.25f,leaf));
    assert(maze.coverage(.25f,.75f,leaf)>0 && maze.coverage(.75f,.75f,leaf)>0);
    auto original=Blades::Settings{};
    auto low=Meadow::detail(original,480);
    assert(low.distance==420 && low.CardRange()==original.CardRange());
    original.automatic_distance=false;
    assert(Meadow::detail(original,480)==original);
    original.distance=1500;
    assert(Meadow::detail(original,480)==original);
    Meadow meadow;
    Frame frame;
    frame.draws.resize(3);
    auto& halo=frame.draws[0];
    halo.count=4;halo.uiState=22;halo.params.projection[3][2]=-1;
    meadow.fairyCore=42;meadow.fairyWing=43;
    assert(!meadow.foreground(frame,0,3));
    auto& core=frame.draws[1];
    core=halo;core.uiState=21;core.params.texel=42;
    assert(!meadow.foreground(frame,0,1));
    assert(meadow.foreground(frame,0,3) && meadow.foreground(frame,1,3));
    auto& wing=frame.draws[2];
    wing.params.texel=43;wing.count=6;
    assert(!meadow.foreground(frame,2,3));
    wing.params.projection[3][2]=-1;
    assert(meadow.foreground(frame,2,3));
    meadow.wingIndices=24;
    assert(!meadow.foreground(frame,2,3));
    wing.count=24;
    assert(meadow.foreground(frame,2,3));
    auto& patch=meadow.patches[{}];
    // Visibility follows the current camera, including an abrupt cut back
    // to the original view with the same terrain and blade settings.
    Meadow::Root root{};
    root.height=10.f;root.width=1.f;
    patch.transform=OOT3D::Interpolation::Math::Identity();
    auto roots=std::span(&root,1);
    root.base[1]=-1;
    patch.filter(roots,true);
    assert(patch.ribbons.empty());
    patch.filter(roots,false);
    assert(patch.ribbons.size()==1);
    root.base[1]=1;
    patch.filter(roots,true);
    assert(patch.ribbons.size()==1);
    root.base[1]=0;
    Meadow::Source mixed{nullptr,1,0,false,true};
    const unsigned char dirt[4]={170,132,69,255},turf[4]={107,123,38,255};
    assert(mixed.coverage(.5f,.5f,dirt)==0.f && mixed.coverage(.5f,.5f,turf)>0.f);
    patch.filter(roots);
    assert(patch.ribbons.size()==1);
    patch.transform[0][3]=100;
    patch.filter(roots);
    assert(patch.ribbons.empty());
    patch.transform[0][3]=0;
    patch.filter(roots);
    assert(patch.ribbons.size()==1);
    // The far topology must already match the fully flattened near
    // ribbon even if a cached camera travels toward the root.
    patch.transform[3][3]=140;
    patch.filter(roots);
    assert(patch.ribbons.size()==1 && patch.distant.empty());
    patch.transform[3][3]=145;
    patch.filter(roots);
    assert(patch.ribbons.empty() && patch.distant.size()==1);
    patch.transform[3][3]=1;
    patch.ready=true;
    auto pose=patch.eye=patch.lens=patch.transform;
    pose[0][3]=5;
    assert(patch.covers(pose,patch.lens));
    pose[0][3]=7;
    assert(!patch.covers(pose,patch.lens));
    pose=patch.eye;
    pose[0][0]=-1;
    assert(!patch.covers(pose,patch.lens));
    assert(!patch.covers(patch.eye,pose));
    {
        Meadow::Patch test;
        test.transform[3][2]=1;
        Meadow::Root straight{},hook{},near{},far{};
        straight.height=10;straight.width=1;straight.base[2]=65;
        hook=straight;hook.base[0]=1;hook.phase=.3f;
        near=straight;near.base[2]=25;
        far=hook;far.base[2]=115;
        test.ribbons={straight,hook,near,far};
        test.selectDetail();
        assert(!test.medium);
        test.settings.detailed=true;
        test.selectDetail();
        assert(test.medium==2 && test.ribbons.size()==4);
        for(unsigned j=0;j<4;j++){
            auto& r=test.ribbons[j];
            assert((j<2)==(r.base==hook.base || r.base==near.base));
        }
        test.limit=8;test.uploaded=7;
        assert(test.fits(8) && test.uploaded==7);
        assert(test.fits(6) && !test.uploaded && test.limit==6);
        assert(!test.fits(3));
        test.clipped=true;
        assert(!test.fits(8));
        Blades::RootOrder order;
        auto copy=straight;copy.base[0]=-0.f;copy.phase=2;
        auto card=copy;card.width=-1;
        auto span=card;span.shade=1;
        assert(order.Distinct({straight,hook,near,far,card,span}));
        assert(!order.Distinct({straight,copy}));
        assert(!order.Distinct({card,span,card}));
        assert(!order.Distinct({straight,near,far,hook,straight}));
    }
    patch.uploaded=42;
    meadow.invalidateUploads();
    assert(!patch.uploaded);
    std::puts("River depth separation, shadow grid and shared grass tips passed");
}
