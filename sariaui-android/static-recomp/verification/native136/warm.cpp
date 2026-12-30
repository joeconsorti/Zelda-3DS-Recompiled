// SPDX-License-Identifier: GPL-2.0-or-later
#include "../../port/render/device.hpp"
#include <cassert>
#include <cstdio>
using namespace saria::port;
extern "C" VkResult __real_vkCreateGraphicsPipelines(VkDevice,VkPipelineCache,uint32_t,const VkGraphicsPipelineCreateInfo*,const VkAllocationCallbacks*,VkPipeline*);
static bool reject;
extern "C" VkResult __wrap_vkCreateGraphicsPipelines(VkDevice dev,VkPipelineCache cache,uint32_t n,const VkGraphicsPipelineCreateInfo* p,const VkAllocationCallbacks* a,VkPipeline* out){
    if(reject){reject=false;*out=VK_NULL_HANDLE;return VK_ERROR_FEATURE_NOT_PRESENT;}
    return __real_vkCreateGraphicsPipelines(dev,cache,n,p,a,out);
}
int main(int argc,char** argv){
    assert(argc==2);
    Frame frame;
    frame.vertices.resize(3);
    auto& d=frame.draws.emplace_back();
    d.count=3;d.screen=1;d.uiState=0;
    for(int i=0;i<4;++i)d.params.projection[i][i]=1;
    for(int i=0;i<3;++i)d.params.model[i][i]=1;
    frame.vertices[0].position[0]=frame.vertices[1].position[1]=1;
    for(auto& v:frame.vertices)v.color[0]=v.color[3]=1;
    for(int i=0;i<2;++i){
        Device gpu;gpu.pipelineStore.path=argv[1];gpu.measureTime=true;
        assert(gpu.init());
        reject=i;
        assert(gpu.warmStep(2) && gpu.warmDone==2 && !reject);
        assert(gpu.render(frame) && gpu.render(frame));
        fprintf(stderr,"Attempt %d: new %u skips %u\n",i,gpu.stages.created,gpu.skippedPipelines);
        assert(!gpu.stages.created && gpu.skippedPipelines==2u*i);
        if(!i){
            while(gpu.warmDone<gpu.warmTotal)assert(gpu.warmStep(4));
            assert(gpu.warmDone==gpu.warmTotal);
            assert(gpu.render(Frame{}));
            assert(gpu.render(frame) && !gpu.stages.created);
            printf("cache stored %d\n",gpu.savePipelines());
        }
        printf("warm %u / %u, skipped %u, loaded %u\n",gpu.warmDone,gpu.warmTotal,gpu.skippedPipelines,gpu.loadedBytes);
    }
}
