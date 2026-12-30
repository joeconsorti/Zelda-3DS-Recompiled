// SPDX-License-Identifier: GPL-2.0-or-later
#include "mm_scene_stream.hpp"
#include "port/render/pipeline_store.hpp"
#include <cassert>
#include <chrono>
using namespace saria;
using namespace saria::port;
int main(int argc,char** argv){
    assert(argc==2);
    PipelineStore store{argv[1]};
    VkPhysicalDeviceProperties gpu{};
    gpu.vendorID=7;gpu.deviceID=21;gpu.pipelineCacheUUID[1]=3;
    store.identify(gpu);
    std::vector<unsigned char> bytes(sizeof(store.expected)+512,42);
    memcpy(bytes.data(),&store.expected,sizeof(store.expected));
    assert(store.save(bytes) && store.load()==bytes);
    auto alternate=gpu;
    ++alternate.deviceID;store.identify(alternate);assert(store.load().empty());
    alternate=gpu;++alternate.pipelineCacheUUID[1];store.identify(alternate);
    assert(store.load().empty() && !store.save(bytes));
    store.identify(gpu);
    auto f=fopen(argv[1],"rb+");assert(f);
    assert(fseek(f,-1,SEEK_END)==0 && fputc(0,f)==0 && !fclose(f));
    assert(store.load().empty() && store.save(bytes));
    assert(!truncate(argv[1],20) && store.load().empty());
    std::remove(argv[1]);
    puts("PASS driver cache round trip, GPU/UUID mismatch, bad checksum and truncation");

    const U extent=65536;
    auto data=static_cast<unsigned char*>(mmap(nullptr,extent,PROT_READ|PROT_WRITE,MAP_PRIVATE|MAP_ANONYMOUS,-1,0));
    assert(data!=MAP_FAILED);
    const unsigned short indices[]={0,1,2};
    memcpy(data+sizeof(Vertex)*3,indices,sizeof(indices));
    data[2]=51;
    MmPrimitive p[530];
    for(U i=0;i<530;i++)p[i]={i*4,0,3,3};
    MmTexture images[]={{4,8192,2048}};
    auto reference=SceneStream::decode(data,extent,p[0]);
    assert(reference && !SceneStream::decode(data,extent,{2,extent-1,3,3}));
    assert(!SceneStream::decode(data,extent,{2,0,2,4}));
    data[sizeof(Vertex)*3]=4;
    assert(!SceneStream::decode(data,extent,p[0]));
    data[sizeof(Vertex)*3]=0;
    {
        SceneStream stream(data,extent,p,530,images,1);
        auto load=[&](U expected){
            for(int i=0;i<500 && stream.prepared<expected;i++){
                if(i%100==0)stream.enqueue(0,530*4);
                std::this_thread::sleep_for(std::chrono::milliseconds(2));
            }
            assert(stream.prepared>=expected && stream.advised>=8192);
            assert(!stream.take(0));
            auto result=stream.take(529*4);
            assert(result && reference->indices==result->indices &&
                !memcmp(reference->vertices.data(),result->vertices.data(),sizeof(Vertex)*3));
        };
        load(530);stream.trim();assert(!stream.take(510*4));
        load(1060);assert(stream.hits==2);
        stream.enqueue(0,530*4);
    }
    assert(!munmap(data,extent));
    puts("PASS read-ahead, mesh validation, same bytes, FIFO eviction, trim, refill and shutdown");
}
