// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include "port/frame.hpp"
#include "offline/assets.hpp"
#include <atomic>
#include <condition_variable>
#include <deque>
#include <list>
#include <algorithm>
#include <system_error>
#include <mutex>
#include <thread>
#include <unordered_map>
#include <sys/mman.h>
#include <unistd.h>
#include <cstring>

namespace saria::port {
// Each primitive/texture has its source offset in pack and a separate
// payload range in scene.bin. Both directories are sorted by source offset.
struct MmPrimitive {U offset,location,vertices,indices;};
struct MmTexture {U offset,location,words;};
class SceneStream {
    struct Job {U first;Wide end;U generation;};
    const unsigned char* payload;
    U limit;
    const MmPrimitive* shapes;
    const MmTexture* textures;
    U count,images;
    const long page=sysconf(_SC_PAGESIZE);
    std::mutex mutex;
    std::condition_variable wake;
    std::atomic<U> generation{};
    std::atomic_bool stopping{};
    std::deque<Job> jobs;
    struct Entry {std::shared_ptr<const Geometry> geometry;std::list<U>::iterator pos;};
    std::list<U> fifo;
    std::unordered_map<U,Entry> staged;
    size_t stagedBytes{};
    static constexpr size_t budget=12u<<20;
    std::thread worker;
    template<class Row> static auto from(const Row* rows,U n,U offset){
        return std::lower_bound(rows,rows+n,offset,[](const Row& r,U key){return r.offset<key;});
    }
    void hint(Wide start,Wide end){
        if(page<=0 || end<=start || end>limit)return;
        const auto base=reinterpret_cast<uintptr_t>(payload);
        if(base%page)return;
        const auto aligned=start-start%page;
        if(!madvise(const_cast<unsigned char*>(payload)+aligned,end-aligned,MADV_WILLNEED))
            advised.fetch_add(end-aligned,std::memory_order_relaxed);
    }
    void prepare(Job job){
        const auto stale=[&]{return stopping || job.generation!=generation;};
        // Merge adjacent texture pages. Never walk a whole scene file for
        // one model and never submit Vulkan commands from this thread.
        Wide start=0,end=0,remaining=16u<<20;
        for(auto t=from(textures,images,job.first);t<textures+images && t->offset<job.end;++t){
            if(stale())return;
            const Wide bytes=Wide(t->words)*4,offset=t->location;
            if(!bytes || bytes>remaining || offset+bytes>limit)continue;
            remaining-=bytes;
            if(end && (offset<start || offset>end+4096)){hint(start,end);end=0;}
            if(!end)start=offset;
            end=std::max(end,offset+bytes);
        }
        if(end)hint(start,end);
        for(auto p=from(shapes,count,job.first);p<shapes+count && p->offset<job.end;++p){
            if(stale())return;
            const size_t size=Wide(p->vertices)*sizeof(Vertex)+Wide(p->indices)*2;
            {
                std::lock_guard lock(mutex);
                if(size>budget)continue;
                if(staged.contains(p->offset))continue;
            }
            auto mesh=decode(payload,limit,*p);
            if(!mesh)continue;
            std::lock_guard lock(mutex);
            if(stale())return;
            // Unused prefetched models must not starve subsequent scenes.
            while(staged.size()>=512 || stagedBytes+size>budget){
                auto oldest=staged.find(fifo.front());
                auto& g=*oldest->second.geometry;
                stagedBytes-=g.vertices.size()*sizeof(Vertex)+g.indices.size()*2;
                staged.erase(oldest);fifo.pop_front();
            }
            fifo.push_back(p->offset);
            staged.emplace(p->offset,Entry{std::move(mesh),std::prev(fifo.end())});
            stagedBytes+=size;++prepared;
        }
    }
    void run(){
        for(;;){
            std::unique_lock lock(mutex);
            wake.wait(lock,[&]{return stopping || !jobs.empty();});
            if(stopping)return;
            auto job=jobs.front();jobs.pop_front();
            lock.unlock();
            try{prepare(job);}catch(const std::bad_alloc&){trim();}
        }
    }
public:
    std::atomic<U> prepared{},hits{};
    std::atomic<Wide> advised{};
    SceneStream(const unsigned char* data,U end,const MmPrimitive* p,U n,const MmTexture* t,U m):
        payload(data),limit(end),shapes(p),textures(t),count(n),images(m),worker([this]{run();}){}
    ~SceneStream(){
        {std::lock_guard lock(mutex);stopping=true;}
        wake.notify_one();worker.join();
    }
    static std::shared_ptr<const Geometry> decode(const unsigned char* data,U end,const MmPrimitive& p){
        if(!p.vertices || !p.indices || p.vertices>65535 || p.indices>65535 || p.indices%3 ||
           Wide(p.location)+sizeof(Vertex)*Wide(p.vertices)+2ull*p.indices>end)return {};
        auto g=std::make_shared<Geometry>();
        g->vertices.resize(p.vertices);g->indices.resize(p.indices);
        memcpy(g->vertices.data(),data+p.location,sizeof(Vertex)*p.vertices);
        memcpy(g->indices.data(),data+p.location+sizeof(Vertex)*p.vertices,2*p.indices);
        for(auto id:g->indices)if(id>=p.vertices)return {};
        return g;
    }
    void enqueue(U first,Wide end){
        if(end<=first)return;
        std::unique_lock lock(mutex,std::try_to_lock);
        if(!lock || stopping)return;
        if(!jobs.empty() && jobs.back().first==first && jobs.back().end==end)return;
        if(jobs.size()==96)jobs.pop_front();
        jobs.push_back({first,end,generation.load()});lock.unlock();wake.notify_one();
    }
    std::shared_ptr<const Geometry> take(U key){
        std::unique_lock lock(mutex,std::try_to_lock);
        if(!lock)return {};
        auto it=staged.find(key);
        if(it==staged.end())return {};
        auto g=std::move(it->second.geometry);fifo.erase(it->second.pos);
        stagedBytes-=g->vertices.size()*sizeof(Vertex)+g->indices.size()*2;
        staged.erase(it);++hits;return g;
    }
    void trim(){
        decltype(staged) retired;
        std::lock_guard lock(mutex);
        ++generation;jobs.clear();fifo.clear();staged.swap(retired);stagedBytes=0;
    }
};
}
