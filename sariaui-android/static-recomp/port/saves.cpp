// SPDX-License-Identifier: GPL-2.0-or-later
#include "saves.hpp"
#include <cerrno>
#include <cstring>
#include <cstdio>
#include <fcntl.h>
#include <unistd.h>
#include <sys/stat.h>
namespace saria::port {
namespace {
// OoT3D stores a little-endian CRC16 in the last word. Include the
// four zero bytes occupied by that word when calculating the CRC.
bool validSlot(const unsigned char* data,size_t size){
    if(size!=5340 || !data)return false;
    unsigned crc=0;
    for(size_t i=0;i<size;++i){
        if(i<size-4)crc^=data[i];
        for(unsigned bit=0;bit<8;++bit)crc=(crc>>1)^((crc&1)?0xa001:0);
    }
    return crc==(data[size-4]|unsigned(data[size-3])<<8) && !data[size-2] && !data[size-1];
}
uint32_t tag(const void* src,size_t n){
    auto* data=static_cast<const unsigned char*>(src);
    uint32_t h=2166136261u;
    for(size_t i=0;i<n;++i)h=(h^data[i])*16777619u;
    return h;
}
const char* filename(std::string_view path) {
    for(const char* p:{"data:/save00.bin","data:/save01.bin","data:/save02.bin",
                       "data:/save03.bin","data:/save04.bin","data:/save05.bin","data:/system.dat"})
        if(p==path)return p+6;
    return nullptr;
}
}
Saves::~Saves(){if(dir>=0)close(dir);}
bool Saves::openDirectory(const char* root) {
    if(dir>=0 || !root)return false;
    dir=open(root,O_DIRECTORY|O_NOFOLLOW|O_RDONLY|O_CLOEXEC);
    return dir>=0;
}
Saves::Result Saves::read(std::string_view path,std::vector<unsigned char>& out) const {
    return readNamed(filename(path),out);
}
Saves::Result Saves::readRecoverable(std::string_view path,std::vector<unsigned char>& out)const{
    auto name=filename(path);
    const auto rc=readNamed(name,out);
    if(rc!=success || std::strncmp(name,"save",4) || out.size()!=5340 || validSlot(out.data(),out.size()))return rc;
    char key[]=".recover0.0";
    key[8]=name[5];
    for(char generation:{'0','1'}){
        key[10]=generation;
        std::vector<unsigned char> copy;
        if(readNamed(key,copy)==success && validSlot(copy.data(),copy.size())){
            out.swap(copy);++recovered;break;
        }
    }
    return rc;
}
Saves::Result Saves::readNamed(const char* name,std::vector<unsigned char>& out)const{
    out.clear();
    if(!name || dir<0)return error;
    int fd=openat(dir,name,O_RDONLY|O_NOFOLLOW|O_CLOEXEC|O_NONBLOCK);
    if(fd<0)return errno==ENOENT?missing:error;
    struct stat st{};
    bool ok=fstat(fd,&st)==0 && S_ISREG(st.st_mode) && st.st_size>0 && size_t(st.st_size)<=maxSize;
    if(ok){
        out.resize(st.st_size);
        for(size_t done=0;done<out.size();){
            auto n=::read(fd,out.data()+done,out.size()-done);
            if(n<0 && errno==EINTR)continue;
            if(n<=0){ok=false;break;}
            done+=n;
        }
    }
    close(fd);
    if(!ok)out.clear();
    return ok?success:error;
}
Saves::Position Saves::position(unsigned slot,const unsigned char* data)const{
    static_assert(sizeof(Position)==48);
    if(slot>=6 || !resumeHere.load() || !validSlot(data,5340))return {};
    char key[]=".return0";key[7]=char('0'+slot);
    std::vector<unsigned char> bytes;
    if(readNamed(key,bytes)!=success || bytes.size()!=sizeof(Position))return {};
    Position p;
    std::memcpy(&p,bytes.data(),sizeof p);
    if(!p.valid() || p.slot!=slot || p.fileTag!=tag(data,5340) ||
       p.checksum!=tag(&p,sizeof(p)-4))return {};
    return p;
}
Saves::Result Saves::write(std::string_view path,const void* data,size_t size) const {
    auto name=filename(path);
    const auto rc=writeNamed(name,data,size);
    if(rc==success && !std::strncmp(name,"save",4) && validSlot(static_cast<const unsigned char*>(data),size)){
        char side[]=".return0";side[7]=name[5];
        auto pos=location;
        if(resumeHere.load() && pos.valid() && pos.slot==unsigned(name[5]-'0')){
            pos.fileTag=tag(data,size);
            pos.checksum=tag(&pos,sizeof(pos)-4);
            if(writeNamed(side,&pos,sizeof(pos))!=success)++backupErrors;
        }else if(unlinkat(dir,side,0)!=0 && errno!=ENOENT)++backupErrors;
        char key[]=".recover0.0";key[8]=name[5];
        std::vector<unsigned char> copy;
        if(readNamed(key,copy)==success && validSlot(copy.data(),copy.size())){
            if(!std::memcmp(copy.data(),data,size))return rc;
            key[10]='1';
            if(writeNamed(key,copy.data(),copy.size())!=success)++backupErrors;
            key[10]='0';
        }
        if(writeNamed(key,data,size)!=success)++backupErrors;
    }
    return rc;
}
Saves::Result Saves::writeNamed(const char* name,const void* data,size_t size)const{
    if(!name || dir<0 || !data || !size || size>maxSize)return error;
    // Only the game thread writes. Remove a stale staging file after a crash.
    constexpr auto staging=".saria-save.tmp";
    if(unlinkat(dir,staging,0)!=0 && errno!=ENOENT)return error;
    int fd=openat(dir,staging,O_WRONLY|O_EXCL|O_CREAT|O_NOFOLLOW|O_CLOEXEC,0600);
    if(fd<0)return error;
    size_t done=0;
    while(done<size){
        auto n=::write(fd,static_cast<const unsigned char*>(data)+done,size-done);
        if(n<0 && errno==EINTR)continue;
        if(n<=0)break;
        done+=n;
    }
    bool ok=done==size && fsync(fd)==0;
    if(close(fd)!=0 || !ok || renameat(dir,staging,dir,name)!=0){
        unlinkat(dir,staging,0);
        return error;
    }
    return fsync(dir)==0?success:error;
}
Saves::Result Saves::erase(std::string_view path) const {
    auto name=filename(path);
    if(!name || dir<0)return error;
    if(unlinkat(dir,name,0)!=0)return errno==ENOENT?missing:error;
    if(!std::strncmp(name,"save",4)){
        char key[]=".recover0.0";key[8]=name[5];
        char side[]=".return0";side[7]=name[5];
        if(unlinkat(dir,side,0)!=0 && errno!=ENOENT)++backupErrors;
        for(char generation:{'0','1'}){
            key[10]=generation;
            if(unlinkat(dir,key,0)!=0 && errno!=ENOENT)++backupErrors;
        }
    }
    return fsync(dir)==0?success:error;
}
}
