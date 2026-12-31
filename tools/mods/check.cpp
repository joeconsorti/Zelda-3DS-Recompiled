// SPDX-License-Identifier: GPL-2.0-or-later
// Exercise the actual loader and the per-frame GPU relocation with synthetic assets.
#include "offline/assets.hpp"
#include "port/frame.hpp"
#include "oot3d/mod_textures.h"
#include <cassert>
#include <fstream>
#include <iterator>
using namespace saria;
using namespace saria::port;
using Bytes=std::vector<unsigned char>;
Bytes read(const char* path){
    std::ifstream in(path,std::ios::binary);
    assert(in);
    return Bytes(std::istreambuf_iterator<char>(in),{});
}
int main(int argc,char** argv){
    assert(argc==2);
    const bool moon=std::string(argv[1])=="mm";
    const auto data=read("rom"), sceneData=read("scene");
    Assets rom{}, scene{sceneData.data(),0,sceneData.size()};
    assert(saria_open_assets(&rom,data.data(),data.size()));
    Wide size{};
    const auto* asset=saria_asset(&rom,"layout/test.ctxb",&size);
    assert(asset && size==64);
    ModPack mods;
    assert(mods.lookup(asset)==asset);
    auto pack=read("textures/a.zmod");
    assert(!mods.parse(pack.data(),pack.size(),rom,scene,!moon));
    auto damaged=pack;
    // Fail the last entry after parsing the first without partially applying it.
    damaged[damaged.size()-5440-8]^=1;
    assert(!mods.parse(damaged.data(),damaged.size(),rom,scene,moon));
    assert(mods.lookup(asset)==asset && mods.textures.empty());
    damaged=pack;
    damaged[44]='.';
    damaged[45]='.';
    assert(!mods.parse(damaged.data(),damaged.size(),rom,scene,moon));
    for(size_t i=0;i<pack.size();++i){
        U length=U(i);
        std::memcpy(pack.data()+12,&length,4);
        assert(!mods.parse(pack.data(),length,rom,scene,moon));
    }
    mods.mount(".",rom,scene,moon);
    assert(mods.textures.size()==1);
    assert(mods.lookup(asset)[34]==77 && asset[34]==0);
    auto image=(moon?32:16384)/4u;
    const auto& t=mods.textures.at(image);
    assert(t.w==8 && t.h==8 && t.scale==4 && t.bytes==5440);
    for(U i=0;i<t.bytes;i+=4)assert(t.pixels[i]==55 && t.pixels[i+3]==255);
    ModTextures hd;
    hd.bind(&mods);
    std::unordered_map<U,U> required;
    Wide total=100;
    U id=image|preparedTexture;
    hd.request(id,8,8,total,5539,required);
    hd.request(id,16,8,total,5540,required);
    hd.request(image,8,8,total,5540,required);
    assert(total==100 && required.empty());
    hd.request(id,8,8,total,5540,required);
    hd.request(id,8,8,total,99999,required);
    assert(total==5540 && required.at(image)==5440);
    struct Location{U word;};
    hd.resolve(std::unordered_map<U,Location>{{image,{1024}}});
    Draw draw{};
    draw.params.texel=id;
    draw.params.width=draw.params.height=8;
    auto push=draw.params;
    assert(!hd.primary(push));
    push.flags=draw.params.flags=materialFlag;
    push.width|=linearFilter<<16;
    assert(hd.primary(push) && push.texel==1024 && push.height==32);
    assert(push.width==(32|(linearFilter<<16)));
    U input[8]={id,8,8,linearFilter};
    U gpu[8]{};
    for(U i=0;i<3;++i){
        assert(hd.layer(draw,i,input,reinterpret_cast<unsigned char*>(gpu),0,4));
        assert(gpu[0]==1024 && gpu[1]==32 && gpu[2]==32 && gpu[3]==linearFilter);
        assert(gpu[4]==2048 && gpu[5]==336 && gpu[6]==259);
    }
    assert(input[0]==id && draw.params.texel==id);
    hd.bind(nullptr);
    assert(!hd.primary(draw.params));
}
