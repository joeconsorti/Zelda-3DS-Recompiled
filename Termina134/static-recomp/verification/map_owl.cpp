// SPDX-License-Identifier: GPL-2.0-or-later
// Host test with the player's installed read-only pack. No texture output.
#include "../mm_map_owl.hpp"
#include <cassert>
#include <vector>
#include <fcntl.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <unistd.h>
using namespace saria;
using namespace saria::port;
int main(int argc,char** argv){
    assert(argc==2);
    int fd=open(argv[1],O_RDONLY);
    struct stat info{};
    assert(fd>=0 && fstat(fd,&info)==0);
    auto data=mmap(nullptr,info.st_size,PROT_READ,MAP_PRIVATE,fd,0);
    Assets pack{};
    assert(data!=MAP_FAILED && saria_open_assets(&pack,data,info.st_size));
    MapOwl::Pixels icon{},other{};
    assert(MapOwl::load(pack,1,icon));
    for(auto lang:{2,5}){
        assert(MapOwl::load(pack,lang,other));
        assert(icon==other);
    }
    assert((U(icon[0])>>24)==0 && (U(icon[10+20*8])>>24)>128);
    // Independently decode the complete sheet and compare every texel.
    Wide n{};
    auto gar=saria_asset(&pack,"layout/US_English/Joker.Main.Play.SubMenu.gar",&n);
    assert(gar && n>32);
    for(auto cut:{0u,16u,31u,32u,100u,U(n-1)})
        assert(!MapOwl::decode({gar,cut},other));
    auto at=[&](size_t off){U v;std::memcpy(&v,gar+off,4);return v;};
    size_t sheet=n;
    // Find by file name, regardless of the ordering in a revision.
    for(U i=0;i<at(8)>>16;++i)
        if(!strcmp(reinterpret_cast<const char*>(gar+at(at(16)+12*i+8)),"world_map_base00.ctxb"))
            sheet=at(at(20)+i*4);
    assert(sheet+72+512*256<=n);
    std::vector<unsigned char> full(512*256*4);
    expandPixels(gar+sheet+72,512,256,0x675b,full.data());
    for(U y=0;y<16;++y)for(U x=0;x<20;++x){
        auto* p=full.data()+4*((176+y)*512+440+x);
        assert(U(icon[20*y+x])==((U(p[3])<<24)|(U(p[0])<<16)|(U(p[1])<<8)|p[2]));
    }
    munmap(data,info.st_size);
    close(fd);
}
