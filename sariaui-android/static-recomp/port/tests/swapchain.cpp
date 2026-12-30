// SPDX-License-Identifier: GPL-2.0-or-later
// Linux driver test. Only the window factory is replaced with a headless
// surface. Exercise real acquire, submit, queue present and reattachment.
#include "../render/device.hpp"
#include <cassert>
#include <cstdio>
using namespace saria::port;
static unsigned pipelines;
static VkResult fault=VK_SUCCESS;
extern "C" {
VkResult __real_vkCreateGraphicsPipelines(VkDevice,VkPipelineCache,uint32_t,
    const VkGraphicsPipelineCreateInfo*,const VkAllocationCallbacks*,VkPipeline*);
VkResult __wrap_vkCreateGraphicsPipelines(VkDevice dev,VkPipelineCache cache,uint32_t n,
    const VkGraphicsPipelineCreateInfo* info,const VkAllocationCallbacks* a,VkPipeline* out){
    pipelines+=n;
    return __real_vkCreateGraphicsPipelines(dev,cache,n,info,a,out);
}
VkResult __real_vkAcquireNextImageKHR(VkDevice,VkSwapchainKHR,uint64_t,VkSemaphore,VkFence,uint32_t*);
VkResult __wrap_vkAcquireNextImageKHR(VkDevice dev,VkSwapchainKHR chain,uint64_t timeout,
    VkSemaphore ready,VkFence fence,uint32_t* index){
    if(fault!=VK_SUCCESS)return fault;
    return __real_vkAcquireNextImageKHR(dev,chain,timeout,ready,fence,index);
}
}
int main(){
    Frame f;
    f.vertices.resize(3);
    auto& draw=f.draws.emplace_back();
    draw.count=3;draw.params.flags=2;draw.screen=1;
    for(int i=0;i<4;++i)draw.params.projection[i][i]=1;
    for(int i=0;i<3;++i)draw.params.model[i][i]=1;
    f.vertices[0].position[0]=f.vertices[1].position[1]=1;
    for(auto& v:f.vertices)v.color[0]=v.color[3]=1;
    int window=1;
    Device gpu;
    assert(gpu.init(&window,UINT32_MAX,false) && gpu.hasSurface());
    assert(pipelines==0 && !gpu.presented());
    for(int i=0;i<12;++i)assert(gpu.render(f) && gpu.presented());
    assert(pipelines==1);
    fault=VK_TIMEOUT;
    assert(gpu.render(f) && !gpu.presented());
    fault=VK_ERROR_OUT_OF_DATE_KHR;
    assert(!gpu.render(f) && gpu.needsSurface() && !gpu.presented());
    fault=VK_SUCCESS;
    assert(gpu.detachSurface() && !gpu.hasSurface());
    assert(gpu.attachSurface(&window) && gpu.render(f) && gpu.presented());
    assert(pipelines==1);
    draw.uiState=1;
    assert(gpu.render(f) && gpu.presented() && pipelines==2);
    std::puts("14 presents, timeout, out-of-date recovery, pipeline reuse and state change passed");
}
