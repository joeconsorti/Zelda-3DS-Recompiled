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
static void testShuffle(bool moon){
    // A directory with one room, six eligible chests and one protected reward.
    const std::string path=moon?"scenes/test_info.zsi":"scene/test_info.zsi";
    Bytes data(256);
    auto put=[&](unsigned at,unsigned value){std::memcpy(data.data()+at,&value,4);};
    put(16,40);put(20,path.size());put(24,96);put(32,160);
    std::memcpy(data.data()+40,path.data(),path.size());
    auto base=data.data()+96;
    std::memcpy(base,moon?"ZSI\11":"ZSI\1",4);
    base[16]=1;base[17]=7;base[20]=16;base[24]=0x14;
    for(unsigned i=0;i<7;++i){
        auto actor=base+32+i*16;
        actor[0]=moon?6:10;
        unsigned id=i==6?0x11:moon?i+1:0x49+i;
        auto params=0xa000u|(id<<5)|i;
        actor[14]=params&255;actor[15]=params>>8;
    }
    auto original=data;
    Assets pack{data.data(),1,data.size()};
    ChestShuffle s;
    s.init(pack,moon,12345);
    assert(s.eligibleCount==6 && s.changed>0);
    Bytes a(base,base+160),b=a;
    s.apply(a.data(),base,base,0,a.size());
    std::array<unsigned,128> before{},after{};
    for(unsigned i=0;i<7;i++){
        unsigned p=32+i*16+14;
        auto params=[&](const unsigned char* d){return d[p]+(d[p+1]<<8);};
        assert((params(a.data())&~0xfe0)==(params(base)&~0xfe0));
        ++before[(params(base)>>5)&127];++after[(params(a.data())>>5)&127];
        if(i==6)assert(params(base)==params(a.data()));
    }
    assert(before==after);
    s.apply(b.data(),base,b.data(),0,b.size());
    assert(!std::memcmp(base,b.data(),b.size()));
    s.init(pack,moon,12345);
    for(unsigned j=0;j<b.size();j++)s.apply(&b[j],base,base,j,1);
    assert(a==b && data==original);
    s.init(pack,moon,0);
    assert(!s.contains(base) && s.changed==0 && s.eligibleCount==0);
    base[17]=255;
    s.init(pack,moon,12345);
    assert(!s.contains(base));
}
int main(int argc,char** argv){
    assert(argc==2);
    const bool moon=std::string(argv[1])=="mm";
    testShuffle(moon);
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
