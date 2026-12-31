// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include "chest_shuffle.h"
#include <cstdint>
#include <algorithm>
#include <dirent.h>
#include <sys/stat.h>
#include <vector>
#include <cstdio>
#include <cstring>
#include <fcntl.h>
#include <string>
#include <sys/mman.h>
#include <unistd.h>
#include <unordered_map>

namespace saria::port {
// One immutable, title-specific overlay per session. The platform owns
// the mapping until the presenter and all guest workers have stopped.
class ModPack {
    using Byte=unsigned char;
    using Word=std::uint32_t;
    struct Region {void* data; size_t length;};
    std::vector<Region> mapped;
    size_t length{};
    std::unordered_map<const Byte*,const Byte*> files;
    static Word signature(const Byte* src,size_t bytes){
        Word h=2166136261u;
        for(size_t i=0;i<bytes && i<64;++i)h=(h^src[i])*16777619u;
        return h;
    }
public:
    ChestShuffle shuffle;
    struct Texture {
        Word w,h,scale,bytes;
        const Byte* pixels;
    };
    std::unordered_map<Word,Texture> textures;
    ModPack()=default;
    ModPack(const ModPack&)=delete;
    ~ModPack(){for(auto m:mapped)munmap(m.data,m.length);}
    const Byte* lookup(const Byte* base)const{
        if(files.empty())return base;
        auto it=files.find(base);
        return it==files.end()?base:it->second;
    }
    // A path is a key into the verified pack, never a host filesystem path.
    template<class Assets>
    bool parse(const Byte* begin,size_t size,const Assets& rom,const Assets& scene,bool moon){
        if(size<16 || size>1073741824 || std::memcmp(begin,moon?"ZMOD1MM3":"ZMOD1OOT",8))return false;
        Word count,declared;
        std::memcpy(&count,begin+8,4);
        std::memcpy(&declared,begin+12,4);
        if(!count || count>32768 || declared!=size)return false;
        decltype(textures) images;
        decltype(files) replacements;
        size_t pos=16;
        for(Word i=0;i<count;++i){
            Word r[7];
            if(size-pos<sizeof(r))return false;
            std::memcpy(r,begin+pos,sizeof(r));pos+=sizeof(r);
            auto [n,at,w,h,scale,check,bytes]=r;
            if(n>512 || n>size-pos || !bytes || bytes>size-pos-n)return false;
            auto payload=begin+pos+n;
            if(n){
                std::string key(reinterpret_cast<const char*>(begin+pos),n);
                if(w || h || scale || at || bytes>64*1024*1024 || key.front()=='@' ||
                   key.front()=='/' || key.find('\0')!=key.npos ||
                   key.find("..")!=key.npos || key.find_first_of(":\\")!=key.npos ||
                   !(key.ends_with(".gmsg") || key.ends_with(".ctxb") || key.ends_with(".zsi") ||
                     key.ends_with(".zar") || key.ends_with(".gar") || key.ends_with(".lzs") ||
                     key.ends_with(".ptxb") || key.ends_with(".qly")))return false;
                std::uint64_t len{};
                const Byte* original=saria_asset(&rom,key.c_str(),&len);
                if(!original || len!=bytes || signature(original,len)!=check ||
                   !replacements.emplace(original,payload).second)return false;
            }else{
                if(!w || !h || w>1024 || h>1024 || (at&3) ||
                   (scale!=1 && scale!=2 && scale!=4 && scale!=8) ||
                   w*scale>2048 || h*scale>2048 || !scene.data ||
                   std::uint64_t(at)+4*w*h>scene.bytes ||
                   signature(scene.data+at,4*w*h)!=check)return false;
                Word total=0;
                for(Word j=0;j<4;++j)total+=4*((w*scale)>>j)*((h*scale)>>j);
                if(bytes!=total || !images.emplace(at/4,Texture{w,h,scale,bytes,payload}).second)
                    return false;
            }
            pos+=n+bytes;
        }
        if(pos!=size)return false;
        for(auto& [id,image]:images)textures.insert_or_assign(id,image);
        for(auto& [base,bytes]:replacements)files.insert_or_assign(base,bytes);
        return true;
    }
    template<class Assets>
    bool load(const std::string& path,const Assets& rom,const Assets& scene,bool moon){
#ifdef _WIN32
        int fd=_open(path.c_str(),O_RDONLY|O_BINARY);
        if(fd<0)return false;
        auto size=_filelengthi64(fd);
#else
        int fd=::open(path.c_str(),O_RDONLY|O_CLOEXEC|O_NOFOLLOW|O_NONBLOCK);
        if(fd<0)return false;
        struct stat st{};
        auto size=!fstat(fd,&st) && S_ISREG(st.st_mode)?st.st_size:0;
#endif
        auto p=size>=16 && size<=1073741824 && length+size<=(96ull<<30)?mmap(nullptr,size,PROT_READ,MAP_PRIVATE,fd,0):MAP_FAILED;
        close(fd);
        if(p==MAP_FAILED)return false;
        if(!parse(static_cast<const Byte*>(p),size,rom,scene,moon)){
            munmap(p,size);
            return false;
        }
        mapped.push_back({p,size_t(size)});
        length+=size;
        return true;
    }
    template<class Assets>
    void mount(const char* dir,const Assets& rom,const Assets& scene,bool moon){
#ifdef _WIN32
        std::string folder=std::string(dir)+"/../textures";
#else
        std::string folder=std::string(dir)+"/textures";
#endif
        auto* list=opendir(folder.c_str());
        if(!list)return;
        std::vector<std::string> names;
        while(auto* file=readdir(list)){
            std::string name=file->d_name;
            if(name.empty() || name.front()=='.' || !name.ends_with(".zmod"))continue;
            names.push_back(name);
        }
        closedir(list);
        if(names.empty())return;
        std::sort(names.begin(),names.end());
        for(const auto& name:names){
            if(!load(folder+"/"+name,rom,scene,moon))
                std::fprintf(stderr,"Skipping incompatible or invalid pack: %s\n",name.c_str());
        }
        std::fprintf(stderr,"Mounted %zu packs: %zu textures, %zu files\n",mapped.size(),textures.size(),files.size());
    }
};
}
