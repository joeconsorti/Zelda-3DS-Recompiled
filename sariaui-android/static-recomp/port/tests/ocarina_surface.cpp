// SPDX-License-Identifier: GPL-2.0-or-later
// Host Vulkan regression. Use the same prepared archive and shader tables
// as port/tests/render.cpp. No assets or reference images in the fixture.
#include "../render/device.hpp"
#include "../render/flare.hpp"
#include "../fairy_ocarina.hpp"
#include "oot3d/android_pointer.h"
#include <cassert>
#include <cstdio>
#include <fcntl.h>
#include <unistd.h>
#include <sys/stat.h>
#include <sys/mman.h>

using namespace saria;
using namespace saria::port;

static Frame gift(const Assets& assets){
    Wide bytes,length;
    const auto* file=saria_asset(&assets,"actor/zelda_gi_ocarina_0.zar",&bytes);
    const auto* cmb=saria_asset(&assets,"@cmb/actor/zelda_gi_ocarina_0.zar",&length);
    ModelIndex idx;
    assert(file && cmb && idx.open(file,bytes,cmb,length));
    const auto* geo=saria_asset(&assets,"@geo/actor/zelda_gi_ocarina_0.zar",&length);
    assert(idx.geometry.open(geo,length));
    assert(!std::memcmp(file+idx.get(0).offset+16,"gi_ocarina_0_mo",16));
    Frame f;
    f.sunClock=0x8000;
    for(unsigned i=0;i<5;i++){
        const auto e=idx.geometry.get(i);
        Draw d{};
        d.first=f.vertices.size();d.firstIndex=f.indices.size();d.count=e.count;
        d.mode=SceneMode(SceneModes);d.palette=f.pixels.size()+materialWords;
        d.params.flags=1|materialFlag|rigidLightFlag|((d.palette+1)<<2);
        d.params.width=d.params.height=32;d.sampling=linearFilter;
        MaterialData m{};
        m.program=1;m.fragment=1|(1<<9);m.formats[0]=0x14016757;m.alpha=7;
        m.specular=0x7f7f7f;
        for(int k=0;k<3;k++){
            m.camera[k][k]=m.view[k][k]=d.params.model[k][k]=m.layers[0].matrix[k][k]=1;
            m.lights[1][k]=.66f;m.lights[2][k]=.25f;m.ambient[k]=m.diffuse[k]=1;
        }
        m.lights[0][2]=-1;m.lights[0][3]=1;d.params.model[2][3]=-110;
        auto& p=d.params.projection;
        p[1][0]=-1.6f;p[0][1]=2.68f;p[2][2]=1;p[2][3]=5;p[3][2]=-1;
        f.pixels.resize(d.palette);
        std::memcpy(f.pixels.data()+d.palette-materialWords,&m,sizeof m);
        assert(fairyOcarinaSurface(assets,idx,e,f,d));
        f.draws.push_back(d);
    }
    assert(f.indices.size()==594);
    return f;
}

int main(int argc,char** argv){
    assert(argc==2);
    int fd=open(argv[1],O_RDONLY);
    struct stat st{};
    assert(fd>=0 && !fstat(fd,&st));
    void* mapping=mmap(nullptr,st.st_size,PROT_READ,MAP_PRIVATE,fd,0);
    close(fd);
    Assets assets;
    assert(mapping!=MAP_FAILED && saria_open_assets(&assets,mapping,st.st_size));
    {
        Device gpu;
        gpu.view=Device::View::Game;
        gpu.features=Device::Shadows;
        assert(gpu.init(nullptr,UINT32_MAX,true));
        gpu.bindPack(assets);
        auto f=gift(assets);
        for(bool instrument:{false,true}){
            f.menu=instrument;
            f.menuId=instrument?U(OOT3D::AndroidPointer::Menu::Ocarina):0;
            for(auto point:{12u+(15u<<16),200u+(120u<<16)}){
                f.flarePoint=point;
                assert(gpu.render(f) && gpu.render(f));
                assert((flare::visibleAt.load()==point)==((point&65535)==12));
            }
            unsigned gold=0,green=0;
            auto rgba=gpu.pixels();
            for(U i=0;i<Device::width*Device::height;i++,rgba+=4){
                gold+=rgba[0]>100 && rgba[1]>80 && rgba[0]>rgba[2]+25;
                green+=rgba[1]>rgba[0]+30 && rgba[1]>rgba[2]+15;
            }
            assert(gold>1000 && green>10);
        }
        std::puts("PASS Fairy Ocarina color and open/blocked depth in both camera modes");
    }
    munmap(mapping,st.st_size);
}
