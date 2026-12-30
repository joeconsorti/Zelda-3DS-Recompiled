// SPDX-License-Identifier: GPL-2.0-or-later
#include "../presentation.hpp"
#include "../reveal_clock.hpp"
#include "../render/mist_world.hpp"
#include <cassert>
#include <optional>
#include <cstdio>
#include <thread>
using namespace saria;
using namespace saria::port;

namespace {
void mistGrassCoverageTest(){
    // A weak placement probability is still eligible terrain. Alternating
    // bands of dark texels must not punch holes in the uploaded mask.
    MistWorld cache;
    float identity[3][4]={{1,0,0,0},{0,1,0,0},{0,0,1,0}};
    WorldTerrain terrain{cache,identity};
    struct Point {float x,y,z,u,v;};
    std::array<Point,3> tri={{{-60,16,-60,-60,-60},{840,16,-60,840,-60},{-60,16,840,-60,840}}};
    auto mask=[](float x,float z){
        return z<3 && std::abs(std::remainder(x,6.f))>1.f?.01f:0.f;
    };
    terrain.add(tri,identity,mask,false);
    struct Root {float base[3],width=1,shade=1;};
    struct Patch {
        bool ready=true;
        Wide placement=1,fogPlacement=0;
        U fogScene=0;
        std::vector<Root> ribbons,distant,cards;
    } p;
    p.ribbons.push_back({{31,15.92f,30}});
    p.distant.push_back({{42,15.92f,30}});
    p.cards.push_back({{60,15.92f,30},-24,1});
    p.cards.push_back({{90,15.92f,30},-24,-1});
    terrain.includeRoots(p,identity,false);
    std::vector<unsigned char> bytes(MistWorld::staging);
    auto staged=[&](int tx,int x,int z){
        int id=cache.find(tx,0,false);
        assert(id>=0 && cache.tiles[id].published);
        return bytes.data()+MistField::bytes+MistWorld::tableBytes+id*MistWorld::tileBytes+
               4*((z+4)*64+x-tx*56+4);
    };
    auto upload=[](int,int,int){};
    assert(cache.stage(bytes.data(),upload)==cache.tiles.size());
    for(int x=0;x<110;++x){
        assert(staged(x/56,x,0)[3]==255);
        assert(staged(x/56,x,1)[3]==0);
        assert(staged(x/56,x,2)[3]==0);
    }
    assert(!std::memcmp(staged(0,56,0),staged(1,56,0),4));
    for(int x:{5,7,10})assert(staged(0,x,5)[3]==255);
    assert(staged(0,15,5)[3]==0);
    terrain.includeRoots(p,identity,false);
    assert(cache.stage(bytes.data(),upload)==0);
    cache.store(5,5,-130);
    assert(cache.stage(bytes.data(),upload)>0);
    int first=cache.find(0,0,false),second=cache.tiles[first].next;
    assert(second>=0 && cache.tiles[second].published);
    U link{};
    std::memcpy(&link,bytes.data()+MistField::bytes+4*cache.tiles[first].key,4);
    assert((link&65535)==U(first+1) && (link>>16)==U(cache.tiles[second].key/2+1));
    puts("Sparse grass, stacked floors, seam, path and clipped card exclusions passed");
}
void staticMistTest(){
    MistWorld cache;
    float identity[3][4]={{1,0,0,0},{0,1,0,0},{0,0,1,0}};
    WorldTerrain terrain{cache,identity};
    struct Point {float x,y,z,u,v;};
    std::array<Point,3> tri={{{-600,0,-600,0,0},{1200,0,-600,1,0},{-600,0,1200,0,1}}};
    auto add=[&]{terrain.add(tri,terrain.world(identity),[](float,float){return 1.f;},false);};
    add();
    std::vector<unsigned char> bytes(MistWorld::staging);
    auto upload=[](int,int,int){};
    assert(cache.stage(bytes.data(),upload)>0);
    auto before=cache.table;
    for(int i=0;i<180;i++){
        if(i%17==0)add();
        assert(cache.stage(bytes.data(),upload)==0);
        assert(cache.table==before && cache.cover(-1,0)==255 && cache.cover(0,0)==255);
        assert(cache.cover(1000,0)==0);
    }
    // Fill the deduplication cache. Existing geometry should cost zero
    // mask samples, while new geometry must still be visible at the cap.
    for(Wide k=0;cache.seen.size()<MistWorld::triangleLimit;k++)cache.seen.insert(k);
    int samples=0;
    auto sample=[&](float,float){++samples;return 1.f;};
    terrain.add(tri,terrain.world(identity),sample,false);
    assert(samples==0);
    auto translated=terrain.world(identity);translated[0][3]=3600;
    GroundMist feet{};
    terrain.focus(feet,1600);
    terrain.add(tri,translated,sample,false);
    assert(samples==0 && !cache.cover(600,0));
    feet.x=3600;
    terrain.focus(feet,1600);
    terrain.add(tri,translated,sample,false);
    assert(samples>0 && cache.seen.size()==MistWorld::triangleLimit && cache.cover(600,0)==255);
    cache.reset(2);
    assert(!cache.cover(0,0) && !cache.resident);
    for(int x=-80;x<80;x++)assert(cache.find(x,0,true)>=0);
    assert(cache.stage(bytes.data(),upload)==128 && cache.resident==128);
    assert(cache.stage(bytes.data(),upload)==32 && cache.resident==160 && !cache.overflow);
    puts("Fixed terrain survives draw gaps, negative seams and batched publication");
}
void terrainTest(){
    std::vector<unsigned char> pixels(MistField::bytes,11);
    GroundMist p{9,0,50,0};
    float view[3][4]={{1,0,0,100},{0,1,0,80},{0,0,1,30}};
    float model[3][4]={{1,0,0,-100},{0,1,0,-30},{0,0,1,-30}};
    struct Vertex {float x,y,z,u,v;};
    using Tri=std::array<Vertex,3>;
    Tri slope={{{-60,-12,-60,0,0},{180,36,-60,1,0},{-60,-12,180,0,1}}};
    auto mask=[](float u,float){return u<.5f?1.f:0.f;};
    auto cell=[&](int x,int z){return pixels.data()+4*((48+z)*96+48+x);};
    MistTerrain t(pixels.data(),p,view,1.f,210.f);
    auto world=t.world(model);
    t.add(slope,world,mask,false);
    t.finish();
    assert(t.visible && cell(0,0)[3]==64 && cell(0,0)[2]==128);
    assert(cell(5,0)[2]==134 && cell(12,0)[3]==0);
    assert(cell(0,0)[0]==11 && cell(0,0)[1]==11);
    MistTerrain small(pixels.data(),p,view,.5f,60);
    small.add(slope,world,mask,false);
    assert(cell(0,0)[3]==32 && cell(9,8)[3]==32);
    MistTerrain stone(pixels.data(),p,view,1,210);
    stone.add(slope,world,[](float,float){return 0.f;},false);
    assert(!stone.visible && cell(0,0)[3]==0);
    stone.add(slope,world,[](float u,float){return float(u<.05f);},false);
    assert(stone.visible);
    stone.finish();
    assert(!stone.visible);
    slope[1].y=300;
    stone.add(slope,world,mask,false);
    assert(!stone.visible);
    GroundMist dawn=p,day=p,storm=p;
    dawn.environment(0x2d,0x4000,false,false);
    day.environment(0x2d,0x8000,false,false);
    storm.environment(0x2d,0x8000,true,true);
    assert(dawn.density>day.density && storm.density>day.density && storm.wind>day.wind);
    day.environment(0x45,0x8000,false,false);
    assert(day.density>dawn.density);
    day.environment(0x5c,0x8000,false,false);
    assert(day.wind>2);
    puts("Mist terrain, slope, mixed path, controls, day/night and weather passed");
}
void bankTest(){
    // A broad meadow with a single excluded point and a paved strip.
    using Pixel=unsigned char;
    std::vector<Pixel> data(MistField::bytes,0);
    GroundMist p{9,0,0,0};
    float identity[3][4]={{1,0,0,0},{0,1,0,0},{0,0,1,0}};
    struct Vertex {float x,y,z,u,v;};
    using Tri=std::array<Vertex,3>;
    Tri meadow={{{-2000,0,-2000,-2000,-2000},{5000,0,-2000,5000,-2000},{-2000,0,5000,-2000,5000}}};
    auto mask=[](float x,float z){return float(x*x+z*z>1 && std::abs(z-360)>45);};
    auto cell=[&](int x,int z,int level){
        int i=48+x,j=48+z+level*96;
        return data.data()+4*(96*j+i);
    };
    auto draw=[&](float range){
        MistTerrain t(data.data(),p,identity,1,range);
        t.add(meadow,t.world(identity),mask,false);
        t.finish();
        assert(t.visible);
    };
    draw(210);
    assert(cell(0,0,0)[3]==0 && cell(0,0,1)[3]==0);
    assert(cell(2,2,0)[3]>cell(2,0,0)[3]); // no square erosion
    assert(cell(30,0,0)[3]==64 && cell(8,0,1)[3]==64);
    assert(cell(20,15,1)[3]==0 && cell(20,9,1)[3]>0);
    assert(cell(35,0,1)[3]==64 && cell(24,0,2)[3]==64);
    assert(cell(30,0,2)[3]>0 && cell(35,0,2)[3]>0);
    // A large continuous meadow exercises both extended pages.
    for(auto& v:meadow){v.x*=20;v.z*=20;v.u=v.x;v.v=v.z;}
    draw(210);
    assert(cell(36,-5,3)[3]==64);
    assert(cell(30,-5,4)[3]>0 && cell(35,-5,4)[3]==0);
    draw(60);
    assert(cell(12,-5,4)[3]==0 && cell(4,0,1)[3]>0);
    draw(260);
    assert(cell(38,-4,4)[3]>0 && cell(44,-4,4)[3]==0);
    // The final level has 14,400-unit cells. Check both sides of 624,000.
    for(auto& v:meadow){v.x*=32;v.z*=32;v.u=v.x;v.v=v.z;}
    draw(5200);
    assert(cell(36,-3,6)[3]>0 && cell(44,-3,6)[3]==0);
    MistField field;
    float params[32]{};
    // Follow fixed world points through a long approach, including
    // negative coordinates, repeated phase wraps and atlas scrolls.
    auto point=[&](int page,int x,int z,int ch=0){
        const int pitch=page==1?12:36;
        auto phase=[&](int pos,float center){
            int u=(pos-MistField::anchor(center)*6)/pitch;
            return ((u+47)%94+94)%94-47;
        };
        return cell(phase(x,p.x),phase(z,p.z),page)[ch];
    };
    int detail=0,broad=0,curlX=0,curlZ=0;
    p.wind=0; // Freeze time to isolate camera and atlas motion.
    for(int i=0;i<=400;i++){
        p.seconds=i/30.f;p.x=-1596+i*4;p.z=-37;
        assert(field.step(p,params,data.data()));
        if(!i){detail=point(1,36,-36);broad=point(2,36,-36);}
        assert(point(1,36,-36)==detail && point(2,36,-36)==broad);
        if(!i){curlX=point(2,36,-36,2);curlZ=point(2,36,-36,3);}
        assert(point(2,36,-36,2)==curlX && point(2,36,-36,3)==curlZ);
        assert(cell(-48,0,2)[3]==cell(46,0,2)[3] && cell(0,47,2)[2]==cell(0,-47,2)[2]);
        for(int page:{1,2}){
            assert(cell(-48,0,page)[0]==cell(46,0,page)[0]);
            assert(cell(0,47,page)[0]==cell(0,-47,page)[0]);
        }
    }
    for(int axis:{0,1}){
        float pos=axis?p.z:p.x;
        float local=params[28+axis]*96.f-48.5f;
        assert(std::abs(local*6+MistField::anchor(pos)*6-pos)<.001f);
    }
    p.wind=1;
    for(int i=401;i<=580;i++){
        p.seconds=i/30.f;
        assert(field.step(p,params,data.data()));
    }
    assert(point(1,36,-36)!=detail && point(2,36,-36)!=broad);
    assert(point(2,36,-36,2)!=curlX && point(2,36,-36,3)!=curlZ);
    assert(!field.stepping);
    puts("Mist rounded exclusions, paved strip, near/far overlap, range and world lock passed");
}
// A stationary 4-unit rise used to snap by a whole 8-unit cell
// when the actor passed through y=0 at the 216-unit terrain level.
void fogHeightTest(){
    MistField f;
    GroundMist feet{7,0,0,0};
    float pc[32]{};
    float view[3][4]={{1,0,0,0},{0,1,0,0},{0,0,1,0}};
    struct V{float x,y,z,u,v;};
    std::array<V,3> tri={{{-9000,4,-9000,0,0},{18000,4,-9000,1,0},{-9000,4,18000,0,1}}};
    std::vector<unsigned char> data(MistField::bytes);
    for(int n=0;n<12;n++){
        feet.y=n%2?.02f:-.02f;
        feet.seconds=n/30.f;
        feet.encode(pc,view);
        assert(f.step(feet,pc,data.data()));
        MistTerrain t(data.data(),feet,view,.75f,5200);
        t.add(tri,t.world(view),[&](float,float){return n%3==2?0.f:1.f;},false);
        f.stabilize(data.data());
        int index=48*96+48;
        // A restored sample rounds twice (capture and height rebasing).
        float tolerance=(n%3==2?1.f:.5f)*8.f/256.f+.00001f;
        auto* p=data.data()+4*(3*MistField::count+index);
        float h=8.f*(int(p[2])-128+(int(MistField::fraction(data.data(),3,index))-128)/256.f);
        assert(p[3] && std::abs(h+pc[25]-4.f)<tolerance);
        auto between=feet;
        between.seconds+=.01f;
        between.y+=.25f;
        between.encode(pc,view);
        assert(!f.step(between,pc,data.data()));
        assert(std::abs(h+pc[25]-4.f)<tolerance);
    }
    puts("Sub-cell terrain height, missing samples and interpolated height origin passed");
}
void coverageTest(){
    MistField f;
    GroundMist feet{7,0,0,0};
    float pc[32]{};
    std::vector<unsigned char> data(MistField::bytes);
    for(int tick=0;tick<42;tick++){
        feet.seconds=tick/30.f;
        feet.x=tick*4;
        if(tick==41)feet.scene++;
        assert(f.step(feet,pc,data.data()));
        int anchor=MistField::anchor(feet.x);
        for(int level=1;level<MistField::levels;level++){
            int scale=MistField::scales[level];
            int x=48-(anchor+MistField::shift(anchor,scale))/scale;
            auto* cell=data.data()+4*(level*MistField::count+48*96+x);
            bool present=tick<39 && tick%3!=2;
            cell[2]=present?130:128;
            cell[3]=present?54:0;
        }
        f.stabilize(data.data());
        for(int level=1;level<MistField::levels;level++){
            int scale=MistField::scales[level];
            int x=48-(anchor+MistField::shift(anchor,scale))/scale;
            auto* cell=data.data()+4*(level*MistField::count+48*96+x);
            if(tick<39)assert(cell[3]==54 && cell[2]==130);
            if(tick>=40)assert(!cell[3]);
        }
    }
    puts("Fog coverage stable through one-in-three dropout and scroll, clears on sustained loss");
}
void coverageControlTest(){
    static_assert(MistField::coverageShift(38)==0.f);
    static_assert(MistField::coverageShift(0)<=-1.f);
    static_assert(MistField::coverageShift(100)==.99f);
    for(unsigned n=1;n<=100;++n)
        assert(MistField::coverageShift(n)>MistField::coverageShift(n-1));
}
void driftingMistTest(){
    coverageControlTest();
    MistField grid;
    GroundMist feet{7,0,0,0};
    std::vector<unsigned char> data(MistField::bytes);
    float pc[32]{};
    auto tick=[&](int i){
        feet.seconds=float(i)/30;
        assert(grid.step(feet,pc,data.data()));
    };
    for(int i=0;i<=75;i++){
        feet.x=4.f*(i-75);
        tick(i);
    }
    // The detailed foot grid is no longer used at these distances.
    // Check the GPU-facing history, including its interpolated sample.
    auto energy=[&](){
        int sum=0;
        for(int j=42;j<=54;j++)for(int i=24;i<=36;i++){
            int k=4*(5*grid.count+j*96+i);
            sum+=std::abs(int(data[k+1])-128);
        }
        return sum;
    };
    int start=energy();
    assert(start>500);
    auto first=data;
    for(int i=76;i<=225;i++)tick(i);
    int end=energy();
    assert(end>50 && end<start);
    for(int page:{1,2})for(int channel:{0,1}){
        int change=0;
        for(int j=0;j<96;j++){
            int k=4*(page*grid.count+j*96)+channel;
            assert(data[k]==data[k+94*4] && data[k+4]==data[k+95*4]);
            for(int x=0;x<96;x++)change+=std::abs(int(data[k+4*x])-first[k+4*x]);
        }
        assert(change>grid.count*4);
    }
    feet.scene++;
    tick(226);
    assert(energy()==0);
    puts("Moving banks, tile seams, five-second trail and scene reset passed");
}
void stirTest(){
    MistField grid;
    GroundMist feet{7,0,0,0};
    std::vector<unsigned char> data(MistField::bytes);
    float pc[32]{};
    auto tick=[&](int i){
        feet.seconds=float(i)/30;
        assert(grid.step(feet,pc,data.data()));
    };
    // Equal pressure at both sides and in front of the body. Check
    // the 18-unit boundary without any history or wind.
    for(float sign:{-1.f,1.f}){
        for(float angle:{0.f,.8f,1.57f,2.4f,3.14f}){
            MistField::Sample sample{};
            MistField::stir(sample,2*std::cos(angle),2*std::sin(angle),sign*1.25f,1);
            assert(sample.d<-.12f);
        }
        MistField::Sample ahead{};
        MistField::stir(ahead,6,0,sign*1.25f,1);
        assert(ahead.d==0 && ahead.u==0 && ahead.v==0);
    }
    tick(0);
    assert(!grid.step(feet,pc,data.data()));
    feet.seconds=1.f/60;
    assert(!grid.step(feet,pc,data.data()) && std::abs(pc[30]-1.5f)<.001f);
    auto velocity=[&](){
        float energy=0;
        for(auto s:grid.front){
            assert(s.d>=-.46f && s.d<=.46f);
            float v2=s.u*s.u+s.v*s.v;
            assert(v2<=.32f*.32f+.00001f);
            energy+=v2;
        }
        return energy;
    };
    tick(1);
    for(auto s:grid.front)assert(s.d==0 && s.u==0 && s.v==0);
    auto at=[&](int x,int z){
        return grid.front[(z-grid.top)*96+x+int(std::round(feet.x/grid.wakeCell))-grid.left];
    };
    for(int i=2;i<=25;i++){
        feet.x+=4;
        tick(i);
        assert(grid.stepping && grid.peak>.20f);
        // Check the shader's wake UV through a snapped origin change.
        assert(std::abs((pc[28]*96.f-48.5f)*2+48+grid.left-feet.x/grid.wakeCell)<.001f);
        // No forward clearing or lateral ring.
        for(int j=-12;j<=12;j++){
            assert(std::abs(at(7,j).d)<.5f/255 && std::abs(at(j,9).d)<.5f/255 &&
                   std::abs(at(j,-9).d)<.5f/255);
        }
        // Test the fold beside the silhouette, not just the velocity
        // under the player. It must reach the uploaded texture on both sides.
        if(i==2 || i==6){
            int side=i==2?-5:5;
            assert(at(-1,side).d>.14f && at(0,side/5).d<-.25f);
            int k=(side-grid.top)*96+int(std::round(feet.x/grid.wakeCell))-1-grid.left;
            assert(data[4*k+1]>163 && data[4*k+1]>data[4*k]);
        }
        if(i==2)assert(at(-1,-5).d>at(-1,5).d);
        if(i==6)assert(at(-1,5).d>at(-1,-5).d);
    }
    bool clockwise=false,counter=false;
    for(auto s:grid.front){clockwise|=s.v>.01f;counter|=s.v<-.01f;}
    assert(clockwise && counter);
    const float moving=velocity();
    for(int i=26;i<=36;i++)tick(i);
    assert(!grid.stepping && grid.peak>.10f && velocity()>0 && velocity()<moving);
    for(int i=37;i<=180;i++)tick(i);
    // The wake keeps travelling after the old spring-back deadline.
    float carried=0;
    for(auto s:grid.front)carried=std::max(carried,std::hypot(s.dx,s.dz));
    assert(carried>.1f && grid.peak>.002f && grid.peak<.15f);
    feet.x+=400;
    tick(181);
    assert(velocity()==0);
    feet.grounded=false;
    int writes=0;
    for(int i=1;i<=165;i++){
        feet.seconds=181.f/30+i/165.f;feet.x+=.25f;
        writes+=grid.step(feet,pc,data.data());
        assert(pc[30]>=1 && pc[30]<=2);
    }
    assert(writes==30 && velocity()==0);
    for(auto s:grid.front)assert(s.d==0);
    puts("Mist idle, foot placement, localized wake, curl, slow recovery, airborne, 165 Hz and teleport passed");
}
using Matrix=std::array<float,12>;
constexpr Matrix unit{1,0,0,0,0,1,0,0,0,0,1,0};
const auto mesh=std::make_shared<Geometry>();
Frame pose(float x,U id=1){
    Frame f;
    f.meshes.push_back(mesh);
    Draw d{};
    d.params.flags=1|materialFlag|rigidLightFlag|((materialWords+1)<<2);
    d.mesh=1;d.marker=id;
    std::memcpy(d.params.model,unit.data(),48);
    d.params.model[0][3]=x;
    f.pixels.resize(materialWords);
    std::memcpy(f.pixels.data()+cameraIndex,unit.data(),48);
    f.pixels[cameraIndex+3]=std::bit_cast<U>(x*.25f);
    f.draws.push_back(d);
    d.screen=1;
    f.draws.push_back(d);
    return f;
}

void instances(){
    auto group=[](std::initializer_list<float> positions,float eye){
        Frame f=pose(0);
        std::memcpy(f.pixels.data()+viewIndex,unit.data(),48);
        f.pixels[viewIndex+3]=std::bit_cast<U>(eye);
        Draw part=f.draws.front();f.draws.clear();
        for(auto x:positions){
            part.params.model[0][3]=x-eye;
            f.draws.push_back(part);
        }
        return f;
    };
    Interpolator interp;
    auto a=group({0,40,80},0),b=group({220,80,0,40},44);
    assert(interp.prepare(a,b));
    auto& f=interp.at(.5f);
    // Reordered objects and a new entrant. Motion is larger than spacing.
    assert(f.draws[0].params.model[0][3]==176);
    assert(f.draws[1].params.model[0][3]==58);
    assert(f.draws[2].params.model[0][3]==-22);
    assert(f.draws[3].params.model[0][3]==18);
    a=group({0},0);b=group({90,0},8);
    assert(interp.prepare(a,b));
    assert(interp.at(.5f).draws[0].params.model[0][3]==82);
    assert(interp.at(.5f).draws[1].params.model[0][3]==-4);
    b.panelFrom=1;
    assert(!interp.prepare(a,b));
    std::puts("Reordered instances, camera pan, new visibility and inventory boundary passed");
}
// Eye-space origins can be thousands of units away from the player.
// Check the pivot in world space, including when a new part appears or
// a flat effect has no invertible normal basis.
void rotatingCamera(){
    auto frame=[](float angle,bool newPart){
        auto f=pose(0);
        float c=std::cos(angle),s=std::sin(angle);
        Matrix view{c,0,s,0,0,1,0,0,-s,0,c,0};
        std::memcpy(f.pixels.data()+viewIndex,view.data(),48);
        f.draws.resize(1);
        f.draws[0].params.projection[3][2]=-1;
        for(int i=0;i<(newPart?3:2);++i){
            if(i)f.draws.push_back(f.draws.front());
            auto& d=f.draws.back();
            float z=-1900.f-i*100;
            Matrix m{c,0,-s,-s*z,0,i==1?0.f:1.f,0,0,s,0,c,c*z};
            std::memcpy(d.params.model,m.data(),48);
            d.marker=i+1;
        }
        return f;
    };
    auto a=frame(0,false),b=frame(.2f,true);
    Interpolator motion;
    assert(motion.prepare(a,b));
    for(float t:{.25f,.5f,.75f}){
        const auto& f=motion.at(t);
        Matrix v;
        std::memcpy(v.data(),f.pixels.data()+viewIndex,48);
        for(U i=0;i<3;++i){
            auto& m=f.draws[i].params.model;
            assert(std::abs(v[0]*m[0][3]+v[2]*m[2][3])<.002f);
            assert(std::abs(v[8]*m[0][3]+v[10]*m[2][3]+1900.f+i*100)<.002f);
        }
    }
    assert(!motion.prepare(a,frame(2.f,true)));
    std::puts("World-space pivot, flat card, newly visible geometry and camera cut passed");
}
void mistAttackTest(){
    using A=MistAttack;
    struct Ram {
        unsigned char bytes[0x12000]{};
        const unsigned char* at(U pos,unsigned size)const{
            assert(pos+size<=sizeof bytes);
            return bytes+pos;
        }
        U get(U pos)const{U n;std::memcpy(&n,at(pos,4),4);return n;}
        void put(U pos,U n){std::memcpy(bytes+pos,&n,4);}
    } ram;
    GroundMist feet{128,0,0,0};
    U player=feet.actor;

    U quad=player+0xa14,state=player+0x11e3a;
    auto form=player+0x1ff;
    ram.bytes[form]=1;ram.put(player+0x11db8,0x1000);
    ram.put(player+0x11e4c,1);
    feet.captureAttack(ram);assert(!feet.attack.kind);
    ram.put(player+0x11e4c,2);
    feet.grounded=false;feet.captureAttack(ram);assert(!feet.attack.kind);
    feet.grounded=true;feet.captureAttack(ram);assert(feet.attack.kind==A::Slam);
    ram.bytes[form]=3;ram.put(player+0x11db8,0x100000);
    feet.captureAttack(ram);assert(feet.attack.kind==A::Spin);
    ram.put(player+0x11db8,0);ram.put(state,0xff02);
    ram.bytes[form]=2;feet.captureAttack(ram);assert(feet.attack.kind==A::Zora);
    ram.bytes[form]=1;feet.captureAttack(ram);assert(feet.attack.kind==A::Goron);
    ram.bytes[form]=4;

    ram.put(quad,player);ram.put(quad+0x10,1);ram.put(quad+0x14,3<<8);
    ram.put(quad+0x40,std::bit_cast<U>(54.f));
    feet.captureAttack(ram);assert(feet.attack.kind==A::Swing && feet.attack.reach==54);
    ram.put(state,0);feet.captureAttack(ram);assert(!feet.attack.kind);
    ram.put(state,0x102);
    auto active=feet;active.captureAttack(ram);active.seconds=1.f/30;
    assert(GroundMist::mix(feet,active,.8f).attack.kind==A::Swing);
    std::vector<unsigned char> data(MistField::bytes);
    float pc[32]{};
    auto trial=[&](A attack){
        MistField grid;
        auto now=feet;
        grid.step(now,pc,data.data());
        now.attack=attack;
        float far=0,ax=0,az=0;
        for(int i=1;i<=12;i++){
            now.seconds=i/30.f;
            assert(grid.step(now,pc,data.data()));
            float age=grid.impulse.age;
            assert(!grid.step(now,pc,data.data()) && grid.impulse.age==age);
            for(int k=0;k<grid.count;k++){
                auto s=grid.front[k];
                assert(std::abs(s.d)<=.46f && s.u*s.u+s.v*s.v<.641f);
                if(std::abs(s.d)<.05f)continue;
                float x=(k%96-48)*3,z=(k/96-48)*3;
                far=std::max(far,std::hypot(x,z));ax+=x;az+=z;
            }
        }
        assert(grid.peak>.02f && far>12);
        if(attack.kind==A::Zora || attack.kind==A::Goron)
            assert(attack.yaw==0?az>3*std::abs(ax):ax>3*std::abs(az));
        assert(grid.impulse.active==(attack.kind==A::Spin));
        now.attack={};now.scene++;grid.step(now,pc,data.data());
        assert(grid.peak==0 && !grid.impulse.active && !grid.hasWake);
        return far;
    };
    MistField brief;
    brief.step(feet,pc,data.data());
    active.seconds=1.f/60;
    assert(!brief.hasWake && !brief.step(active,pc,data.data()));
    auto end=feet;end.seconds=1.f/30;
    assert(brief.step(end,pc,data.data()) && brief.hasWake && brief.peak>.05f);
    end.seconds=2.f/30;
    assert(brief.step(end,pc,data.data()) && brief.impulse.age==2);
    float shortBlade=trial({A::Swing,0,32});
    assert(trial({A::Swing,0,62})>shortBlade+15);
    trial({A::Spin,0,39});trial({A::Goron,0,44});trial({A::Zora,1.5708f,37});
    assert(trial({A::Slam,0,69})>60);
    puts("Mist attack capture, reach, direction, quake, spin, timing and reset passed");
}
void groundMist(){
    MistTrail trail;
    float p[]={800,60,1000};
    Frame a=pose(0),b=pose(8);
    a.mist=trail.step(7,p,300);
    p[0]+=8;
    b.mist=trail.step(7,p,302);
    assert(b.mist.x==808 && b.mist.z==1000);
    Interpolator motion;
    assert(motion.prepare(a,b));
    for(float t:{.75f,.25f,.5f}){
        const auto& m=motion.at(t).mist;
        assert(m.actor==7 && m.x==800+8*t);
    }
    p[1]+=4;trail.step(7,p,304);
    assert(trail.last.y>60 && trail.last.y<64);
    p[0]+=200;
    assert(trail.step(7,p,306).y==64);
    assert(trail.step(8,p,308).actor==8);
    p[2]=NAN;
    assert(!trail.step(8,p,368).actor);
    float view[3][4]={{1,0,0,800},{0,1,0,100},{0,0,1,1050}},pc[32]{};
    pc[27]=.25f;pc[31]=-.125f;
    b.mist.encode(pc,view);
    assert(pc[30]>=1 && pc[27]==.25f && pc[31]==-.125f);
    b.clear();assert(!b.mist.actor);
    std::puts("Mist interpolation, gait smoothing, warp, invalid pose and shadow offsets passed");
}
void forestEmitters(){
    // Full strips include the two trailing padding vertices. Drop one
    // particle at the beginning, and move its neighbour by four units.
    auto make=[](bool second){
        Frame f=pose(0);
        Draw d{};
        std::memcpy(d.params.model,unit.data(),48);
        d.params.projection[3][2]=-1;
        d.uiState=22;d.params.flags=4;
        d.params.width=d.params.height=64;
        d.params.texel=preparedTexture|42;
        d.count=second?18:24;
        f.vertices.resize(d.count);
        for(U i=0;i<d.count;++i){
            U slot=(i+1)/6;
            auto& v=f.vertices[i];
            v.position[0]=float(80*slot+(second?84:0));
            v.color[3]=.75f;
        }
        f.draws.push_back(d);
        return f;
    };
    auto a=make(false),b=make(true);
    Interpolator motion;
    assert(motion.prepare(a,b));
    auto& middle=motion.at(.5f);
    for(U i=0;i<17;++i)
        assert(middle.vertices[i].position[0]==float(82+80*((i+1)/6)));
    assert(middle.vertices[5].position[0]==middle.vertices[6].position[0]);
    std::puts("Compacted full particle strips, stale markers and degenerate connector continuity passed");
}
void particles(){
    forestEmitters();
    auto fixture=[](float offset){
        Frame f=pose(0);
        auto atlas=std::make_shared<Atlas>(4096,0x12);
        if(offset)f.atlases.push_back(std::make_shared<Atlas>(4096,0x34));
        f.atlases.push_back(atlas);
        f.vertices.resize(20);
        Draw d{};
        std::memcpy(d.params.model,unit.data(),48);
        d.params.model[0][3]=offset;
        d.params.projection[3][2]=-1;
        d.params.width=d.params.height=64;
        d.params.texel=atlasTexture|U(f.atlases.size()-1);
        d.uiState=22;d.count=12;
        for(int i=0;i<12;++i){
            auto& v=f.vertices[i];
            v.position[1]=offset*(i<6?1:100);
            v.color[3]=offset*.1f;
        }
        f.draws.push_back(d);
        d.count=4;d.first=12;
        f.draws.push_back(d);
        d.first=16;d.uiState=21;d.params.texel=preparedTexture|123;
        d.params.width=d.params.height=32;
        f.draws.push_back(d);
        return f;
    };
    auto a=fixture(0),b=fixture(8);
    Interpolator motion;
    assert(motion.prepare(a,b));
    for(float t:{.25f,.5f,.75f}){
        const auto& f=motion.at(t);
        for(int i=2;i<=4;++i)assert(f.draws[i].params.model[0][3]==8*t);
        for(int i=0;i<6;++i){
            assert(f.vertices[i].position[1]==8*t);
            assert(std::abs(f.vertices[i].color[3]-.8f*t)<1.e-6f);
        }
        assert(f.vertices[6].position[1]==800); // a respawn cannot streak
    }
    assert(!motion.prepare(a,a));
    b.menu=a.menu=true;
    assert(!motion.prepare(a,b));
    b.menu=a.menu=false;
    b.atlases[1]=b.atlases[0];
    b.draws[4].params.projection[3][2]=0; // unrelated HUD
    assert(!motion.prepare(a,b));
    std::puts("Fairy cores, halos, atlas reordering, particle motion and respawn rejection passed");
}

void policyChecks(){
    // A long run below the nominal game rate must not silently override
    // the player's interpolation setting. Exercise real submit/present pairs.
    for (bool enabled : {false,true}) {
        Presentation stream;
        int generated=0;
        for (int pulse=0;pulse<120*15;++pulse) {
            if (pulse%6==0) {
                auto input=pose(float(pulse/6));
                assert(stream.submit(input,2*(pulse/6)));
            }
            auto sample=stream.next(1000000000ll+pulse*1000000000ll/120,8333333,enabled);
            if (!enabled) assert(!sample.generated);
            if (pulse>=120*12 && sample.generated) ++generated;
        }
        assert(enabled ? generated>=120 : generated==0);
    }
    SceneFade fade;
    auto f=pose(0);
    Draw plate{};
    plate.count=4;plate.first=f.vertices.size();
    plate.params.model[0][0]=400;plate.params.model[0][3]=200;
    plate.params.model[1][1]=240;plate.params.model[1][3]=120;
    plate.params.flags=(f.pixels.size()+1)<<3;
    f.pixels.push_back(0x320);
    f.vertices.resize(plate.first+4);
    for(U i=0;i<4;++i)f.vertices[plate.first+i].color[3]=1;
    auto world=f;
    f.draws.push_back(plate);
    assert(!fade.suppress(f) && fade.suppress(world) && !fade.suppress(f));
    f.vertices.back().color[3]=.96f;
    assert(!fade.suppress(f) && !fade.suppress(world));
    f.vertices.back().color[3]=1;
    assert(!fade.suppress(f) && fade.suppress(world) && fade.suppress(world) && !fade.suppress(world));
    struct Page{
        float f;
        std::optional<U> Read(U){return std::bit_cast<U>(f);}
        void Write(U,U value){f=std::bit_cast<float>(value);}
    } page{2};
    RevealClock c;RevealClock::mode=1;
    c.update(page,1,7,1,1);page.f=3;c.update(page,1,7,2,1);assert(page.f==4);
    c.update(page,1,7,2,1);assert(page.f==4);
    page.f=1;c.update(page,1,8,3,1);assert(page.f==1);
    RevealClock::mode=2;c.update(page,1,8,4,1);assert(page.f==4096);
    RevealClock::mode=0;
    std::puts("Transition cover, sustained 20 Hz interpolation and dialogue clocks passed");
}
void transforms(){
    auto a=pose(0),b=pose(8);
    Interpolator motion;
    assert(motion.prepare(a,b));
    for(float t:{.25f,.5f,.75f}){
        auto& middle=motion.at(t);
        assert(middle.draws[0].params.model[0][3]==8*t);
        assert(middle.draws[1].params.model[0][3]==8);
        assert(std::bit_cast<float>(middle.pixels[cameraIndex+3])==2*t);
    }
    assert(!motion.prepare(a,a) && !motion.prepare(a,pose(8,2)));
    assert(!motion.prepare(a,pose(5000)));
    for(auto* frame:{&a,&b}){
        frame->draws[0].bones=1;
        frame->draws[0].params.flags&=~rigidLightFlag;
        frame->pixels.resize(materialWords+12);
    }
    Matrix quarter{0,-1,0,8,1,0,0,0,0,0,1,0};
    std::memcpy(a.pixels.data()+materialWords,unit.data(),48);
    std::memcpy(b.pixels.data()+materialWords,quarter.data(),48);
    assert(motion.prepare(a,b));
    Matrix result;
    std::memcpy(result.data(),motion.at(.5f).pixels.data()+materialWords,48);
    assert(result[3]==4 && std::abs(result[0]-.70710678f)<1.e-5f);
    assert(std::abs(result[0]*result[0]+result[4]*result[4]-1)<.00001f);
    assert(result[0]==result[5] && result[1]==-result[4]);
    b.pixels.resize(5);
    assert(!motion.prepare(a,b));
}

void cadence(int rate,bool enabled,bool history=false){
    Presentation stream;
    MistField fog;
    MistTrail trail;
    std::vector<unsigned char> pixels(MistField::bytes);
    float pc[32]{};
    int steps=0;
    int submitted=0,extra=0,total=0,prior=-1;
    float position=-1.f;
    for(int pulse=0;pulse<rate*5;++pulse){
        const auto frame=pulse*30/rate;
        if(prior!=frame){
            auto f=pose(float(frame));
            if(history){
                Draw overlay{};
                overlay.params.flags=U(f.pixels.size()+1)<<3;
                f.pixels.resize(f.pixels.size()+11);
                f.pixels.back()=0x8000;
                overlay.screen=1;
                assert(!f.samplesHistory(overlay));
                overlay.screen=0;
                f.draws.push_back(overlay);
                assert(f.samplesHistory());
            }
            float feet[3]={-259.f+5.5f*frame,195,-1679};
            f.mist=trail.step(7,feet,1200+frame*2);
            stream.submit(f,frame*2);
            prior=frame;
            ++submitted;
        }
        const auto result=stream.next(1000000000ll+pulse*1000000000ll/rate,
                                      std::llround(1.e9/rate),enabled);
        if(!result.frame)continue;
        auto value=result.frame->draws[0].params.model[0][3];
        const auto& feet=result.frame->mist;
        assert(feet.actor==7 && std::abs(feet.x-(-259.f+value*5.5f))<.001f);
        if(fog.step(feet,pc,pixels.data()) && value>0){
            assert(fog.stepping && fog.peak>.1f);
            ++steps;
        }
        if(value>3){
            // Exercise the actual two-sample blend the shader receives.
            float peak=0;
            for(int z=-7;z<=7;z++)for(int x=-14;x<=1;x++){
                int k=(z+int(std::round(feet.z/3))-fog.top)*96+x+int(std::round(feet.x/3))-fog.left;
                peak=std::max(peak,std::lerp(float(pixels[4*k]),float(pixels[4*k+1]),pc[30]-1)-128);
            }
            assert(peak>24);
        }
        if(history && !result.generated)assert(value==float(total-extra));
        assert(value>position);
        position=value;
        ++total;
        extra+=result.generated;
    }
    std::printf("%d Hz interpolation %d history %d, %d game frames, %d output, %d generated\n",rate,enabled,history,submitted,total,extra);
    assert(submitted==150 && steps>=147 && steps<=149);
    assert(enabled?std::abs(total-rate*5)<=rate/30+1:total==150);
    // 144 and 165 Hz cross some endpoints between display pulses.
    if(!enabled || history || rate%30==0)assert(total-extra>=149);
    assert(position>=148.f);
}
void smoothMotion(int rate,bool jitter){
    Presentation stream;
    float last=-1,maxError=0;
    int next=0,missing=0,outputs=0;
    for(int pulse=0;pulse<rate*4;++pulse){
        const int due=(next*rate+29)/30;
        if(pulse>=due+(jitter && next>1 && next%3==2)){
            auto frame=pose(float(next));
            stream.submit(frame,2*next);
            ++next;
        }
        // A skipped callback changes the interval estimate. It must not
        // shift the phase of the next evenly spaced samples.
        auto out=stream.next(1000000000ll+pulse*1000000000ll/rate,
                             std::llround(1.e9/rate)*(pulse%17==3?2:1));
        if(!out.frame){missing+=pulse>rate/10;continue;}
        const float x=out.frame->draws.front().params.model[0][3];
        if(last>=0 && pulse>rate/10)maxError=std::max(maxError,std::abs(x-last-30.f/rate));
        last=x;
        ++outputs;
    }
    std::printf("Motion %d Hz late=%d missing=%d max step error=%.6f outputs=%d\n",rate,jitter,missing,maxError,outputs);
    assert(!missing && maxError<.001f);
}
void concurrent(){
    Presentation p;
    constexpr int count=2500;
    std::thread producer([&]{
        for(int i=1;i<=count;++i){
            if(i%173==0)p.invalidate();
            auto f=pose(float(i));
            p.submit(f,i*2);
            if(i%11==0)std::this_thread::yield();
        }
    });
    float last=0;
    for(int64_t pulse=1;last<count;++pulse){
        auto result=p.next(pulse*8333333,8333333);
        if(!result.frame){std::this_thread::yield();continue;}
        assert(result.frame->draws.size()==2);
        auto x=result.frame->draws[0].params.model[0][3];
        assert(x>last && x<=count);
        last=x;
    }
    producer.join();
}
void backlog(){
    Presentation p;
    auto a=pose(0),b=pose(2),c=pose(4);
    p.submit(a,0);
    const auto old=p.next(1,8333333);
    p.submit(b,2);p.submit(c,4);
    auto latest=p.next(66666667,8333333);
    assert(!latest.generated && latest.frame->draws[0].params.model[0][3]==4);
    p.invalidate();
    assert(!p.valid(old.epoch) && !p.next(75000000,8333333).frame);
    auto next=pose(8);
    p.submit(next,6);
    auto fresh=p.next(85000000,8333333);
    assert(fresh.frame && !fresh.generated);
}
}
void dialogueMotion(){
    auto overlay=[](U shift){
        Frame f{};
        f.pixels.resize(25);
        f.pixels[4]=shift?0xff00ff00:0xff0000ff;
        if(shift)f.draws.emplace_back(); // a new draw precedes the text
        Draw d{};
        d.marker=700;
        d.params.flags=2|(1<<3);
        d.params.width=d.params.height=64;
        d.params.texel=preparedTexture|123;
        for(int i=0;i<3;++i)d.params.model[i][i]=1;
        d.params.model[1][3]=float(shift);
        d.count=shift?12:6;
        f.draws.push_back(d);
        f.vertices.resize(d.count);
        for(auto& v:f.vertices){
            v.position[0]=float(shift);
            v.color[3]=shift*.125f;
        }
        return f;
    };
    auto a=overlay(0),b=overlay(8);
    Interpolator plan;
    assert(plan.prepare(a,b));
    for(float t:{.75f,.25f,.5f}){
        const auto& f=plan.at(t);
        assert(f.vertices[0].position[0]==8*t && f.vertices[0].color[3]==t);
        assert(f.vertices[6].position[0]==8 && f.draws.back().params.model[1][3]==8*t);
        if(t==.5f)assert(f.pixels[4]==0xff008080);
    }
    assert(plan.at(1).pixels==b.pixels && a.pixels[4]==0xff0000ff);
    b.vertices[4].uv[1]=1;
    assert(!plan.prepare(a,b)); // unrelated glyph and prompt
    b=overlay(0);b.pixels[4]=0xff00ff00;
    assert(plan.prepare(a,b) && plan.at(.5f).pixels[4]==0xff008080);
    // A shadow and ink share their node, UVs and texture. A world draw
    // disappearing before them must not turn the ink into its own shadow.
    auto layers=[&](float x){
        auto f=overlay(0);
        f.vertices.resize(12);
        auto ink=f.draws.front();
        ink.first=6;
        f.draws.push_back(ink);
        for(int j=0;j<12;++j){
            auto& v=f.vertices[j];
            v.position[0]=x;
            for(float& c:v.color)c=j<6?.15f:1.f;
        }
        return f;
    };
    auto left=layers(0),right=layers(4);
    left.draws.insert(left.draws.begin(),Draw{});
    assert(plan.prepare(left,right));
    for(int pulse=0;pulse<=16;++pulse){
        const auto& pose=plan.at(pulse/16.f);
        assert(pose.vertices[6].color[3]==1 && pose.vertices[6].color[0]==1);
        assert(pose.vertices[0].color[3]==.15f);
        assert(pose.vertices[6].position[0]==pulse*.25f);
    }
    // Never pair a single old shadow with both a new shadow and new ink.
    left.draws.pop_back();
    if(plan.prepare(left,right))assert(plan.at(.25f).vertices[6].color[3]==1);
    puts("Gameplay dialogue, glyph reveal, mixed tint and continue prompt passed");
}
void forestMotion(){
    auto cluster=[](std::initializer_list<float> positions){
        Frame f{};
        Draw d{};
        d.marker=77;d.uiState=22;
        d.params.width=d.params.height=32;
        d.params.texel=preparedTexture|123;
        d.params.projection[3][2]=-1;
        for(int i=0;i<3;++i)d.params.model[i][i]=1;
        for(float x:positions){
            Vertex v{};v.position[0]=x;
            if(!f.vertices.empty()){
                f.vertices.push_back(f.vertices.back());
                f.vertices.push_back(v);
            }
            for(int i=0;i<4;++i)f.vertices.push_back(v);
        }
        d.count=U(f.vertices.size());
        f.draws.push_back(d);
        return f;
    };
    Interpolator motion;
    auto a=cluster({30,100,200,300}),b=cluster({204,104,600});
    assert(motion.prepare(a,b));
    const auto& v=motion.at(.5f).vertices;
    for(U i=0;i<v.size();++i)assert(v[i].position[0]==(i<5?202:i<11?102:600));
    assert(!motion.prepare(b,b));
    puts("Compacted forest strip, depth order, connectors and respawn rejection passed");
}
void wetFloor(){
    struct Ram {
        unsigned char b[65536]{};
        U get(U i)const{U v=0;std::memcpy(&v,b+i,4);return v;}
        void put(U i,U x){std::memcpy(b+i,&x,4);}
        const unsigned char* at(U i,U n)const{return Wide(i)+n<=sizeof b?b+i:nullptr;}
    } ram;
    constexpr U play=16,header=0x1800,boxes=0x1900;
    ram.put(play+0xab0,header);ram.put(play+0xc260,3);
    ram.put(header+0x16,1);ram.put(header+0x28,boxes);
    MistWater::Box pool{-60,20,-60,120,120};
    std::memcpy(ram.b+boxes,&pool,sizeof pool);
    ram.put(boxes+12,3<<13);
    GroundMist f;assert(f.water.capture(ram,play) && f.water.count==1);
    MistWorld world;world.water=f.water;
    world.store(0,0,10);world.store(12,0,10);
    assert(!world.cover(0,0) && world.cover(12,0));
    world.store(0,0,26);assert(world.cover(0,0));
    ram.put(boxes+12,4<<13);assert(f.water.capture(ram,play) && !f.water.count);
    ram.put(boxes+12,0x80000|(63<<13));assert(f.water.capture(ram,play) && !f.water.count);
    ram.put(boxes+12,63<<13);ram.put(boxes+2,5);
    assert(f.water.capture(ram,play) && f.water.count==1 && !(world.water==f.water));
    assert(!f.water.submerged(0,0,10));
    ram.put(header+0x28,65535);assert(!f.water.capture(ram,play));
    puts("Water boundaries, bridge, room masks, inactive volumes, draining and bounds passed");
}
int main(){
    wetFloor();
    dialogueMotion();forestMotion();
    mistGrassCoverageTest();staticMistTest();
    mistAttackTest();groundMist();
    terrainTest();
    bankTest();
    fogHeightTest();
    coverageTest();
    driftingMistTest();
    stirTest();
    instances();rotatingCamera();particles();policyChecks();transforms();backlog();concurrent();
    for(int hz:{60,90,120,144,165}){
        smoothMotion(hz,false);
        if(hz<=120)smoothMotion(hz,true);
        cadence(hz,false);
        cadence(hz,true);
        cadence(hz,true,true);
    }
}
