// SPDX-License-Identifier: GPL-2.0-or-later
// Only reads the private, prepared scene. A private mapping lets the last
// assertion simulate one stale texture without modifying the source data.
#include "../port/render/meadow.hpp"
#include <cassert>
#include <cstdio>
#include <fcntl.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <unistd.h>
using namespace saria;
using namespace saria::port;

int main(int argc,char** argv){
    assert(argc==2);
    int fd=open(argv[1],O_RDONLY);
    struct stat st{};
    assert(fd>=0 && !fstat(fd,&st) && st.st_size>=32);
    auto bytes=static_cast<size_t>(st.st_size);
    auto* pixels=static_cast<unsigned char*>(mmap(nullptr,bytes,PROT_READ|PROT_WRITE,MAP_PRIVATE,fd,0));
    close(fd);
    assert(pixels!=MAP_FAILED && !memcmp(pixels,"MM10GPU1",8));
    const Assets scene{pixels,0,bytes};
    Meadow meadow;
    meadow.load(scene);
    struct Entry {U offset,w,h;Wide signature;U rule;bool mixed,shore;};
    constexpr Entry all[]={
#include "mm_meadow.inc"
    };
    unsigned roots=0;
    U changed=0;
    for(auto p:all){
        U key=preparedTexture|(p.offset/4);
        if(!p.rule){
            assert(meadow.fairyWing==key && meadow.wingIndices==24);
            continue;
        }
        const auto& source=meadow.sources.at(key);
        assert(source.rule==p.rule && source.shore==p.shore && source.mixed==p.mixed);
        assert(source.opening==(p.offset==26273760));
        unsigned accepted=0;
        double total=0;
        for(U y=0;y<p.h;++y)for(U x=0;x<p.w;++x){
            const auto* rgba=pixels+p.offset+4*(x+y*p.w);
            auto weight=source.coverage((x+.5f)/p.w,(y+.5f)/p.h,rgba);
            assert(std::isfinite(weight) && weight>=0 && weight<=1);
            total+=weight;
            if(p.mixed && !source.opening && (rgba[1]<=rgba[0]+3 || rgba[1]<=rgba[2]))assert(!weight);
            if(weight>.2f)++accepted;
        }
        printf("Ground %u eligible=%u total=%u mixed=%d\n",p.offset,accepted,p.w*p.h,p.mixed);
        assert(accepted && (!p.mixed || accepted<p.w*p.h));
        if(source.opening){
            assert(total>.35*p.w*p.h && total<.6*p.w*p.h);
            namespace Math=OOT3D::Interpolation::Math;
            using Units=Meadow::Source::Units;
            constexpr Units identity{1,1,1};
            for(const auto units:{Units{.1f,.1f,.1f},Units{.075f,.1f,.3f}}){
                for(double camera:{-630.,345.,1250.}){
                    // Rotate around Y so an accidental row-wise test fails.
                    auto model=Math::Identity();
                    model[0][0]=.6; model[0][2]=.8;
                    model[2][0]=-.8; model[2][2]=.6;
                    model[0][3]=-.8*camera; model[2][3]=-.6*camera;
                    for(int r=0;r<3;++r)for(int c=0;c<3;++c)
                        model[r][c]*=units[c];
                    auto original=model;
                    const auto scale=source.terrainUnits(model);
                    assert(scale==units);
                    const auto eye=Math::InverseRigid(model);
                    assert(std::abs(eye[0][3])<.001 && std::abs(eye[2][3]-camera)<.001);
                    for(int r=0;r<3;++r){
                        assert(model[r][3]==original[r][3]);
                        for(int c=0;c<3;++c)
                            assert(std::abs(model[r][c]*scale[c]-original[r][c])<1e-7);
                    }
                    assert(source.terrainUnits(model)==identity);
                }
            }
            auto other=Math::Identity();
            other[0][0]=.075;other[1][1]=.1;other[2][2]=.2;
            const auto unchanged=other;
            assert(source.terrainUnits(other)==identity && other==unchanged);
        }
        ++roots;
        changed=p.offset;
    }
    assert(roots+1==std::size(all) && meadow.sources.size()==roots && meadow.fairyWing);
    // Replay a known upright terrain quad through the production mask path.
    // The visibility grid must work with blade rendering disabled.
    auto coverage=[&](U offset,U w,U h,float elevation=0.f){
        Frame f;
        auto mesh=std::make_shared<Geometry>();
        mesh->indices={0,1,2,2,3,0};
        for(auto pair: {std::pair{0.f,0.f},{1.f,0.f},{1.f,1.f},{0.f,1.f}}){
            auto& v=mesh->vertices.emplace_back();
            v.position[1]=elevation;
            v.position[0]=240*pair.first-120;v.position[2]=240*pair.second-120;
            v.uv[0]=pair.first;v.uv[1]=pair.second;
        }
        f.meshes.push_back(mesh);
        auto& d=f.draws.emplace_back();
        d.mesh=1;d.count=6;d.vertexCount=4;
        d.params.flags=materialFlag|1|((materialWords+1)<<2);
        d.params.texel=preparedTexture|(offset/4);
        d.params.width=w;d.params.height=h;d.params.projection[3][2]=-1;
        MaterialData m{};
        for(int i=0;i<3;i++)m.camera[i][i]=d.params.model[i][i]=1;
        m.layers[0].matrix[0][0]=m.layers[0].matrix[1][1]=1;
        f.pixels.resize(materialWords);
        std::memcpy(f.pixels.data(),&m,sizeof(m));
        std::vector<unsigned char> data(MistField::bytes);
        MistTerrain terrain(data.data(),GroundMist{1},m.camera,1,210);
        meadow.prepare(f,scene,0,false,1,1,1,0,false,&terrain);
        unsigned covered=0;
        for(int k=0;k<MistField::count;k++)covered+=data[4*k+3]>0;
        assert((covered!=0)==terrain.visible);
        return covered;
    };
    assert(meadow.fogFloors.size()==14);
    assert(coverage(102156792,128,128)>1500); // snow
    assert(coverage(165976668,128,128,6.f)>1500); // exposed swamp soil
    assert(!coverage(165976668,128,128)); // waterline
    assert(!coverage(165976668,128,128,-6.f)); // submerged
    assert(coverage(26273760,256,256)>1500); // forest path
    assert(!coverage(344978584,128,128)); // stone
    assert(!coverage(345064600,256,128)); // wood / masonry
    pixels[102156792]^=1;
    meadow.load(scene);
    assert(!coverage(102156792,128,128)); // changed snow mip
    puts("Checked fog on snow, swamp soil, stone, wood and stale material");
    pixels[changed]^=1;
    meadow.load(scene);
    assert(meadow.sources.size()==roots-1 && !meadow.sources.contains(preparedTexture|(changed/4)));
    assert(!munmap(pixels,bytes));
    printf("Checked %u ground materials, prologue camera, fairy pass and stale texture exclusion\n",roots);
}
