// SPDX-License-Identifier: GPL-2.0-or-later
// Run with the user's local OOT3D prepared directory.
#include "../../offline/assets.hpp"
#include "../models.hpp"
#include <cassert>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <fcntl.h>
#include <sys/mman.h>
#include <unistd.h>
using namespace saria;
int main(int argc,char** argv){
    assert(argc==2);
    const std::filesystem::path root(argv[1]);
    std::ifstream initial(root/"initial.bin",std::ios::binary);
    U base{};
    initial.seekg(0x33dc98-0x100000);
    initial.read(reinterpret_cast<char*>(&base),4);
    char name[64]{};
    initial.seekg(base-0x100000+(0x100000000ull-0xffffff70u)*68);
    initial.read(name,sizeof(name));
    assert(initial && std::string_view(name)=="rom:/actor/object_efc_flash.zar");
    auto path=root/"assets.pack";
    int fd=open(path.c_str(),O_RDONLY);
    assert(fd>=0);
    auto bytes=std::filesystem::file_size(path);
    auto data=mmap(nullptr,bytes,PROT_READ,MAP_PRIVATE,fd,0);
    Assets pack{};
    assert(data!=MAP_FAILED && saria_open_assets(&pack,data,bytes));
    for(std::string prefix:{"","@cmb/","@geo/"}){
        Wide n{},m{};
        auto actual=saria_asset(&pack,(prefix+(name+5)).c_str(),&n);
        auto expected=saria_asset(&pack,(prefix+"actor/zelda_efc_flash.zar").c_str(),&m);
        assert(n && n==m && actual==expected);
        std::printf("0x33dbc0 confirmed %s %llu bytes\n",prefix.c_str(),(unsigned long long)n);
    }
    Wide size{},indexSize{},geometrySize{};
    const auto* archive=saria_asset(&pack,name+5,&size);
    const auto* index=saria_asset(&pack,("@cmb/"+std::string(name+5)).c_str(),&indexSize);
    const auto* geometry=saria_asset(&pack,("@geo/"+std::string(name+5)).c_str(),&geometrySize);
    port::ModelIndex models;
    assert(models.open(archive,size,index,indexSize));
    assert(models.geometry.open(geometry,geometrySize));
    puts("Flash archive model directory and prepared geometry validated");
    Wide n=1;
    assert(!saria_asset(&pack,"actor/object_efc_flash_nonexistent.zar",&n) && !n);
    munmap(data,bytes);close(fd);
}
