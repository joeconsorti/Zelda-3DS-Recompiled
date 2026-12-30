// SPDX-License-Identifier: GPL-2.0-or-later
// Run against the read-only US pack, linked with mm_digits and dek_font.
#include "../mm_hd.hpp"
#include "../offline/assets.hpp"
#include "../port/pixels.hpp"
#include <cassert>
#include <cstdio>
#include <fcntl.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <unistd.h>
using namespace saria;
using namespace saria::port;

static Frame input(const Assets& pack,const char* locale){
    Frame f;
    Wide size=0;
    auto path=std::string("layout/US_")+locale+"/Joker.Main.Play.gar";
    auto gar=saria_asset(&pack,path.c_str(),&size);
    assert(gar && size>=32);
    auto word=[&](size_t off){U n;assert(off+4<=size);std::memcpy(&n,gar+off,4);return n;};
    for(unsigned i=0;i<(word(8)>>16);++i){
        size_t at=word(word(20)+4*i);
        if(word(at)!=0x62787463 || word(at+44)!=(256u<<16|512) || word(at+48)!=0x675b)continue;
        size_t payload=at+word(at+20);
        assert(payload+512*256<=size);
        f.pixels.resize(512*256);
        expandPixels(gar+payload,512,256,0x675b,reinterpret_cast<unsigned char*>(f.pixels.data()));
        break;
    }
    assert(!f.pixels.empty());
    auto sprite=[&](int x,int y,int w,int h){
        for(int k:{0,1,2,2,1,3}){
            Vertex v{};
            v.uv[0]=(x+(k%2)*w)/512.f;v.uv[1]=1-(y+(k/2)*h)/256.f;
            f.vertices.push_back(v);
        }
    };
    sprite(8,0,38,38);
    for(int y=0;y<9;++y)for(int x=0;x<(y<2?5:4);++x)sprite(64*x,94+18*y,64,18);
    sprite(48,0,38,38);
    for(int x=0;x<8;++x)sprite(384+16*x,240,16,16);
    sprite(384,238,16,18); // B track with a two-row inset
    for(int y:{0,16,32})sprite(256,y,64,16);
    for(int y:{144,192})sprite(440,y,48,16);
    Draw d{};d.params.width=512;d.params.height=256;d.params.flags=2;d.count=f.vertices.size();
    f.draws.push_back(d);
    return f;
}

int main(int argc,char** argv){
    assert(argc==2);
    int fd=open(argv[1],O_RDONLY);
    struct stat info{};
    assert(fd>=0 && fstat(fd,&info)==0);
    auto data=mmap(nullptr,info.st_size,PROT_READ,MAP_PRIVATE,fd,0);
    Assets pack{};
    assert(data!=MAP_FAILED && saria_open_assets(&pack,data,info.st_size));
    DekText text;
    for(auto lang:{"English","French","Spanish"}){
        auto original=input(pack,lang);
        std::vector<std::shared_ptr<const Atlas>> cache;
        for(unsigned scale:{4,1,0}){
            DekText::scale=scale;
            auto f=original;
            assert(text.apply(f)==52 && f.atlases.size()==51 && f.draws.size()==54);
            if(!cache.empty())assert(cache==f.atlases);
            cache=f.atlases;
            for(unsigned i=0;i<f.draws.size();i++){
                auto& d=f.draws[i];
                assert(d.count==6 && d.first+6<=f.vertices.size());
                if(i==0 || i==39){assert(d.params.width==512 && d.params.texel==0);continue;}
                auto& image=*f.atlases.at(d.params.texel&~atlasTexture);
                assert(image.size()==d.params.width*d.params.height);
                // Some localized tracks have unused, fully transparent cells.
                const auto& v=original.vertices[6*i];
                U x=v.uv[0]*512,y=256-v.uv[1]*256;
                bool visible=false;
                for(unsigned row=y;row<256-original.vertices[6*i+5].uv[1]*256;++row)
                    for(unsigned col=x;col<x+d.params.width/4;++col)
                        visible|=bool(original.pixels[512*row+col]>>24);
                assert(visible==std::any_of(image.begin(),image.end(),[](U p){return p>>24;}));
                assert(f.vertices[d.first].uv[0]==0 && f.vertices[d.first+5].uv[0]==1);
                assert(f.vertices[d.first+5].uv[1]==0);
            }
        }
        original.pixels.front()^=1;
        assert(!text.actionPrompts(original) && original.atlases.empty() && original.draws.size()==1);
        printf("%s action prompts, numbers, auxiliary captions, reuse and fallback passed\n",lang);
    }
    munmap(data,info.st_size);close(fd);
}
