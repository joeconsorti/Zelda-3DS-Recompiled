// SPDX-License-Identifier: GPL-2.0-or-later
#include "saves.hpp"
#ifdef TERMINA_SESSION
#include "../mm_classic.hpp"
#endif
#include <cerrno>
#include <cstring>
#include <cstdio>
#include <fcntl.h>
#include <unistd.h>
#include <sys/stat.h>
namespace saria::port {
namespace {
const char* filename(std::string_view path,bool joker) {
    if(joker){
        for(const char* p:{"data:/save0.bin","data:/save1.bin","data:/save2.bin"})
            if(path==p)return p+6;
        return nullptr;
    }
    for(const char* p:{"data:/save00.bin","data:/save01.bin","data:/save02.bin",
                       "data:/save03.bin","data:/save04.bin","data:/save05.bin","data:/system.dat"})
        if(p==path)return p+6;
    return nullptr;
}
}
Saves::~Saves(){if(dir>=0)close(dir);}
bool Saves::openDirectory(const char* root,bool mm) {
    if(dir>=0 || !root)return false;
    dir=open(root,O_DIRECTORY|O_NOFOLLOW|O_RDONLY|O_CLOEXEC);
    if(dir>=0)joker=mm;
    return dir>=0;
}
Saves::Result Saves::read(std::string_view path,std::vector<unsigned char>& out) const {
    return readNamed(filename(path,joker),out);
}
// Only guest load requests may fall back. Save verification and ClassicStore
// comparisons must always observe the exact contents of the primary file.
Saves::Result Saves::readRecoverable(std::string_view path,std::vector<unsigned char>& out) const {
    const auto name=filename(path,joker);
    const auto rc=readNamed(name,out);
#ifdef TERMINA_SESSION
    // Never resurrect a missing slot or silently rewrite the original.
    // Restrict restoration to a recognizable MM file with a failed CRC.
    if(joker && rc==success && out.size()==ClassicStore::size &&
       out[0]=='M' && out[1]=='J' && out[2]=='R' && out[3]==8 && !ClassicStore::valid(out)){
        std::vector<unsigned char> cached;
        for(char generation:{'0','1'}){
            char key[]=".recover0.0";
            key[8]=name[4];key[10]=generation;
            if(readNamed(key,cached)==success && ClassicStore::valid(cached)){
                out.swap(cached);++recovered;break;
            }
        }
    }
#endif
    return rc;
}
Saves::Result Saves::readNamed(const char* name,std::vector<unsigned char>& out) const {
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
Saves::Result Saves::write(std::string_view path,const void* data,size_t size) const {
    const auto name=filename(path,joker);
    const auto rc=writeNamed(name,data,size);
#ifdef TERMINA_SESSION
    if(joker && rc==success && ClassicStore::valid({static_cast<const unsigned char*>(data),size})){
        char recent[]=".recover0.0",prior[]=".recover0.1";
        recent[8]=prior[8]=name[4];
        std::vector<unsigned char> cached;
        if(readNamed(recent,cached)==success && ClassicStore::valid(cached)){
            if(!std::memcmp(cached.data(),data,size))return rc;
            if(writeNamed(prior,cached.data(),cached.size())!=success)++backupErrors;
        }
        if(writeNamed(recent,data,size)!=success)++backupErrors;
    }
#endif
    return rc;
}
Saves::Result Saves::writeNamed(const char* name,const void* data,size_t size) const {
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
    const auto name=filename(path,joker);
    const auto rc=eraseNamed(name);
#ifdef TERMINA_SESSION
    // Leave recovery data intact if the primary could not be removed.
    // A new character in this slot must not inherit a suspended cycle.
    if(joker && rc==success){
        if(eraseNamed(ClassicStore::names[name[4]-'0'])==error)++backupErrors;
        char key[]=".recover0.0";key[8]=name[4];
        for(char generation:{'0','1'}){
            key[10]=generation;
            if(eraseNamed(key)==error)++backupErrors;
        }
    }
#endif
    return rc;
}
Saves::Result Saves::eraseNamed(const char* name) const {
    if(!name || dir<0)return error;
    if(unlinkat(dir,name,0)!=0)return errno==ENOENT?missing:error;
    return fsync(dir)==0?success:error;
}
}
