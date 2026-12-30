// SPDX-License-Identifier: GPL-2.0-or-later
// Linux-only driver fault injection. Link with --wrap for the four entry
// points below. Normal draws, allocations and fence waits use the real ICD.
#include "../render/device.hpp"
#include <cassert>
#include <cstdio>
#include <cstring>

using namespace saria::port;
namespace {
PFN_vkGetBufferMemoryRequirements2 query;
VkBuffer requested;
unsigned allocations{},dedicated{};
bool interrupt{},limited{},denied{};
VkDeviceMemory active{};
unsigned failures{};
void requireBuffer(VkDevice dev,const VkBufferMemoryRequirementsInfo2* info,VkMemoryRequirements2* result){
    query(dev,info,result);
    auto* single=static_cast<VkMemoryDedicatedRequirements*>(result->pNext);
    assert(single && single->sType==VK_STRUCTURE_TYPE_MEMORY_DEDICATED_REQUIREMENTS);
    single->requiresDedicatedAllocation=VK_TRUE;
    requested=info->buffer;
}
}
extern "C" {
PFN_vkVoidFunction __real_vkGetDeviceProcAddr(VkDevice,const char*);
PFN_vkVoidFunction __wrap_vkGetDeviceProcAddr(VkDevice dev,const char* name){
    auto ptr=__real_vkGetDeviceProcAddr(dev,name);
    if(!ptr || std::strcmp(name,"vkGetBufferMemoryRequirements2"))return ptr;
    query=reinterpret_cast<PFN_vkGetBufferMemoryRequirements2>(ptr);
    return reinterpret_cast<PFN_vkVoidFunction>(requireBuffer);
}
VkResult __real_vkAllocateMemory(VkDevice,const VkMemoryAllocateInfo*,const VkAllocationCallbacks*,VkDeviceMemory*);
VkResult __wrap_vkAllocateMemory(VkDevice dev,const VkMemoryAllocateInfo* info,const VkAllocationCallbacks* callbacks,VkDeviceMemory* out){
    if(requested){
        auto* single=static_cast<const VkMemoryDedicatedAllocateInfo*>(info->pNext);
        assert(single && single->sType==VK_STRUCTURE_TYPE_MEMORY_DEDICATED_ALLOCATE_INFO);
        assert(single->buffer==requested && !single->image);
        if(denied || (limited && active)){
            ++failures;
            return VK_ERROR_OUT_OF_DEVICE_MEMORY;
        }
    }
    auto rc=__real_vkAllocateMemory(dev,info,callbacks,out);
    if(rc==VK_SUCCESS){
        ++allocations;
        if(requested){active=*out;requested={};++dedicated;}
    }
    return rc;
}
void __real_vkFreeMemory(VkDevice,VkDeviceMemory,const VkAllocationCallbacks*);
void __wrap_vkFreeMemory(VkDevice dev,VkDeviceMemory block,const VkAllocationCallbacks* callbacks){
    if(block){assert(allocations);--allocations;if(block==active)active={};}
    __real_vkFreeMemory(dev,block,callbacks);
}
VkResult __real_vkQueueSubmit(VkQueue,uint32_t,const VkSubmitInfo*,VkFence);
VkResult __wrap_vkQueueSubmit(VkQueue queue,uint32_t count,const VkSubmitInfo* info,VkFence fence){
    if(interrupt){interrupt=false;return VK_ERROR_DEVICE_LOST;}
    return __real_vkQueueSubmit(queue,count,info,fence);
}
}

int main(){
    Frame frame;
    frame.vertices.resize(3);
    auto& draw=frame.draws.emplace_back();
    draw.count=3;
    draw.params.flags=2;
    draw.screen=1;
    for(int i=0;i<4;++i)draw.params.projection[i][i]=1;
    for(int i=0;i<3;++i)draw.params.model[i][i]=1;
    frame.vertices[0].position[0]=frame.vertices[1].position[1]=1;
    for(auto& vertex:frame.vertices)vertex.color[0]=vertex.color[3]=1;
    std::vector<unsigned char> first;
    for(int attempt=0;attempt<2;++attempt){
        assert(!allocations && !requested);
        Device device;
        assert(device.init() && device.render(frame));
        const auto* pixels=device.pixels();
        constexpr size_t bytes=Device::width*Device::height*4;
        if(!attempt){
            first.assign(pixels,pixels+bytes);
            unsigned red=0;
            for(size_t i=0;i<bytes;i+=4)if(first[i]>200 && !first[i+1] && !first[i+2])++red;
            assert(red>100);
            // Limit the driver to one mapped arena at a time. Growth
            // requires retiring the old one. A shrink can be deferred.
            limited=true;
            frame.pixels.resize(1024*1024);
            assert(device.render(frame) && failures && !requested && active);
            assert(!std::memcmp(first.data(),device.pixels(),bytes));
            const auto before=failures;
            frame.pixels.clear();
            device.requestTrim();
            assert(device.render(frame) && failures>before && requested && active);
            requested={}; // The rejected temporary buffer has been destroyed.
            assert(!std::memcmp(first.data(),device.pixels(),bytes));
            limited=false;
            device.requestTrim();
            assert(device.render(frame) && !requested && active);
            assert(!std::memcmp(first.data(),device.pixels(),bytes));
            interrupt=true;
            assert(!device.render(frame) && device.deviceLost() && !device.needsSurface());
            assert(!interrupt && !device.render(frame));
        }else{
            assert(!device.needsRebuild() && !std::memcmp(first.data(),pixels,bytes));
            denied=true;
            frame.pixels.resize(1024*1024);
            assert(!device.render(frame) && device.needsRebuild() && !device.deviceLost());
            assert(!active && requested);
            requested={};
            denied=false;
            frame.pixels.clear();
            assert(device.render(frame) && !device.needsRebuild());
            assert(!std::memcmp(first.data(),device.pixels(),bytes));
        }
    }
    assert(!allocations && dedicated>=2);
    std::puts("Dedicated buffer binding, constrained growth, failed trim, exhaustion, injected device loss and byte-identical reconstruction passed");
}
