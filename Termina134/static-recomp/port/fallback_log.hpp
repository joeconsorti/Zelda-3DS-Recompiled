// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include "../runtime.hpp"
#include <array>
#include <map>
#include <span>
#include <cerrno>
#include <fcntl.h>
#include <unistd.h>

namespace saria::port {
// One writer on the guest thread. A completed pwrite survives process death.
// Immutable columns are written once. An export can ignore an incomplete tail.
class FallbackLog {
    using Key=std::array<U,6>;
    struct Row {off_t offset; Wide hits;};
    std::map<Key,Row> rows;
    int fd=-1;
    bool writeAt(const void* src,size_t len,off_t off) noexcept {
        auto p=static_cast<const unsigned char*>(src);
        while(len){
            auto n=pwrite(fd,p,len,off);
            if(n<0 && errno==EINTR)continue;
            if(n<=0)return false;
            off+=n;p+=n;len-=size_t(n);
        }
        return true;
    }
public:
    enum : U { Arm=1,Thumb=2,Formatter=3 };
    FallbackLog()=default;
    FallbackLog(const FallbackLog&)=delete;
    ~FallbackLog(){if(fd>=0)close(fd);}
    std::atomic<U> errors{};
    void openNew(const char* path) noexcept {
        if(fd>=0)return;
        fd=open(path,O_WRONLY|O_CREAT|O_EXCL|O_CLOEXEC|O_NOFOLLOW,0600);
        if(fd<0)++errors;
    }
    void record(U kind,U target,U site,U lr,U slots,Status outcome,
                std::span<const U> image,U base) noexcept {
        if(fd<0)return;
        try {
            const Key key{kind,target,site,lr,slots,U(outcome)};
            auto [it,inserted]=rows.try_emplace(key,Row{off_t(rows.size()*128),0});
            auto& row=it->second;
            ++row.hits;
            if(!inserted){
                if(!writeAt(&row.hits,8,row.offset+24))++errors;
                return;
            }
            std::array<U,32> words{};
            for(U i=0;i<6;i++)words[i]=key[i];
            words[6]=1;
            for(U i=0;i<(slots?slots:1) && i<24;++i){
                Wide addr=Wide(target&~1u)+i*(kind==Arm?4:2);
                if(addr<base || (addr-base)/4>=image.size() || (kind==Arm && (target&3))){
                    words[0]|=0x80000000u;break;
                }
                U op=image[(addr-base)/4];
                words[8+i]=kind==Arm?op:(op>>((addr&2)*8))&65535;
            }
            if(!writeAt(words.data(),sizeof(words),row.offset))++errors;
        }catch(...){++errors;}
    }
};
}
