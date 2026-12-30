// SPDX-License-Identifier: GPL-2.0-or-later
// Execute embedded modules against a Vulkan 1.1 device, without a display.
#include "graphics.hpp"
#include "../display.hpp"
#include <array>
#include "checks.hpp"
#include <cstdio>
#include <vector>
using namespace saria;
#define VK_CHECK(call) do { VkResult status_=(call); if(status_!=VK_SUCCESS) \
    throw std::runtime_error(std::string(#call)+" failed ("+std::to_string(status_)+")"); } while(0)
namespace {
struct Resources {
    VkInstance instance{};
    VkDevice device{};
    VkBuffer buf{};
    VkDeviceMemory alloc{};
    void* mapped{};
    VkCommandPool pool{};
    VkDescriptorPool descriptors{};
    Compute program{};
    VkImage target{};
    VkDeviceMemory image_memory{};
    VkImageView view{};
    VkRenderPass pass{};
    VkFramebuffer frame{};
    Graphics draw{};
    ~Resources() {
        if (device) {
            vkDeviceWaitIdle(device);
            vkDestroyDescriptorPool(device,descriptors,nullptr);
            vkDestroyCommandPool(device,pool,nullptr);
            saria_release(device,&program);
            saria_free_graphics(device,&draw);
            vkDestroyFramebuffer(device,frame,nullptr);
            vkDestroyRenderPass(device,pass,nullptr);
            vkDestroyImageView(device,view,nullptr);
            vkDestroyImage(device,target,nullptr);
            vkFreeMemory(device,image_memory,nullptr);
            if (mapped) vkUnmapMemory(device,alloc);
            vkDestroyBuffer(device,buf,nullptr);
            vkFreeMemory(device,alloc,nullptr);
            vkDestroyDevice(device,nullptr);
        }
        if (instance) vkDestroyInstance(instance,nullptr);
    }
};
#include "test_draw.inc"
}
void saria::check_gpu(Results& report,bool game) {
    Resources resources;
    auto& instance=resources.instance;
    auto& device=resources.device;
    auto& buf=resources.buf;
    auto& alloc=resources.alloc;
    auto& mapped=resources.mapped;
    auto& pool=resources.pool;
    auto& descriptors=resources.descriptors;
    auto& program=resources.program;
    VkApplicationInfo app{VK_STRUCTURE_TYPE_APPLICATION_INFO};
    app.apiVersion=VK_API_VERSION_1_1;
    VkInstanceCreateInfo ic{VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO};
    ic.pApplicationInfo=&app;
    VK_CHECK(vkCreateInstance(&ic,nullptr,&instance));
    U n{};
    VK_CHECK(vkEnumeratePhysicalDevices(instance,&n,nullptr));
    CHECK_TEST(n);
    std::vector<VkPhysicalDevice> devices(n);
    VK_CHECK(vkEnumeratePhysicalDevices(instance,&n,devices.data()));
    const auto gpu=devices.front();
    VkPhysicalDeviceProperties props{};
    vkGetPhysicalDeviceProperties(gpu,&props);
    report.gpu=props.deviceName;
    CHECK_TEST(props.apiVersion>=VK_API_VERSION_1_1);
    vkGetPhysicalDeviceQueueFamilyProperties(gpu,&n,nullptr);
    std::vector<VkQueueFamilyProperties> queues(n);
    vkGetPhysicalDeviceQueueFamilyProperties(gpu,&n,queues.data());
    U family=0;
    constexpr U wanted=VK_QUEUE_COMPUTE_BIT|VK_QUEUE_GRAPHICS_BIT;
    while (family<n && (queues[family].queueFlags&wanted)!=wanted) ++family;
    CHECK_TEST(family<n);
    const float priority=1;
    VkDeviceQueueCreateInfo qi{VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO};
    qi.queueFamilyIndex=family; qi.queueCount=1; qi.pQueuePriorities=&priority;
    VkDeviceCreateInfo dc{VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO};
    dc.queueCreateInfoCount=1; dc.pQueueCreateInfos=&qi;
    VK_CHECK(vkCreateDevice(gpu,&dc,nullptr,&device));
    VkQueue queue{};
    vkGetDeviceQueue(device,family,0,&queue);

    constexpr U bytes=32768;
    VkBufferCreateInfo bc{VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO};
    bc.size=2*bytes+sizeof(VertexParams);
    bc.usage=VK_BUFFER_USAGE_STORAGE_BUFFER_BIT|VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT|
             VK_BUFFER_USAGE_TRANSFER_DST_BIT|VK_BUFFER_USAGE_VERTEX_BUFFER_BIT;
    VK_CHECK(vkCreateBuffer(device,&bc,nullptr,&buf));
    VkMemoryRequirements req{};
    vkGetBufferMemoryRequirements(device,buf,&req);
    VkPhysicalDeviceMemoryProperties memory{};
    vkGetPhysicalDeviceMemoryProperties(gpu,&memory);
    VkMemoryAllocateInfo ac{VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO};
    ac.allocationSize=req.size;
    constexpr U flags=VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT|VK_MEMORY_PROPERTY_HOST_COHERENT_BIT;
    U type=0;
    while (type<memory.memoryTypeCount &&
           (!(req.memoryTypeBits&(1u<<type)) || (memory.memoryTypes[type].propertyFlags&flags)!=flags))
        ++type;
    CHECK_TEST(type<memory.memoryTypeCount);
    ac.memoryTypeIndex=type;
    VK_CHECK(vkAllocateMemory(device,&ac,nullptr,&alloc));
    VK_CHECK(vkBindBufferMemory(device,buf,alloc,0));
    VK_CHECK(vkMapMemory(device,alloc,0,VK_WHOLE_SIZE,0,&mapped));
    auto* src=static_cast<unsigned char*>(mapped);
    auto* dst=src+bytes;
    VertexParams params{};
    params.count=65;
    for (auto& vec:params.f) for (float& x:vec) x=1.0f;
    // Supply two identity matrices for US Rev 1's two simple transforms.
    for(U i=0;i<8;++i) for(U j=0;j<4;++j) params.f[i][j]=float(i%4==j);
    std::memcpy(dst+bytes,&params,sizeof(params));
    VkCommandPoolCreateInfo cp{VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO};
    cp.queueFamilyIndex=family;
    VK_CHECK(vkCreateCommandPool(device,&cp,nullptr,&pool));
    VkCommandBufferAllocateInfo ca{VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO};
    ca.commandPool=pool; ca.commandBufferCount=1;
    VkCommandBuffer cmd{};
    VK_CHECK(vkAllocateCommandBuffers(device,&ca,&cmd));
    const VkDescriptorPoolSize sizes[]={{VK_DESCRIPTOR_TYPE_STORAGE_BUFFER,2},
                                        {VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER,1}};
    VkDescriptorPoolCreateInfo pi{VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO};
    pi.maxSets=1; pi.poolSizeCount=2; pi.pPoolSizes=sizes;
    VK_CHECK(vkCreateDescriptorPool(device,&pi,nullptr,&descriptors));
    CHECK_TEST(saria_prepare(device,{}, "missing",&program)==VK_ERROR_INITIALIZATION_FAILED);
    U ran=0;
    for (U index=0;index<saria_shader_count();++index) {
        const auto name=saria_shader_name(index);
        if (std::strncmp(name,"vertex/",7) && std::strcmp(name,"startup/detile.comp")) continue;
        VK_CHECK(saria_prepare(device,{},name,&program));
        VkDescriptorSetAllocateInfo da{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO};
        da.descriptorPool=descriptors; da.descriptorSetCount=1; da.pSetLayouts=&program.descriptors;
        VkDescriptorSet set{};
        VK_CHECK(vkAllocateDescriptorSets(device,&da,&set));
        VkDescriptorBufferInfo info[]={{buf,0,bytes},{buf,bytes,bytes},{buf,bytes*2,sizeof(params)}};
        VkWriteDescriptorSet write[3]{};
        for(U i=0;i<3;i++) {
            write[i].sType=VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
            write[i].dstSet=set;write[i].dstBinding=i;write[i].descriptorCount=1;
            write[i].descriptorType=i==2?VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER:VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
            write[i].pBufferInfo=&info[i];
        }
        vkUpdateDescriptorSets(device,program.vertex?3:2,write,0,nullptr);
        for(U i=0;i<bytes/4;i++) {
            float v=(i%29+1)*0.125f;
            std::memcpy(src+4*i,&v,4);
        }
        std::memset(dst,0xa5,bytes);
        VkCommandBufferBeginInfo begin{VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO};
        VK_CHECK(vkBeginCommandBuffer(cmd,&begin));
        CHECK_TEST(!saria_record(cmd,&program,set,0));
        CHECK_TEST(saria_record(cmd,&program,set,program.vertex?params.count:128*128));
        VkMemoryBarrier barrier{VK_STRUCTURE_TYPE_MEMORY_BARRIER};
        barrier.srcAccessMask=VK_ACCESS_SHADER_WRITE_BIT;barrier.dstAccessMask=VK_ACCESS_HOST_READ_BIT;
        vkCmdPipelineBarrier(cmd,VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,VK_PIPELINE_STAGE_HOST_BIT,
                             0,1,&barrier,0,nullptr,0,nullptr);
        VK_CHECK(vkEndCommandBuffer(cmd));
        VkSubmitInfo submit{VK_STRUCTURE_TYPE_SUBMIT_INFO};
        submit.commandBufferCount=1;submit.pCommandBuffers=&cmd;
        VK_CHECK(vkQueueSubmit(queue,1,&submit,{}));
        VK_CHECK(vkQueueWaitIdle(queue));
        if (program.vertex) {
            for (U v=0;v<params.count;v++) {
                if (!game) CHECK_TEST(!std::memcmp(src+256*v,dst+256*v,16));
                if (game && !std::strcmp(name,"vertex/vertex_1_0.comp"))
                    CHECK_TEST(!std::memcmp(src+256*v,dst+256*v,48));
                if (game && !std::strcmp(name,"vertex/vertex_2_13.comp"))
                    CHECK_TEST(!std::memcmp(src+256*v,dst+256*v,32));
                U value;
                std::memcpy(&value,dst+256*v,4);
                CHECK_TEST(value!=0xa5a5a5a5);
            }
            ++report.vertices;
            for (U i=256*params.count;i<bytes;i++) CHECK_TEST(dst[i]==0xa5);
        } else {
            std::array<unsigned char,bytes> reference{};
            detile(src,reference.data());
            CHECK_TEST(!std::memcmp(dst,reference.data(),bytes));
        }
        VK_CHECK(vkResetCommandPool(device,pool,0));
        VK_CHECK(vkResetDescriptorPool(device,descriptors,0));
        saria_release(device,&program);
        std::printf("Executed %s\n",name);
        ++ran;
    }
    CHECK_TEST(ran>=2);
    test_draw(resources,memory,queue,cmd,{buf,bytes*2,sizeof(params)},game);
}
#ifndef __ANDROID__
int main(int argc,char**) {
    Results report;
    check_gpu(report,argc>1);
    std::printf("%s, %u vertex modules verified\n",report.gpu.c_str(),report.vertices);
}
#endif
