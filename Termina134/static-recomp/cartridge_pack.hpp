// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include "offline/assets.hpp"
#include <fcntl.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <unistd.h>
namespace saria::port {
class CartridgePack {
    Assets index{};
public:
    CartridgePack()=default;
    CartridgePack(const CartridgePack&)=delete;
    ~CartridgePack(){if(index.data)munmap(const_cast<unsigned char*>(index.data),index.bytes);}
    bool open(const char* path){
        if(index.data)return false;
        int fd=::open(path,O_RDONLY|O_CLOEXEC);
        if(fd<0)return false;
        struct stat info{};
        bool ok=!fstat(fd,&info) && S_ISREG(info.st_mode) && info.st_size>=16 && info.st_size<=1LL<<32;
        auto p=ok?mmap(nullptr,info.st_size,PROT_READ,MAP_PRIVATE,fd,0):MAP_FAILED;
        close(fd);
        if(p==MAP_FAILED)return false;
        if(saria_open_assets(&index,p,info.st_size))return true;
        munmap(p,info.st_size);
        return false;
    }
    const unsigned char* find(const char* key,Wide& size)const{
        size=0;
        return index.data?saria_asset(&index,key,&size):nullptr;
    }
    Assets view()const{return index;}
    U count()const{return index.count;}
};
}
