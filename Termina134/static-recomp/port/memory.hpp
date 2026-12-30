// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include "../runtime.hpp"
#include <array>
#include <algorithm>
#include <map>
#include <iterator>
#include <vector>
#include <sys/mman.h>
#include <unistd.h>

namespace saria::port {
// The US executable stores 32-bit pointers in its structures. Those values
// identify offsets inside independently owned native allocations. No host
// address, page size or relative placement is part of the game's ABI.
class Memory {
    struct Allocation {
        unsigned char* ptr{};
        U capacity{};
        Allocation()=default;
        Allocation(const Allocation&)=delete;
        ~Allocation(){release();}
        bool release(){
            if(ptr && munmap(ptr,capacity)!=0)return false;
            ptr=nullptr;
            capacity=0;
            return true;
        }
        bool reserve(U size){
            auto* p=mmap(nullptr,size,PROT_READ|PROT_WRITE,MAP_PRIVATE|MAP_ANONYMOUS,-1,0);
            if(p==MAP_FAILED)return false;
            capacity=size;
            ptr=static_cast<unsigned char*>(p);
            return true;
        }
        void discard(U start,U end,long page){
            // An Android page may contain several 4 KiB game allocations.
            // Drop only whole pages. Clear the two partial edges explicitly.
            const Wide lo=(Wide(start)+page-1)/page*page,hi=end/page*page;
            if(lo>=hi || madvise(ptr+lo,hi-lo,MADV_DONTNEED)!=0){
                std::memset(ptr+start,0,end-start);
                return;
            }
            std::memset(ptr+start,0,lo-start);
            std::memset(ptr+hi,0,end-hi);
        }
    };
    Allocation image,stack,video,system,heap[2],messages;
    std::array<NativeRange,NativeRange::count> regions{};
    long page=sysconf(_SC_PAGESIZE);
    // File-backed interiors only. Allocation headers and partial edges
    // always remain in the heap's anonymous mapping.
    std::map<U,U> privatePages;
    bool ready{};
    bool fileBacked(U address,U length)const{
        auto next=privatePages.lower_bound(address);
        return (next!=privatePages.end() && next->first<Wide(address)+length) ||
               (next!=privatePages.begin() && std::prev(next)->second>address);
    }
    void publish(const Allocation& memory,U start,U size){
        const NativeRange region{memory.ptr,start,size};
        for(U i=start>>20;i<((start+memory.capacity)>>20);++i)regions[i]=region;
    }
    bool fixed(Allocation& memory,U first,U end){
        if(!memory.reserve(end-first))return false;
        publish(memory,first,end-first);
        return true;
    }
public:
    static constexpr U base=0x100000, bytes=0x20000000-base;
    static constexpr U stackTop=0x10000000, tls=0x1ff82000;
    static constexpr U heapStart[2]={0x08000000,0x14000000};
    static constexpr U heapLimit=0x4000000;
    Memory():Memory(0){}
    // Use a coarser page granularity for host checks on smaller-page
    // kernels. A mapping operation must always span whole kernel pages.
    explicit Memory(U granularity){
        if(granularity){
            if(page<=0 || granularity%page || (granularity&(granularity-1)) ||
               granularity>heapLimit)return;
            page=granularity;
        }
        ready=page>0 && fixed(image,base,0x01000000) &&
              fixed(stack,0x0e000000,stackTop) &&
              fixed(video,0x1f000000,0x1f600000) &&
              fixed(system,0x1ff00000,0x20000000);
    }
    // Optional private message storage. Its own range is outside the
    // original image, the heaps and the guest stacks. Allocate on demand.
    static constexpr U messageBase=0x01000000;
    bool reserveMessages(){
        if(messages.ptr)return true;
        if(!messages.reserve(0x10000))return false;
        regions[messageBase>>20]={messages.ptr,messageBase,messages.capacity};
        return true;
    }
    Memory(const Memory&)=delete;
    bool attach(Context& c)const{
        if(!ready)return false;
        c.ram=image.ptr;
        c.base=base;
        c.size=image.capacity;
        c.ranges=regions.data();
        c.tls=tls;
        c.r[13]=stackTop;
        return true;
    }
    U pageBytes()const{return ready?U(page):0;}
    // The caller owns this whole, newly allocated heap payload. The Android
    // APK descriptor is borrowed for mmap only. MAP_PRIVATE preserves writes
    // made by the linked game's resource constructors.
    bool loadArchive(U address,const unsigned char* data,U bytes,int fd,Wide offset){
        auto* dest=at(address,bytes);
        if(!ready || !dest || !data || !bytes)return false;
        const U block=pageBytes();
        bool owned=false;
        for(U start:heapStart)
            if(address>=start && Wide(address)+bytes<=Wide(start)+heapLimit)owned=true;
        const U prefix=(block-address%block)%block;
        const U length=prefix<bytes?(bytes-prefix)/block*block:0;
        if(fd<0 || !owned || !length || offset%block!=address%block ||
           offset>Wide(INT64_MAX)-bytes){
            std::memcpy(dest,data,bytes);
            return true;
        }
        const U begin=address+prefix,end=begin+length;
        if(fileBacked(begin,length))return false;
        auto* ptr=dest+prefix;
        // Only replace complete pages within a range reserved by this
        // Memory instance. The 32-bit address and all host pointers stay put.
        if(mmap(ptr,length,PROT_READ|PROT_WRITE,MAP_FIXED|MAP_PRIVATE,fd,offset+prefix)==MAP_FAILED){
            // A failed fixed mmap may already have removed the old pages.
            if(mmap(ptr,length,PROT_READ|PROT_WRITE,MAP_FIXED|MAP_ANONYMOUS|MAP_PRIVATE,-1,0)==MAP_FAILED)
                return false;
            std::memcpy(dest,data,bytes);
            return true;
        }
        privatePages.emplace(begin,end);
        std::memcpy(dest,data,prefix);
        std::memcpy(ptr+length,data+prefix+length,bytes-prefix-length);
        return true;
    }
    // Release private file pages before decommit or reuse. DONTNEED alone
    // would make later reads see the original file instead of zeroes.
    bool retirePages(U address,U bytes){
        if(privatePages.empty() || !bytes)return true;
        const U block=pageBytes();
        // A shrink can split a private host page on a 16 KiB Android
        // system. Detach the entire affected page before changing the
        // published length, retaining live bytes on either side.
        const Wide limit=Wide(address)+bytes;
        const U first=address-address%block;
        const Wide end=(limit+block-1)/block*block;
        for(auto it=privatePages.begin();it!=privatePages.end() && it->first<end;){
            const U lo=it->first,hi=it->second;
            if(hi<=first){++it;continue;}
            const U a=std::max(first,lo),b=U(std::min<Wide>(end,hi));
            auto* ptr=at(a,b-a);
            if(!ptr)return false;
            const U left=address>a?address-a:0,right=b>limit?U(b-limit):0;
            std::vector<unsigned char> edges(left+right);
            if(left)std::memcpy(edges.data(),ptr,left);
            if(right)std::memcpy(edges.data()+left,ptr+(b-a-right),right);
            if(mmap(ptr,b-a,PROT_READ|PROT_WRITE,
                    MAP_FIXED|MAP_PRIVATE|MAP_ANONYMOUS,-1,0)==MAP_FAILED)return false;
            if(left)std::memcpy(ptr,edges.data(),left);
            if(right)std::memcpy(ptr+(b-a-right),edges.data()+left,right);
            if(lo<a){it->second=a;++it;}
            else it=privatePages.erase(it);
            if(b<hi){privatePages.emplace_hint(it,b,hi);break;}
        }
        return true;
    }
    bool resize(bool linear,U size){
        if(!ready || size>heapLimit || size%4096)return false;
        auto& arena=heap[linear];
        const U start=heapStart[linear];
        const U old=regions[start>>20].length;
        if(old==size)return true;
        if(!size){
            if(!arena.release())return false;
            std::erase_if(privatePages,[&](const auto& entry){
                return entry.first>=start && entry.first<start+heapLimit;
            });
            for(U i=start>>20;i<(start+heapLimit)>>20;++i)regions[i]={};
            return true;
        }
        // Reserve only on first use. Anonymous demand paging lets both
        // heaps grow without moving pointers held by nested file callbacks.
        if(!arena.ptr && !arena.reserve(heapLimit))return false;
        if(size<old){
            if(!retirePages(start+size,old-size))return false;
            arena.discard(size,old,page);
        }
        publish(arena,start,size);
        return true;
    }
    // Zero-fill heap allocations without faulting every page into RAM.
    // The caller has reserved the complete interval, including any
    // alignment slack. A private file mapping would reload its file bytes
    // on DONTNEED, so clear it with ordinary stores instead.
    void clearAllocation(U address,U bytes){
        auto* ptr=at(address,bytes);
        if(!ptr || !bytes)return;
        if(bytes>=2*pageBytes() && !fileBacked(address,bytes)){
            for(U i=0;i<2;++i){
                const U start=heapStart[i];
                if(address>=start && Wide(address)+bytes<=Wide(start)+heapLimit){
                    heap[i].discard(address-start,address-start+bytes,page);
                    return;
                }
            }
        }
        std::memset(ptr,0,bytes);
    }
    // Return large freed spans immediately, even between Android trim
    // callbacks. Small blocks are coalesced and reclaimed on pressure.
    void releasePayload(U addr,U bytes){
        if(bytes>=4*pageBytes())reclaim(addr,bytes);
    }
    // Only for allocator-owned free payloads. Never round outwards over
    // a block header, live neighbor or partial page on 16 KiB systems.
    void reclaim(U addr,U bytes){
        if(!ready || bytes<pageBytes())return;
        for(U start:heapStart){
            if(addr<start || Wide(addr)+bytes>Wide(start)+heapLimit)continue;
            auto* ptr=at(addr,bytes);
            if(!ptr)return;
            const U block=pageBytes();
            U begin=(addr+block-1)&-block;
            const U end=(addr+bytes)&-block;
            if(begin>=end)return;
            // Nested heaps can span both anonymous pages and writable
            // private archive mappings. Never discard a modified file page.
            auto next=privatePages.upper_bound(begin);
            if(next!=privatePages.begin())begin=std::max(begin,std::prev(next)->second);
            while(begin<end){
                const U limit=next==privatePages.end()?end:std::min(end,next->first);
                if(begin<limit)madvise(ptr+(begin-addr),limit-begin,MADV_DONTNEED);
                if(limit==end)break;
                begin=next++->second;
            }
            return;
        }
    }
    unsigned char* at(U addr,Wide n)const{
        return NativeRange::resolve(regions.data(),addr,n);
    }
    // A path may end just before the stack or arena boundary. Only the
    // bytes through its terminator must be present in the same allocation.
    const unsigned char* terminated(U addr,U limit,U unit=1)const{
        auto* p=at(addr,1);
        if(!p || (unit!=1 && unit!=2))return nullptr;
        const auto& region=regions[addr>>20];
        const U remaining=region.length-(addr-region.first);
        const U count=limit<remaining?limit:remaining;
        if(unit==1)return std::memchr(p,0,count)?p:nullptr;
        for(U i=0;i+1<count;i+=2)if(!p[i] && !p[i+1])return p;
        return nullptr;
    }
    bool put(U addr,U value){
        if(auto* p=at(addr,4)){std::memcpy(p,&value,4);return true;}
        return false;
    }
    U get(U addr)const{
        U v{};
        if(auto* p=at(addr,4))std::memcpy(&v,p,4);
        return v;
    }
};
}
