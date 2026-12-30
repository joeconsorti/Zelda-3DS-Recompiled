// SPDX-License-Identifier: GPL-2.0-or-later
// Compare every mesh from a private scene sidecar against immediate decoding.
#include "mm_scene_stream.hpp"
#include <fcntl.h>
#include <sys/stat.h>
#include <cassert>
#include <chrono>
#include <cstdio>
using namespace saria;
using namespace saria::port;
int main(int argc,char**argv){
    assert(argc==2);
    int fd=open(argv[1],O_RDONLY);
    struct stat info{};
    assert(fd>=0 && !fstat(fd,&info) && info.st_size>=32);
    auto data=static_cast<unsigned char*>(mmap(nullptr,info.st_size,PROT_READ,MAP_PRIVATE,fd,0));
    close(fd);
    assert(data!=MAP_FAILED && !memcmp(data,"MM10GPU1",8));
    U head[6];memcpy(head,data+8,sizeof(head));
    auto [total,end,n,count,images,bytes]=head;
    assert(total==info.st_size && end+16ull*(n+count)+12ull*images==total);
    auto p=reinterpret_cast<const MmPrimitive*>(data+end+16ull*n);
    auto t=reinterpret_cast<const MmTexture*>(p+count);
    {
        SceneStream worker(data,end,p,count,t,images);
        for(U first=0;first<count;){
            U next=first+1;
            Wide size=0;
            for(;next<count && next-first<96;next++){
                size+=sizeof(Vertex)*Wide(p[next-1].vertices)+2ull*p[next-1].indices;
                if(size>(8u<<20))break;
            }
            worker.enqueue(p[first].offset,next==count?bytes:p[next].offset);
            for(U tries=0;worker.prepared<next && tries<3000;tries++)
                std::this_thread::sleep_for(std::chrono::milliseconds(1));
            assert(worker.prepared==next);
            for(U k=first;k<next;++k){
                auto a=SceneStream::decode(data,end,p[k]);
                auto b=worker.take(p[k].offset);
                assert(a && b && a->indices==b->indices && a->vertices.size()==b->vertices.size());
                assert(!memcmp(a->vertices.data(),b->vertices.data(),sizeof(Vertex)*p[k].vertices));
            }
            first=next;
        }
        assert(worker.hits==count);
        printf("PASS %u prepared meshes, identical vertex and index bytes. Read-ahead advised on %llu bytes.\n",
            worker.hits.load(),(unsigned long long)worker.advised.load());
    }
    assert(!munmap(data,info.st_size));
}
