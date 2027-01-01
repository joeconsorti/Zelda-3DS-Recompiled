// SPDX-License-Identifier: GPL-2.0-or-later
#include "device.hpp"
#include "screen_edges.hpp"
#include "actor_visibility.hpp"
#include "../../mm_responsive.hpp"
#include "../../mm_inventory.hpp"
#ifdef __ANDROID__
#include <android/native_window.h>
#endif
#include "../../offline/api.hpp"
#include <chrono>
#include <algorithm>
#include <cstdio>
#include <string_view>
namespace saria::port {
#define VK_TRY(call) do { auto rc=(call);if(!succeeded(rc)){std::fprintf(stderr,"Vulkan %d line %d\n",rc,__LINE__);return false;} } while(0)
VkMemoryRequirements Device::imageRequirements(VkImage image,bool& dedicated)const{
    dedicated=false;
    if(!imageRequirements2){
        VkMemoryRequirements req{};
        vkGetImageMemoryRequirements(device,image,&req);
        return req;
    }
    VkImageMemoryRequirementsInfo2 info{VK_STRUCTURE_TYPE_IMAGE_MEMORY_REQUIREMENTS_INFO_2};
    info.image=image;
    VkMemoryDedicatedRequirements single{VK_STRUCTURE_TYPE_MEMORY_DEDICATED_REQUIREMENTS};
    VkMemoryRequirements2 req{VK_STRUCTURE_TYPE_MEMORY_REQUIREMENTS_2};
    req.pNext=&single;
    imageRequirements2(device,&info,&req);
    dedicated=single.requiresDedicatedAllocation;
    return req.memoryRequirements;
}
bool Device::allocateImage(VkImage image,U flags,VkDeviceMemory& block,U preferred){
    bool dedicated;
    const auto req=imageRequirements(image,dedicated);
    const VkImage exclusive=dedicated?image:VK_NULL_HANDLE;
    return (preferred && allocate(req,flags|preferred,block,exclusive)) ||
           allocate(req,flags,block,exclusive);
}
bool Device::allocate(VkMemoryRequirements req,U flags,VkDeviceMemory& result,VkImage exclusive,VkBuffer exclusiveBuffer){
    VkMemoryDedicatedAllocateInfo single{VK_STRUCTURE_TYPE_MEMORY_DEDICATED_ALLOCATE_INFO};
    single.image=exclusive;single.buffer=exclusiveBuffer;
    for(U i=0;!lost && i<memory.memoryTypeCount;++i){
        if(!(req.memoryTypeBits&(1u<<i)) || (memory.memoryTypes[i].propertyFlags&flags)!=flags)continue;
        VkMemoryAllocateInfo info{VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO};
        if(exclusive || exclusiveBuffer)info.pNext=&single;
        info.allocationSize=req.size;info.memoryTypeIndex=i;
        VkDeviceMemory block{};
        if(succeeded(vkAllocateMemory(device,&info,nullptr,&block))){
            result=block;
            return true;
        }
    }
    return false;
}
#if defined(__ANDROID__) || defined(SARIA_TEST_HEADLESS)
bool Device::createSurface(void* window){
#ifdef __ANDROID__
    VkAndroidSurfaceCreateInfoKHR si{VK_STRUCTURE_TYPE_ANDROID_SURFACE_CREATE_INFO_KHR};
    si.window=static_cast<ANativeWindow*>(window);
    return surfaceResult(vkCreateAndroidSurfaceKHR(instance,&si,nullptr,&surface));
#else
    (void)window;
    VkHeadlessSurfaceCreateInfoEXT si{VK_STRUCTURE_TYPE_HEADLESS_SURFACE_CREATE_INFO_EXT};
    auto make=reinterpret_cast<PFN_vkCreateHeadlessSurfaceEXT>(
        vkGetInstanceProcAddr(instance,"vkCreateHeadlessSurfaceEXT"));
    return make && surfaceResult(make(instance,&si,nullptr,&surface));
#endif
}
#endif
bool Device::init(void* window,U materialBudget,bool postProcessing){
    // Grass alone also needs a retained color target at display resolution.
    effects=postProcessing || resolution!=0 || (features&Grass);
    VkApplicationInfo app{VK_STRUCTURE_TYPE_APPLICATION_INFO};
    app.pApplicationName="Saria";
    app.apiVersion=VK_API_VERSION_1_1;
    VkInstanceCreateInfo create{VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO};
    create.pApplicationInfo=&app;
#if defined(__ANDROID__) || defined(SARIA_TEST_HEADLESS)
#ifdef __ANDROID__
    const char* extensions[]={VK_KHR_SURFACE_EXTENSION_NAME,VK_KHR_ANDROID_SURFACE_EXTENSION_NAME};
#else
    const char* extensions[]={VK_KHR_SURFACE_EXTENSION_NAME,VK_EXT_HEADLESS_SURFACE_EXTENSION_NAME};
#endif
    if(window){create.enabledExtensionCount=2;create.ppEnabledExtensionNames=extensions;}
#else
    if(window)return false;
#endif
    VK_TRY(vkCreateInstance(&create,nullptr,&instance));
#if defined(__ANDROID__) || defined(SARIA_TEST_HEADLESS)
    if(window && !createSurface(window))return false;
#endif
    U count{};
    VK_TRY(vkEnumeratePhysicalDevices(instance,&count,nullptr));
    if(!count)return false;
    std::vector<VkPhysicalDevice> devices(count);
    VK_TRY(vkEnumeratePhysicalDevices(instance,&count,devices.data()));
    for(auto physical:devices){
        vkGetPhysicalDeviceQueueFamilyProperties(physical,&count,nullptr);
        std::vector<VkQueueFamilyProperties> props(count);
        vkGetPhysicalDeviceQueueFamilyProperties(physical,&count,props.data());
        for(U i=0;i<count;++i){
            if(!(props[i].queueFlags&VK_QUEUE_GRAPHICS_BIT))continue;
            VkBool32 supported=VK_TRUE;
            if(surface && !surfaceResult(vkGetPhysicalDeviceSurfaceSupportKHR(physical,i,surface,&supported)))return false;
            if(supported){gpu=physical;family=i;timestampBits=props[i].timestampValidBits;break;}
        }
        if(gpu)break;
    }
    if(!gpu)return false;
    vkGetPhysicalDeviceMemoryProperties(gpu,&memory);
    const float priority=1;
    VkDeviceQueueCreateInfo qi{VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO};
    qi.queueFamilyIndex=family;qi.queueCount=1;qi.pQueuePriorities=&priority;
    VkDeviceCreateInfo di{VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO};
    di.queueCreateInfoCount=1;di.pQueueCreateInfos=&qi;
    const char* swap=VK_KHR_SWAPCHAIN_EXTENSION_NAME;
    if(surface){di.enabledExtensionCount=1;di.ppEnabledExtensionNames=&swap;}
    VkPhysicalDeviceFeatures available{},enabled{};
    vkGetPhysicalDeviceFeatures(gpu,&available);
    fogTraceSupported=(features&Mist) && available.fragmentStoresAndAtomics;
    enabled.fragmentStoresAndAtomics=fogTraceSupported;
    di.pEnabledFeatures=&enabled;
    VK_TRY(vkCreateDevice(gpu,&di,nullptr,&device));
    // Older Android Vulkan loaders may only expose the 1.0 entry points.
    VkPhysicalDeviceProperties properties{};
    vkGetPhysicalDeviceProperties(gpu,&properties);
#ifdef __ANDROID__
    vendorId=properties.vendorID;deviceId=properties.deviceID;driverVersion=properties.driverVersion;
#endif
    if(timestampBits && timestampBits<=64 && properties.limits.timestampPeriod>0){
        VkQueryPoolCreateInfo queries{VK_STRUCTURE_TYPE_QUERY_POOL_CREATE_INFO};
        queries.queryType=VK_QUERY_TYPE_TIMESTAMP;
        queries.queryCount=2;
        VkQueryPool poolHandle{};
        if(vkCreateQueryPool(device,&queries,nullptr,&poolHandle)==VK_SUCCESS){
            frameQueries=poolHandle;
            timestampPeriod=properties.limits.timestampPeriod;
        }
    }
    if(properties.apiVersion>=VK_API_VERSION_1_1){
        imageRequirements2=reinterpret_cast<PFN_vkGetImageMemoryRequirements2>(
            vkGetDeviceProcAddr(device,"vkGetImageMemoryRequirements2"));
        bufferRequirements2=reinterpret_cast<PFN_vkGetBufferMemoryRequirements2>(
            vkGetDeviceProcAddr(device,"vkGetBufferMemoryRequirements2"));
    }
    vkGetDeviceQueue(device,family,0,&queue);
    VkCommandPoolCreateInfo cp{VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO};
    cp.queueFamilyIndex=family;cp.flags=VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT;
    VK_TRY(vkCreateCommandPool(device,&cp,nullptr,&pool));
    VkCommandBufferAllocateInfo ca{VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO};
    ca.commandPool=pool;ca.commandBufferCount=1;
    VK_TRY(vkAllocateCommandBuffers(device,&ca,&cmd));
    VkFenceCreateInfo fi{VK_STRUCTURE_TYPE_FENCE_CREATE_INFO};fi.flags=VK_FENCE_CREATE_SIGNALED_BIT;
    VK_TRY(vkCreateFence(device,&fi,nullptr,&fence));
    pipelineStore.identify(properties);
    VkPipelineCacheCreateInfo cacheInfo{VK_STRUCTURE_TYPE_PIPELINE_CACHE_CREATE_INFO};
    auto cache=pipelineStore.load();
    cacheInfo.initialDataSize=cache.size();
    cacheInfo.pInitialData=cache.empty()?nullptr:cache.data();
    if(vkCreatePipelineCache(device,&cacheInfo,nullptr,&pipelineCache)==VK_SUCCESS)
        loadedBytes=U(cache.size());
    else {
        pipelineCache={};
        cacheInfo.initialDataSize=0;cacheInfo.pInitialData=nullptr;
        if(!cache.empty() && vkCreatePipelineCache(device,&cacheInfo,nullptr,&pipelineCache)!=VK_SUCCESS)
            pipelineCache={};
    }
    return resizeArena(arenas[0]) && targets(window) && setupFilters() && setupMaterials(materialBudget) && setup();
}
void Device::releaseArena(){
    if(mapped)vkUnmapMemory(device,allocation);
    vkDestroyBuffer(device,buffer,nullptr);
    vkFreeMemory(device,allocation,nullptr);
    buffer={};allocation={};mapped=nullptr;bufferBytes=0;
    resident.clear();used=0;images.clear();geometry.clear();
}
bool Device::resizeArena(Arena arena){
    // Build the replacement first. A declined shrink leaves every offset,
    // mapping and descriptor of the previous allocation usable.
    VkBuffer next{};
    VkDeviceMemory block{};
    void* data{};
    VkBufferCreateInfo bi{VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO};
    const U rootBytes=(features&Grass)?8*mib:0;
    bi.size=arena.end+rootBytes+(rootBytes?Meadow::indexBytes:0);
    const VkDeviceSize fogAt=(bi.size+255)&~VkDeviceSize(255);
    if(features&Mist)bi.size=fogAt+MistWorld::staging+probeBytes;
    // Large host review captures live beyond all persistent uploads. Android uses the swapchain.
    const VkDeviceSize captureAt=!surface && readbackBytes()>vertexAt ? (bi.size+255)&~VkDeviceSize(255) : 0;
    if(captureAt)bi.size=captureAt+readbackBytes();
    bi.usage=VK_BUFFER_USAGE_VERTEX_BUFFER_BIT|VK_BUFFER_USAGE_INDEX_BUFFER_BIT|
             VK_BUFFER_USAGE_STORAGE_BUFFER_BIT|VK_BUFFER_USAGE_TRANSFER_DST_BIT|VK_BUFFER_USAGE_TRANSFER_SRC_BIT;
    VK_TRY(vkCreateBuffer(device,&bi,nullptr,&next));
    VkMemoryRequirements req{};
    VkBuffer dedicated{};
    if(bufferRequirements2){
        VkBufferMemoryRequirementsInfo2 query{VK_STRUCTURE_TYPE_BUFFER_MEMORY_REQUIREMENTS_INFO_2};
        query.buffer=next;
        VkMemoryDedicatedRequirements single{VK_STRUCTURE_TYPE_MEMORY_DEDICATED_REQUIREMENTS};
        VkMemoryRequirements2 result{VK_STRUCTURE_TYPE_MEMORY_REQUIREMENTS_2};
        result.pNext=&single;
        bufferRequirements2(device,&query,&result);
        req=result.memoryRequirements;
        if(single.requiresDedicatedAllocation)dedicated=next;
    }else vkGetBufferMemoryRequirements(device,next,&req);
    const auto flags=VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT|VK_MEMORY_PROPERTY_HOST_COHERENT_BIT;
    bool shared{};
    auto reserve=[&]{
        shared=allocate(req,flags,block,{},dedicated);
        return shared || allocate(req,VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT,block,{},dedicated);
    };
    bool reserved=reserve();
    // A fence has retired every reference to the old buffer. A mandatory
    // growth may fit only after releasing it. Never sacrifice the live
    // allocation for an optional trim. No commands are recorded until a
    // replacement descriptor is bound and the placements have been rebuilt.
    if(!reserved && !lost && mapped && arena.end>bufferBytes){
        releaseArena();
        reserved=reserve();
    }
    // Some heaps require explicit cache maintenance. Map the allocation
    // including its padding so whole-range flushes cover the final atom.
    if(!reserved ||
       !succeeded(vkBindBufferMemory(device,next,block,0)) ||
       !succeeded(vkMapMemory(device,block,0,VK_WHOLE_SIZE,0,&data))){
        vkDestroyBuffer(device,next,nullptr);
        vkFreeMemory(device,block,nullptr);
        return false;
    }
    if(set){
        VkDescriptorBufferInfo storage{next,arena.pixels,arena.end-arena.pixels+rootBytes};
        VkWriteDescriptorSet write{VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET};
        write.dstSet=set;write.dstBinding=0;write.descriptorCount=1;
        write.descriptorType=VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
        write.pBufferInfo=&storage;
        vkUpdateDescriptorSets(device,1,&write,0,nullptr);
    }
    releaseArena();
    mistOffset=fogAt;
    readOffset=U(captureAt);
    buffer=next;allocation=block;mapped=static_cast<unsigned char*>(data);coherent=shared;
    if(filterSets[Depth])bindProbes();
    indexAt=arena.index;pixelsAt=arena.pixels;cacheAt=arena.cache;bufferBytes=arena.end;
    if(rootBytes){
        meadow.invalidateUploads();
        Meadow::writeIndices(mapped+bufferBytes+rootBytes);
    }
    // The sampled VkImage has separate storage. Its live tiles remain valid.
    return true;
}
bool Device::targets([[maybe_unused]] void* window){
    VkSemaphoreCreateInfo sem{VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO};
    if(surface){
        VkSurfaceCapabilitiesKHR caps{};
        if(!surfaceResult(vkGetPhysicalDeviceSurfaceCapabilitiesKHR(gpu,surface,&caps)))return false;
        U count{};
        if(!surfaceResult(vkGetPhysicalDeviceSurfaceFormatsKHR(gpu,surface,&count,nullptr)))return false;
        if(!count)return false;
        std::vector<VkSurfaceFormatKHR> formats(count);
        if(!surfaceResult(vkGetPhysicalDeviceSurfaceFormatsKHR(gpu,surface,&count,formats.data())))return false;
        auto chosen=formats.front();
        for(auto v:formats)if(v.format==format){chosen=v;break;}
        if(chosen.format==VK_FORMAT_UNDEFINED)chosen.format=format;
        if(pass && chosen.format!=format)return false;
        format=chosen.format;
        VkSwapchainCreateInfoKHR sc{VK_STRUCTURE_TYPE_SWAPCHAIN_CREATE_INFO_KHR};
        VkExtent2D size{};
#ifdef __ANDROID__
        if(window && (caps.currentExtent.width==UINT32_MAX || caps.currentExtent.height==UINT32_MAX)){
            auto* native=static_cast<ANativeWindow*>(window);
            const int w=ANativeWindow_getWidth(native),h=ANativeWindow_getHeight(native);
            if(w>0 && h>0)size={U(w),U(h)};
        }
#elif defined(SARIA_TEST_HEADLESS)
        size={width,height};
#endif
        if(!configureSwapchain(sc,caps,size)){
            stale=true;
            return false;
        }
        extent=sc.imageExtent;
        sc.surface=surface;sc.imageFormat=format;sc.imageColorSpace=chosen.colorSpace;
        sc.minImageCount=std::max(2u,caps.minImageCount);
        if(caps.maxImageCount)sc.minImageCount=std::min(sc.minImageCount,caps.maxImageCount);
        sc.imageArrayLayers=1;sc.imageUsage=VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT;
#if defined(ZELDA_LOCAL_RENDERER) || __has_include("mm_curves.inc")
        feedbackCopy=(caps.supportedUsageFlags&VK_IMAGE_USAGE_TRANSFER_SRC_BIT)!=0;
        if(feedbackCopy)sc.imageUsage|=VK_IMAGE_USAGE_TRANSFER_SRC_BIT;
#endif
        sc.compositeAlpha=static_cast<VkCompositeAlphaFlagBitsKHR>(caps.supportedCompositeAlpha&-caps.supportedCompositeAlpha);
        sc.presentMode=VK_PRESENT_MODE_FIFO_KHR;sc.clipped=VK_TRUE;
        if(!surfaceResult(vkCreateSwapchainKHR(device,&sc,nullptr,&chain)))return false;
        if(!surfaceResult(vkGetSwapchainImagesKHR(device,chain,&count,nullptr)))return false;
        std::vector<VkImage> images(count);
        if(!surfaceResult(vkGetSwapchainImagesKHR(device,chain,&count,images.data())))return false;
        outputs.resize(count);
        for(U i=0;i<count;++i){
            outputs[i].image=images[i];
            VK_TRY(vkCreateSemaphore(device,&sem,nullptr,&outputs[i].finished));
        }
        VK_TRY(vkCreateSemaphore(device,&sem,nullptr,&acquire));
    }else{
        VkImageCreateInfo image{VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO};
        image.imageType=VK_IMAGE_TYPE_2D;image.format=format;image.extent={extent.width,extent.height,1};
        image.mipLevels=image.arrayLayers=1;image.samples=VK_SAMPLE_COUNT_1_BIT;
        image.usage=VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT|VK_IMAGE_USAGE_TRANSFER_SRC_BIT;
        VK_TRY(vkCreateImage(device,&image,nullptr,&target));
        if(!allocateImage(target,0,imageMemory))return false;
        VK_TRY(vkBindImageMemory(device,target,imageMemory,0));
        outputs.resize(1);outputs[0].image=target;
    }
    // A single frame fence protects the shared depth target.
    VkImageCreateInfo z{VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO};
    // Lighting reconstructs normals from adjacent depth values. At high
    // render scales D16 can collapse entire runs of bark into one depth,
    // then advance by a whole step. Both compatible scene passes must
    // agree, including after swapchain recreation. Keep the sun atlas D16.
    if(!pass){
        sceneDepthFormat=VK_FORMAT_D16_UNORM;
        for(auto candidate:{VK_FORMAT_X8_D24_UNORM_PACK32,VK_FORMAT_D32_SFLOAT}){
            VkImageFormatProperties caps{};
            if(vkGetPhysicalDeviceImageFormatProperties(gpu,candidate,VK_IMAGE_TYPE_2D,
                VK_IMAGE_TILING_OPTIMAL,VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT |
                VK_IMAGE_USAGE_SAMPLED_BIT,0,&caps)==VK_SUCCESS &&
                caps.maxExtent.width>=extent.width && caps.maxExtent.height>=extent.height){
                sceneDepthFormat=candidate;break;
            }
        }
        // Preserve the authored offset in normalized depth units.
        depthSteps=sceneDepthFormat==VK_FORMAT_D16_UNORM?1.f:256.f;
    }
    z.imageType=VK_IMAGE_TYPE_2D;z.format=sceneDepthFormat;
    z.extent={extent.width,extent.height,1};
    z.mipLevels=z.arrayLayers=1;z.samples=VK_SAMPLE_COUNT_1_BIT;
    z.usage=VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT;
    // Only the final output depth is cleared and discarded in one pass.
    // The independently allocated scene depth must remain sampleable.
    constexpr U local=VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT;
    constexpr U lazy=local|VK_MEMORY_PROPERTY_LAZILY_ALLOCATED_BIT;
    for(U i=0;i<memory.memoryTypeCount;++i){
        if((memory.memoryTypes[i].propertyFlags&lazy)!=lazy)continue;
        VkImageFormatProperties caps{};
        const auto usage=z.usage|VK_IMAGE_USAGE_TRANSIENT_ATTACHMENT_BIT;
        if(vkGetPhysicalDeviceImageFormatProperties(gpu,z.format,z.imageType,z.tiling,usage,0,&caps)==VK_SUCCESS &&
           extent.width<=caps.maxExtent.width && extent.height<=caps.maxExtent.height)z.usage=usage;
        break;
    }
    VK_TRY(vkCreateImage(device,&z,nullptr,&depth));
    const bool transient=(z.usage&VK_IMAGE_USAGE_TRANSIENT_ATTACHMENT_BIT)!=0;
    if(!allocateImage(depth,local,depthMemory,transient?lazy:0))return false;
    VK_TRY(vkBindImageMemory(device,depth,depthMemory,0));
    VkImageViewCreateInfo zv{VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO};
    zv.image=depth;zv.format=z.format;zv.viewType=VK_IMAGE_VIEW_TYPE_2D;
    zv.subresourceRange={VK_IMAGE_ASPECT_DEPTH_BIT,0,1,0,1};
    VK_TRY(vkCreateImageView(device,&zv,nullptr,&depthView));
    VkAttachmentDescription color{};
    color.format=format;color.samples=VK_SAMPLE_COUNT_1_BIT;
    color.loadOp=VK_ATTACHMENT_LOAD_OP_CLEAR;color.storeOp=VK_ATTACHMENT_STORE_OP_STORE;
    color.stencilLoadOp=VK_ATTACHMENT_LOAD_OP_DONT_CARE;color.stencilStoreOp=VK_ATTACHMENT_STORE_OP_DONT_CARE;
    color.finalLayout=surface?VK_IMAGE_LAYOUT_PRESENT_SRC_KHR:VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL;
    VkAttachmentDescription attachments[]={color,color};
    attachments[1].format=z.format;
    attachments[1].storeOp=VK_ATTACHMENT_STORE_OP_DONT_CARE;
    attachments[1].finalLayout=VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL;
    VkAttachmentReference depthRef{1,attachments[1].finalLayout};
    VkAttachmentReference ref{0,VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL};
    VkSubpassDescription sub{};sub.colorAttachmentCount=1;sub.pColorAttachments=&ref;sub.pDepthStencilAttachment=&depthRef;
    VkSubpassDependency dep{0,VK_SUBPASS_EXTERNAL,
        VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT|VK_PIPELINE_STAGE_LATE_FRAGMENT_TESTS_BIT,
        VK_PIPELINE_STAGE_TRANSFER_BIT|VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT,
        VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT|VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT,
        VK_ACCESS_TRANSFER_READ_BIT|VK_ACCESS_SHADER_READ_BIT,0};
    VkRenderPassCreateInfo rp{VK_STRUCTURE_TYPE_RENDER_PASS_CREATE_INFO};
    rp.attachmentCount=2;rp.subpassCount=1;rp.pAttachments=attachments;rp.pSubpasses=&sub;
    rp.dependencyCount=1;rp.pDependencies=&dep;
    if(!pass)VK_TRY(vkCreateRenderPass(device,&rp,nullptr,&pass));
    attachments[0].finalLayout=VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
    attachments[1].finalLayout=VK_IMAGE_LAYOUT_DEPTH_STENCIL_READ_ONLY_OPTIMAL;
    attachments[1].storeOp=VK_ATTACHMENT_STORE_OP_STORE;
    if(!scenePass)VK_TRY(vkCreateRenderPass(device,&rp,nullptr,&scenePass));
    if(!resumePass && (features&(Ambient|Shadows|Mist))){
        // Compatible with the mesh pipelines. The color comes from the
        // lighting pass, while the depth is still the original scene's.
        VkAttachmentDescription load[]={attachments[0],attachments[1]};
        for(auto& a:load){
            a.loadOp=VK_ATTACHMENT_LOAD_OP_LOAD;
            a.initialLayout=a.finalLayout;
        }
        auto resume=rp;
        resume.pAttachments=load;
        VK_TRY(vkCreateRenderPass(device,&resume,nullptr,&resumePass));
    }
    rp.attachmentCount=1;sub.pDepthStencilAttachment=nullptr;
    rp.dependencyCount=0;rp.pDependencies=nullptr;
    if(!filterPass)VK_TRY(vkCreateRenderPass(device,&rp,nullptr,&filterPass));
    if(effects && !sunPass){
        VkAttachmentReference sunRef{0,VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL};
        sub.colorAttachmentCount=0;sub.pColorAttachments=nullptr;sub.pDepthStencilAttachment=&sunRef;
        attachments[1].format=VK_FORMAT_D16_UNORM;
        rp.pAttachments=&attachments[1];
        VK_TRY(vkCreateRenderPass(device,&rp,nullptr,&sunPass));
    }
    for(auto& output:outputs){
        VkImageViewCreateInfo view{VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO};
        view.image=output.image;view.format=format;view.viewType=VK_IMAGE_VIEW_TYPE_2D;
        view.subresourceRange={VK_IMAGE_ASPECT_COLOR_BIT,0,1,0,1};
        VK_TRY(vkCreateImageView(device,&view,nullptr,&output.view));
        VkFramebufferCreateInfo fb{VK_STRUCTURE_TYPE_FRAMEBUFFER_CREATE_INFO};
        VkImageView views[]={output.view,depthView};
        fb.renderPass=pass;fb.layers=1;fb.attachmentCount=2;fb.pAttachments=views;
        fb.width=extent.width;fb.height=extent.height;
        VK_TRY(vkCreateFramebuffer(device,&fb,nullptr,&output.framebuffer));
    }
    return true;
}
bool Device::setupMaterials(U budget){
    // A descriptor must be bound even when all texels are read from
    // storage. The last choice uses a one-pixel image for that case.
    for(U rows:{SampledImages::extent,SampledImages::extent/2,0u}){
        if(rows*SampledImages::extent*4>budget)continue;
        SampledImages replacement(rows);
        if(replaceMaterials(replacement))return true;
        if(lost)return false;
    }
    return false;
}
bool Device::replaceMaterials(SampledImages& replacement){
    VkImageCreateInfo im{VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO};
    im.imageType=VK_IMAGE_TYPE_2D;
    im.format=VK_FORMAT_R8G8B8A8_UNORM;
    const U rows=replacement.height();
    im.extent={rows?SampledImages::extent:1u,rows?rows:1u,1};
    im.mipLevels=im.arrayLayers=1;
    im.samples=VK_SAMPLE_COUNT_1_BIT;
    im.tiling=VK_IMAGE_TILING_OPTIMAL;
    im.usage=VK_IMAGE_USAGE_TRANSFER_DST_BIT|VK_IMAGE_USAGE_SAMPLED_BIT;
    VkImage image{};
    if(!succeeded(vkCreateImage(device,&im,nullptr,&image)))return false;
    VkImageViewCreateInfo view{VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO};
    view.image=image;view.viewType=VK_IMAGE_VIEW_TYPE_2D;view.format=im.format;
    view.subresourceRange={VK_IMAGE_ASPECT_COLOR_BIT,0,1,0,1};
    VkImageView next{};
    VkDeviceMemory block{};
    if(!allocateImage(image,VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT,block) ||
       !succeeded(vkBindImageMemory(device,image,block,0)) ||
       !succeeded(vkCreateImageView(device,&view,nullptr,&next))){
        vkDestroyImage(device,image,nullptr);
        vkFreeMemory(device,block,nullptr);
        return false;
    }

    // On a live device this runs only after the submission fence. Keep
    // the previous descriptor and placements valid until every step works.
    if(set){
        VkDescriptorImageInfo info{linear,next,VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL};
        VkWriteDescriptorSet write{VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET};
        write.dstSet=set;write.dstBinding=1;
        write.descriptorType=VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
        write.descriptorCount=1;write.pImageInfo=&info;
        vkUpdateDescriptorSets(device,1,&write,0,nullptr);
    }
    vkDestroyImageView(device,materialView,nullptr);
    vkDestroyImage(device,materialImage,nullptr);
    vkFreeMemory(device,materialMemory,nullptr);
    materialImage=image;
    materialView=next;
    materialMemory=block;
    readable=false;
    sampled=std::move(replacement);
    return true;
}
void Device::transferMaterials(){
    if(readable && transfers.empty())return;
    // Even the first UI-only frame must have a valid descriptor layout.
    VkImageMemoryBarrier barrier{VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER};
    barrier.image=materialImage;
    barrier.subresourceRange={VK_IMAGE_ASPECT_COLOR_BIT,0,1,0,1};
    barrier.srcQueueFamilyIndex=barrier.dstQueueFamilyIndex=VK_QUEUE_FAMILY_IGNORED;
    barrier.oldLayout=readable?VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL:VK_IMAGE_LAYOUT_UNDEFINED;
    barrier.srcAccessMask=readable?VK_ACCESS_SHADER_READ_BIT:0;
    VkPipelineStageFlags source=readable?VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT:VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT;
    if(!transfers.empty()){
        barrier.newLayout=VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
        barrier.dstAccessMask=VK_ACCESS_TRANSFER_WRITE_BIT;
        vkCmdPipelineBarrier(cmd,source,VK_PIPELINE_STAGE_TRANSFER_BIT,0,0,nullptr,0,nullptr,1,&barrier);
        vkCmdCopyBufferToImage(cmd,buffer,materialImage,barrier.newLayout,U(transfers.size()),transfers.data());
        source=VK_PIPELINE_STAGE_TRANSFER_BIT;
        barrier.oldLayout=barrier.newLayout;
        barrier.srcAccessMask=VK_ACCESS_TRANSFER_WRITE_BIT;
    }
    barrier.newLayout=VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
    barrier.dstAccessMask=VK_ACCESS_SHADER_READ_BIT;
    vkCmdPipelineBarrier(cmd,source,VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT,0,0,nullptr,0,nullptr,1,&barrier);
    readable=true;
}
#include "feedback.inc"
bool Device::setup(){
    constexpr auto type=VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
    VkDescriptorSetLayoutBinding bindings[]={
        {0,VK_DESCRIPTOR_TYPE_STORAGE_BUFFER,1,VK_SHADER_STAGE_FRAGMENT_BIT|VK_SHADER_STAGE_VERTEX_BIT,nullptr},
        {1,type,1,VK_SHADER_STAGE_FRAGMENT_BIT,nullptr},
#if defined(ZELDA_LOCAL_RENDERER) || __has_include("mm_curves.inc")
        {2,type,1,VK_SHADER_STAGE_FRAGMENT_BIT,nullptr},
#endif
    };
    VkDescriptorSetLayoutCreateInfo ds{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO};
    ds.bindingCount=std::size(bindings);ds.pBindings=bindings;
    VK_TRY(vkCreateDescriptorSetLayout(device,&ds,nullptr,&descriptorLayout));
    VkDescriptorPoolSize sizes[]={{VK_DESCRIPTOR_TYPE_STORAGE_BUFFER,1},{type,ds.bindingCount-1}};
    VkDescriptorPoolCreateInfo poolInfo{VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO};
    poolInfo.maxSets=1;poolInfo.poolSizeCount=2;poolInfo.pPoolSizes=sizes;
    VK_TRY(vkCreateDescriptorPool(device,&poolInfo,nullptr,&descriptors));
    VkDescriptorSetAllocateInfo sets{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO};
    sets.descriptorPool=descriptors;sets.descriptorSetCount=1;sets.pSetLayouts=&descriptorLayout;
    VK_TRY(vkAllocateDescriptorSets(device,&sets,&set));
    VkDescriptorBufferInfo storage{buffer,pixelsAt,bufferBytes-pixelsAt+((features&Grass)?8*mib:0)};
    VkDescriptorImageInfo image{linear,materialView,VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL};
    VkWriteDescriptorSet writes[std::size(bindings)]{};
    for(U i=0;i<ds.bindingCount;++i){
        writes[i].sType=VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
        writes[i].dstSet=set;writes[i].dstBinding=i;
        writes[i].descriptorCount=1;writes[i].descriptorType=bindings[i].descriptorType;
    }
    writes[0].pBufferInfo=&storage;writes[1].pImageInfo=&image;
#if defined(ZELDA_LOCAL_RENDERER) || __has_include("mm_curves.inc")
    if(!initFeedback())return false;
    VkDescriptorImageInfo history{linear,feedbackView,VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL};
    writes[2].pImageInfo=&history;
#endif
    vkUpdateDescriptorSets(device,ds.bindingCount,writes,0,nullptr);
    VkPushConstantRange range{VK_SHADER_STAGE_VERTEX_BIT|VK_SHADER_STAGE_FRAGMENT_BIT,0,sizeof(Draw::Constants)};
    VkPipelineLayoutCreateInfo lc{VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO};
    lc.setLayoutCount=1;lc.pSetLayouts=&descriptorLayout;lc.pushConstantRangeCount=1;lc.pPushConstantRanges=&range;
    VK_TRY(vkCreatePipelineLayout(device,&lc,nullptr,&layout));
    return true;
}
// Called only for validated indexed draws. Keep every alpha or border
// discard and every additional image on the general shader.
static U pipelineIndex(const Frame& frame,const Draw& d){
#if defined(ZELDA_LOCAL_RENDERER) || __has_include("simple_materials.inc")
#ifdef ZELDA_LOCAL_RENDERER
    const auto& simple=zelda::renderer::simple;
#else
    static constexpr bool simple[]={
#include "simple_materials.inc"
    };
#endif
    if((d.params.flags&materialFlag) && ((d.sampling>>8)&3)!=3 && ((d.sampling>>10)&3)!=3){
        auto* m=frame.pixels.data()+materialAt(d.params.flags);
        if(m[0]<std::size(simple) && simple[m[0]] && m[1]==7 && !(m[2]&1) &&
           !m[layerStart+layerWords+1] && !m[layerStart+2*layerWords+1])
            return d.mode<SceneModes+materialBaseCount ? d.mode+materialCount : d.mode;
    }
#else
    (void)frame;
#endif
#if defined(ZELDA_LOCAL_RENDERER) || __has_include("material_routes.inc")
    if(d.params.flags&materialFlag){
#ifdef ZELDA_LOCAL_RENDERER
        const auto& routes=zelda::renderer::routes;
#else
        struct Route {U limit,next;};
        static constexpr Route routes[]={
#include "material_routes.inc"
        };
        static_assert(std::size(routes)==materialCount);
#endif
        const U program=frame.pixels[materialAt(d.params.flags)];
        U slot=d.mode-SceneModes;
        while(program>routes[slot].limit)slot=routes[slot].next;
        return SceneModes+slot;
    }
#endif
    return d.mode;
}
bool Device::savePipelines(){
    if(!pipelineCache || pipelineStore.path.empty() || !warmDone)return false;
    size_t bytes=0;
    if(vkGetPipelineCacheData(device,pipelineCache,&bytes,nullptr)!=VK_SUCCESS ||
       bytes>PipelineStore::limit || bytes<=sizeof(VkPipelineCacheHeaderVersionOne))return false;
    std::vector<unsigned char> data(bytes);
    if(vkGetPipelineCacheData(device,pipelineCache,&bytes,data.data())!=VK_SUCCESS)return false;
    data.resize(bytes);
    return pipelineStore.save(data);
}
bool Device::warmStep(U batch){
    if(warmDone==warmTotal)return true;
    if(!batch || !layout || lost)return false;
    const U end=warmDone+std::min(warmTotal-warmDone,batch);
    if(!preparePipelines(nullptr,end))return false;
    warmDone=end;
    return true;
}
bool Device::preparePipelines(const Frame* frame,U end){
    // Warm-up and fallback share the same creation code, including blend,
    // depth, culling, specialization and render-pass compatibility.
    bool ui[32][2]{},scene[SceneModes+2*materialCount]{};
    bool missing=(effects && (features&Shadows) && !caster) || ((features&Grass) && (!blades || !cards));
    if(!frame){
        // First-use order from verification/fresh12/plan.py. Only the
        // order is profiled. The tail covers every other state exactly once.
        static constexpr auto order=[]{
            std::array<U,warmTotal> ids{};
            std::array<bool,warmTotal> seen{};
            U n=0;
            auto add=[&](U id){if(id<warmTotal && !seen[id]){ids[n++]=id;seen[id]=true;}};
            if constexpr(materialCount==372 && materialBaseCount==58){
                for(U id:{19,90,72,18,133,134,145,144,143,129,444,50,185,225,182,87,
                          89,88,52,70,209,44,141,135,147,84,442,139,204,150,132,
                          73,128,138,153,71,159,42})add(id);
            }
            for(U i=0;i<warmTotal;++i)add(i);
            return ids;
        }();
        for(U n=warmDone;n<end;++n){
            const U i=order[n];
            if(i<64)ui[i/2][i%2]=!uiPipeline[i/2][i%2];
            else scene[i-64]=!scenePipeline[i-64];
        }
        missing=true;
    }else{
        if(warmDone==warmTotal)return true;
        for(const auto& d:frame->draws){
            if(!visible(d))continue;
            if(d.params.flags&1){
                const U index=pipelineIndex(*frame,d);
                if(!scenePipeline[index] && !unavailable[index])missing=scene[index]=true;
            }else{
                const U list=(d.params.flags>>1)&1;
                if(!uiPipeline[d.uiState][list])missing=ui[d.uiState][list]=true;
            }
        }
        if(!missing)return true;
        ++runtimeMisses;
    }
    mark(Step::Pipelines);
    struct Modules {
        VkDevice device;
        std::unordered_map<std::string_view,VkShaderModule> values;
        ~Modules(){
            for(auto [_,shader]:values)vkDestroyShaderModule(device,shader,nullptr);
        }
    } modules{device,{}};
    VkPipelineShaderStageCreateInfo shaders[2]{};
    auto stage=[&](U i,const char* name){
        auto& module=modules.values[name];
        if(!module){
            U bytes{};
            VkShaderModuleCreateInfo sc{VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO};
            sc.pCode=saria_shader(name,&bytes);sc.codeSize=bytes;
            if(!sc.pCode)return false;
            VK_TRY(vkCreateShaderModule(device,&sc,nullptr,&module));
        }
        shaders[i].sType=VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
        shaders[i].stage=i?VK_SHADER_STAGE_FRAGMENT_BIT:VK_SHADER_STAGE_VERTEX_BIT;
        shaders[i].module=module;shaders[i].pName="main";
        return true;
    };
    if(!stage(0,"custom/ui.vert"))return false;
    VkVertexInputBindingDescription stream{0,sizeof(Vertex),VK_VERTEX_INPUT_RATE_VERTEX};
    VkVertexInputAttributeDescription attributes[]={{0,0,VK_FORMAT_R32G32B32_SFLOAT,offsetof(Vertex,position)},
        {1,0,VK_FORMAT_R32G32B32A32_SFLOAT,offsetof(Vertex,color)},
        {2,0,VK_FORMAT_R32G32_SFLOAT,offsetof(Vertex,uv)},
        {3,0,VK_FORMAT_R8G8B8A8_UINT,offsetof(Vertex,joints)},
        {4,0,VK_FORMAT_R8G8B8A8_UNORM,offsetof(Vertex,weights)},
        {5,0,VK_FORMAT_R8G8B8A8_SNORM,offsetof(Vertex,normal)},
        {6,0,VK_FORMAT_R32G32_SFLOAT,offsetof(Vertex,uv1)}};
    VkPipelineVertexInputStateCreateInfo vi{VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO};
    vi.vertexBindingDescriptionCount=1;vi.pVertexBindingDescriptions=&stream;
    vi.vertexAttributeDescriptionCount=std::size(attributes);vi.pVertexAttributeDescriptions=attributes;
    VkPipelineInputAssemblyStateCreateInfo ia{VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO};
    ia.topology=VK_PRIMITIVE_TOPOLOGY_TRIANGLE_STRIP;
    VkPipelineViewportStateCreateInfo vs{VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO};
    vs.viewportCount=vs.scissorCount=1;
    VkPipelineRasterizationStateCreateInfo rs{VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO};
    rs.lineWidth=1;
    VkPipelineMultisampleStateCreateInfo ms{VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO};
    ms.rasterizationSamples=VK_SAMPLE_COUNT_1_BIT;
    VkPipelineColorBlendAttachmentState blend{};
    blend.colorWriteMask=15;blend.blendEnable=VK_TRUE;
    blend.srcColorBlendFactor=VK_BLEND_FACTOR_SRC_ALPHA;blend.srcAlphaBlendFactor=VK_BLEND_FACTOR_ONE;
    blend.dstColorBlendFactor=blend.dstAlphaBlendFactor=VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA;
    VkPipelineColorBlendStateCreateInfo cb{VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO};
    cb.attachmentCount=1;cb.pAttachments=&blend;
    VkDynamicState states[]={VK_DYNAMIC_STATE_VIEWPORT,VK_DYNAMIC_STATE_SCISSOR,
                             VK_DYNAMIC_STATE_DEPTH_BIAS,VK_DYNAMIC_STATE_BLEND_CONSTANTS};
    VkPipelineDynamicStateCreateInfo dynamic{VK_STRUCTURE_TYPE_PIPELINE_DYNAMIC_STATE_CREATE_INFO};
    dynamic.dynamicStateCount=2;dynamic.pDynamicStates=states;
    VkGraphicsPipelineCreateInfo pc{VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO};
    pc.stageCount=2;pc.pStages=shaders;pc.pVertexInputState=&vi;pc.pInputAssemblyState=&ia;
    pc.pViewportState=&vs;pc.pRasterizationState=&rs;pc.pMultisampleState=&ms;
    pc.pColorBlendState=&cb;pc.pDynamicState=&dynamic;pc.layout=layout;pc.renderPass=pass;
    VkPipelineDepthStencilStateCreateInfo depthState{VK_STRUCTURE_TYPE_PIPELINE_DEPTH_STENCIL_STATE_CREATE_INFO};
    pc.pDepthStencilState=&depthState;
    // The live UI descriptor controls blending and depth independently.
    // US Rev 1 uses the tables at 0x4e07e0 and 0x4e0870 for both topologies.
    rs.frontFace=VK_FRONT_FACE_COUNTER_CLOCKWISE;
    dynamic.dynamicStateCount=3;
    rs.depthBiasEnable=VK_TRUE;
    // Only the offscreen lighting pass consumes this channel. Preserve the
    // original RGB equations. Multiplicative decals tint the receiver itself
    // and must not erase its AO, even when their texture has opaque alpha.
    auto receiverCoverage=[&]{
        if(!(features&Ambient) || !blend.blendEnable)return;
        blend.alphaBlendOp=VK_BLEND_OP_ADD;
        blend.srcAlphaBlendFactor=VK_BLEND_FACTOR_ZERO;
        blend.dstAlphaBlendFactor=blend.srcColorBlendFactor==VK_BLEND_FACTOR_DST_COLOR?
            VK_BLEND_FACTOR_ONE:VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA;
    };
    for(U state=0;state<std::size(uiPipeline);++state){
        U equation=state&3,depth=(state>>2)&3;
        rs.cullMode=(state&16)?VK_CULL_MODE_BACK_BIT:VK_CULL_MODE_NONE;
        depthState.depthTestEnable=depth!=2;
        depthState.depthWriteEnable=depth==0 || depth==3;
        depthState.depthCompareOp=depth==3?VK_COMPARE_OP_ALWAYS:VK_COMPARE_OP_LESS;
        blend.blendEnable=equation!=0;
        blend.srcAlphaBlendFactor=VK_BLEND_FACTOR_SRC_ALPHA;
        blend.dstColorBlendFactor=blend.dstAlphaBlendFactor=equation>=2?
            VK_BLEND_FACTOR_ONE:VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA;
        blend.colorBlendOp=blend.alphaBlendOp=equation==3?VK_BLEND_OP_REVERSE_SUBTRACT:VK_BLEND_OP_ADD;
        receiverCoverage();
        for(U list=0;list<2;++list){
            if(!ui[state][list])continue;
            if(!stage(1,materialCount?"port/ui-materials.frag":"custom/ui.frag"))return false;
            ia.topology=list?VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST:VK_PRIMITIVE_TOPOLOGY_TRIANGLE_STRIP;
#ifdef __ANDROID__
        stages.add(10000+2*state+list);
#endif
            VK_TRY(compilePipeline(pc,&uiPipeline[state][list],U(state*16+list),"UI pipeline",pipelineCache));
        }
    }
    dynamic.dynamicStateCount=2;
    rs.depthBiasEnable=VK_FALSE;
    rs.cullMode=VK_CULL_MODE_NONE;
    blend.blendEnable=VK_TRUE;
    blend.colorBlendOp=blend.alphaBlendOp=VK_BLEND_OP_ADD;
    blend.srcAlphaBlendFactor=VK_BLEND_FACTOR_ONE;
    blend.dstColorBlendFactor=blend.dstAlphaBlendFactor=VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA;
    ia.topology=VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST;
    depthState.depthTestEnable=depthState.depthWriteEnable=VK_TRUE;
    depthState.depthCompareOp=VK_COMPARE_OP_LESS_OR_EQUAL;
    for(U mode=0;mode<SceneModes;++mode){
        if(!scene[mode])continue;
        if(!stage(1,"custom/ui.frag"))return false;
        depthState.depthTestEnable=mode!=Overlay;
        depthState.depthWriteEnable=mode==Solid;
        blend.srcAlphaBlendFactor=VK_BLEND_FACTOR_ONE;
        blend.dstAlphaBlendFactor=VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA;
        blend.srcColorBlendFactor=mode==Multiply?VK_BLEND_FACTOR_DST_COLOR:
                                  mode==ColorAdd?VK_BLEND_FACTOR_SRC_COLOR:VK_BLEND_FACTOR_SRC_ALPHA;
        blend.dstColorBlendFactor=mode==Multiply?VK_BLEND_FACTOR_ZERO:
            (mode==Additive || mode==ColorAdd)?VK_BLEND_FACTOR_ONE:VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA;
        if(mode!=Solid)receiverCoverage();
#ifdef __ANDROID__
        stages.add(mode);
#endif
        VK_TRY(compilePipeline(pc,&scenePipeline[mode],mode,"scene pipeline",pipelineCache));
    }
    // State combinations are selected offline from the source assets.
    // The two clip-space axes are exchanged by the vertex shader.
    rs.frontFace=VK_FRONT_FACE_COUNTER_CLOCKWISE;
    rs.depthBiasEnable=VK_TRUE;
    dynamic.dynamicStateCount=std::size(states);
    for(U slot=0;slot<2*materialCount;++slot){
        if(!scene[SceneModes+slot] || unavailable[SceneModes+slot])continue;
        const U i=slot<materialCount?slot:slot-materialCount;
        if(!stage(1,slot<materialCount?materialShaders[i]:"port/simple.frag"))return false;
        const auto& state=materialStates[i];
        rs.cullMode=state.cull==2?VK_CULL_MODE_FRONT_BIT:
                    state.cull?VK_CULL_MODE_BACK_BIT:VK_CULL_MODE_NONE;
        depthState.depthTestEnable=state.depth;
        depthState.depthWriteEnable=state.write;
        depthState.depthCompareOp=VkCompareOp(state.compare);
        // Blends leave the old depth behind. Attenuate its AO only at
        // fragments that survive the game's alpha and depth tests.
        blend.colorWriteMask=!(features&Ambient) && state.blend && state.depth && !state.write?7:15;
        blend.blendEnable=state.blend;
        blend.srcColorBlendFactor=VkBlendFactor(state.source);
        blend.dstColorBlendFactor=VkBlendFactor(state.destination);
        blend.colorBlendOp=VkBlendOp(state.operation);
        blend.alphaBlendOp=VK_BLEND_OP_ADD;
        blend.srcAlphaBlendFactor=VK_BLEND_FACTOR_ONE;
        blend.dstAlphaBlendFactor=VK_BLEND_FACTOR_ZERO;
        receiverCoverage();
#ifdef __ANDROID__
        stages.add(SceneModes+slot);
#endif
        const U id=SceneModes+slot;
        const VkResult result=compilePipeline(pc,&scenePipeline[id],id,"scene pipeline",pipelineCache);
#ifdef TERMINA_SESSION
        // Never substitute a pipeline with different descriptor or depth state.
        // Let the existing device recovery handle memory and device failures.
        if(result==VK_ERROR_UNKNOWN || result==VK_ERROR_FEATURE_NOT_PRESENT){
            unavailable[id]=true;
            fprintf(stderr,"Unavailable material pipeline %u (%d)\n",id,result);
            continue;
        }
#endif
        VK_TRY(result);
    }
    dynamic.dynamicStateCount=2;
    rs.cullMode=VK_CULL_MODE_NONE;
    rs.depthBiasEnable=VK_FALSE;
    blend.colorWriteMask=15;
    blend.blendEnable=VK_FALSE;
    depthState.depthTestEnable=depthState.depthWriteEnable=VK_TRUE;
    depthState.depthCompareOp=VK_COMPARE_OP_LESS;
    if(effects && (features&Shadows) && !caster){
        // Keep the same pose and projection math, without lighting or UV work.
        if(!stage(0,"port/caster.vert"))return false;
        pc.stageCount=1;pc.renderPass=sunPass;cb.attachmentCount=0;
#ifdef __ANDROID__
        stages.add(20000);
#endif
        VK_TRY(compilePipeline(pc,&caster,0,"caster pipeline",pipelineCache));
        // Use the normal material transform and texture alpha comparison
        // for perforated geometry only. Solids keep the depth-only fast path.
        pc.stageCount=2;
        if(!stage(0,"custom/ui.vert") || !stage(1,"custom/ui.frag"))return false;
        VK_TRY(compilePipeline(pc,&cutoutCaster,0,"cutout caster",pipelineCache));
    }
    if((features&Grass) && (!blades || !cards)){
        pc.stageCount=2;pc.renderPass=pass;cb.attachmentCount=1;
        if(!stage(0,"port/meadow.vert") || !stage(1,"port/meadow.frag"))return false;
        vi.vertexBindingDescriptionCount=vi.vertexAttributeDescriptionCount=0;
        // Specialize both stages. Ribbon fragments have no discard path,
        // so mobile GPUs can reject hidden blades before material shading.
        VkSpecializationMapEntry entry{0,0,sizeof(VkBool32)};
        VkBool32 card=VK_FALSE;
        VkSpecializationInfo spec{1,&entry,sizeof(card),&card};
        shaders[0].pSpecializationInfo=shaders[1].pSpecializationInfo=&spec;
#ifdef __ANDROID__
        if(!blades)stages.add(20001);
#endif
        if(!blades)VK_TRY(compilePipeline(pc,&blades,0,"blades pipeline",pipelineCache));
        card=VK_TRUE;
#ifdef __ANDROID__
        if(!cards)stages.add(20002);
#endif
        if(!cards)VK_TRY(compilePipeline(pc,&cards,0,"cards pipeline",pipelineCache));
    }
    return true;
}
// The same submission fence protects this small staging tail and the atlas.
void Device::uploadMist(const Frame& frame,size_t sceneEnd,const float (&view)[3][4]){
    const auto& feet=frame.mist;
    unsigned char* data=mapped+mistOffset;
    // Skip the field entirely in rooms without any candidate terrain.
    const auto candidates=std::span(frame.draws).first(sceneEnd);
    const bool eligible=lightParameters[30]>=1.f && feet.density>0 &&
        std::any_of(candidates.begin(),candidates.end(),[&](const Draw& d){
            if(d.screen || d.bones || d.params.projection[3][2]>=-.25f)return false;
            return meadow.fogFloors.contains(d.params.texel) || meadow.sources.contains(d.params.texel);
        });
    std::array<VkBufferImageCopy,MistWorld::batch+5> copies{};
    U num=0;
    auto add=[&](int x,int y,U w,U h,int offset){
        auto& c=copies[num++];
        c.bufferOffset=mistOffset+offset;
        c.imageSubresource={VK_IMAGE_ASPECT_COLOR_BIT,0,0,1};
        c.imageOffset={x,y,0};c.imageExtent={w,h,1};
    };
    add(0,96,96,192,4*MistField::count);
    add(0,384,7,1,16*MistField::count);
    if(eligible)mistTrace|=1u<<20;
    if(lightParameters[30]>=1.f && feet.actor && feet.density>0){
        if(mistWorld.scene!=feet.scene || !(mistWorld.water==feet.water)){
            // Flooded and drained rooms can reuse the same floor meshes.
            mistWorld.reset(feet.scene);
            mistWorld.water=feet.water;
            mistField.ready=mistVisible=false;
            mistUploaded=false;
        }
        if(!eligible && !mistWorld.resident && mistUploaded){
            lightParameters[30]=0;mistField.ready=false;mistVisible=false;return;
        }
        const bool advanced=mistField.step(feet,lightParameters,data);
        if(mistField.hasWake){
            add(0,0,96,96,0);
            add(0,480,96,96,20*MistField::count);
        }else lightParameters[30]=3.f;
        mistTrace|=(U(advanced)<<21)|(U(mistField.stepping)<<22);
        if(!advanced){
            if(!mistVisible)lightParameters[30]=0;
            return;
        }
        WorldTerrain terrain{mistWorld,view};
        terrain.focus(feet,picture.mistRange);
        if(eligible)meadow.prepare(frame,assets,0,false,1,1,sceneEnd,0,false,&terrain);
        float meta[]={float(MistField::anchor(feet.x)),float(MistField::anchor(feet.z)),
                      float(picture.mistHeight),feet.y,picture.mistDensity*feet.density,picture.mistRange,
                      MistField::coverageShift(picture.mistCoverage)};
        std::memcpy(data+4*4*MistField::count,meta,sizeof(meta));
        // Keep the sparse table resident until tiles actually change.
        U uploaded=0;
        if(!mistUploaded || std::any_of(mistWorld.tiles.begin(),mistWorld.tiles.end(),
                                        [](const auto& tile){return tile.dirty;})){
            add(0,896,128,128,MistField::bytes);
            uploaded=mistWorld.stage(data,[&](int x,int y,int offset){add(x,y,64,64,offset);});
        }
        mistVisible=mistWorld.resident>0;
        int cx=int(std::round(feet.x/6)),cz=int(std::round(feet.z/6));
        U cover=0;
        for(int z=cz-2;z<=cz+2;++z)for(int x=cx-2;x<=cx+2;++x)
            cover=std::max(cover,mistWorld.cover(x,z));
        mistCells[0]=mistWorld.resident;mistCells[1]=uploaded;
        mistCells[2]=U(mistWorld.tiles.size())-mistWorld.resident;
        mistCells[3]=mistWorld.overflow;mistCells[4]=cover;
        mistTrace|=(std::min(15u,(cover+15)/16)<<23)|
                    (std::min(15u,U(mistField.peak*32.f+.5f))<<28);
        if(!mistVisible)lightParameters[30]=0;
    }else{
        lightParameters[30]=0;
        mistField.ready=false;
        if(mistUploaded)return;
        std::memset(data,0,MistField::bytes+MistWorld::tableBytes);
    }
    VkImageMemoryBarrier b{VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER};
    b.srcQueueFamilyIndex=b.dstQueueFamilyIndex=VK_QUEUE_FAMILY_IGNORED;
    b.image=layers[FogMap].image;
    b.subresourceRange={VK_IMAGE_ASPECT_COLOR_BIT,0,1,0,1};
    b.oldLayout=mistUploaded?VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL:VK_IMAGE_LAYOUT_UNDEFINED;
    b.srcAccessMask=mistUploaded?VK_ACCESS_SHADER_READ_BIT:0;
    b.newLayout=VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
    b.dstAccessMask=VK_ACCESS_TRANSFER_WRITE_BIT;
    vkCmdPipelineBarrier(cmd,VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT,VK_PIPELINE_STAGE_TRANSFER_BIT,
                         0,0,nullptr,0,nullptr,1,&b);
    vkCmdCopyBufferToImage(cmd,buffer,b.image,b.newLayout,num,copies.data());
    b.oldLayout=b.newLayout;b.newLayout=VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
    b.srcAccessMask=VK_ACCESS_TRANSFER_WRITE_BIT;b.dstAccessMask=VK_ACCESS_SHADER_READ_BIT;
    vkCmdPipelineBarrier(cmd,VK_PIPELINE_STAGE_TRANSFER_BIT,VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT,
                         0,0,nullptr,0,nullptr,1,&b);
    mistUploaded=true;
}

// The previous fence has completed before any cache writes. If the arena
// fills, restart the upload once with just the current frame's working set.
bool Device::upload(const Frame& frame){
    Wide vertices=frame.vertices.size(),indices=frame.indices.size(),pixels=frame.pixels.size();
    for(const auto& g:frame.meshes){
        vertices+=g->vertices.size();
        indices+=g->indices.size();
    }
    for(const auto& image:frame.atlases){
        if(!image)return false;
        pixels+=image->size();
    }
    if(vertices>GeometryCache::maxVertices || indices>GeometryCache::maxIndices ||
       pixels>ImageCache::capacity)return false;
    bool replaced=false;
    if(trimPending && sampled.height()==SampledImages::extent){
        SampledImages small(SampledImages::extent/2);
        // Don't evict an active scene into storage to service a trim.
        replaced=small.plan(frame,screenMask()) && replaceMaterials(small);
        if(lost)return false;
    }
    if(!replaced)sampled.plan(frame,screenMask());
    transfers.clear();
    // Direct reads and transient image transfers share the tail. Calculate
    // the live set before placing anything so a resize cannot strand writes
    // in the old mapping. A reused address covers its longest requested span.
    Wide total{};
    for(unsigned attempt=0;attempt<2;++attempt){
        required.clear();
        total=sampled.stagingBytes();
        auto need=[&](U image,U words){
            if(!(image&preparedTexture))return;
            auto& size=required[image];
            const U bytes=4*words;
            if(bytes>size){total+=bytes-size;size=bytes;}
        };
        for(const auto& draw:frame.draws){
            if(!visible(draw))continue;
            const auto& p=draw.params;
            if(!sampled.origin(draw))need(p.texel,p.width*p.height);
            if(U offset=uiOffset(p.flags)){
                const auto* second=frame.pixels.data()+offset;
                if(second[1] && !sampled.origin(sampled.ui(second)))
                    need(second[0],second[1]*second[2]);
            }
            if(p.flags&materialFlag){
                auto* data=frame.pixels.data()+materialAt(p.flags);
                for(U i=0;i<3;++i){
                    const auto* mip=data+mipStart+4*i;
                    const auto* layer=data+layerStart+i*layerWords;
                    if(mip[1] && !sampled.origin(sampled.chain(layer,mip)))need(mip[0],mip[1]);
                    if(i && layer[1] && !sampled.origin(sampled.secondary(layer)))
                        need(layer[0],layer[1]*layer[2]);
                }
            }
        }
        if(total<=largest.end-largest.cache)break;
        if(attempt)return false;
        // Omit atlas borders for unusually large sets of distinct images.
        sampled.clear();
    }
    if(hd.pack){
        hd.active.clear();
        for(const auto& draw:frame.draws){
            const auto& p=draw.params;
            if(!visible(draw) || !(p.flags&materialFlag))continue;
            hd.request(p.texel,p.width,p.height,total,largest.end-largest.cache,required);
            auto* layer=frame.pixels.data()+materialAt(p.flags)+layerStart;
            for(U i=1;i<3;++i){
                layer+=layerWords;
                if(layer[1])hd.request(layer[0],layer[1],layer[2],total,largest.end-largest.cache,required);
            }
        }
    }
    // A successful atlas plan places all drawable snapshot layers,
    // including nearest-filtered ones. Only the fallback needs storage.
    if(sampled.snapshotsPlaced())pixels=frame.pixels.size();
    for(const auto arena:arenas){
        if(vertices*sizeof(Vertex)>arena.index-vertexAt ||
           indices*sizeof(uint16_t)>arena.pixels-arena.index ||
           pixels*4>arena.cache-arena.pixels || total>arena.end-arena.cache)continue;
        if(arena.end>bufferBytes){
            if(!resizeArena(arena)){sampled.clear();return false;}
        }else if(trimPending && arena.end<bufferBytes){
            // Shrinking is optional. Keep the larger allocation if the
            // driver cannot temporarily hold both buffers.
            if(!resizeArena(arena) && lost)return false;
        }
        break;
    }
    trimPending=false;
    const U end=bufferBytes-sampled.stagingBytes();
    auto missing=[&](U image,U bytes){
        const auto it=resident.find(image);
        return it==resident.end() || it->second.bytes<bytes;
    };
    Wide occupied=used;
    for(auto [image,bytes]:required)if(missing(image,bytes))occupied+=bytes;
    if(occupied>end-cacheAt){resident.clear();used=0;}
    for(auto [image,bytes]:required)if(missing(image,bytes)){
        const auto* src=(image&preparedTexture)?assets.data+4ull*(image&~preparedTexture):
            hd.active.at(image|preparedTexture).texture->pixels;
        std::memcpy(mapped+cacheAt+used,src,bytes);
        resident.insert_or_assign(image,Location{(cacheAt+used-pixelsAt)/4,bytes});
        uploaded+=bytes;used+=bytes;
    }
    if(hd.pack)hd.resolve(resident);
    atlasUploaded+=sampled.stage(assets.data,mapped+end,[&](U offset,U x,U y,U w,U h){
        VkBufferImageCopy copy{};
        copy.bufferOffset=end+offset;
        copy.imageSubresource={VK_IMAGE_ASPECT_COLOR_BIT,0,0,1};
        copy.imageOffset={int(x),int(y),0};
        copy.imageExtent={w,h,1};
        transfers.push_back(copy);
    });
    uploaded+=sampled.stagingBytes();
    sampledUploaded+=sampled.stagingBytes();
    return true;
}
bool Device::render(const Frame& frame,bool generated){
    ++renderNumber;renderScene=frame.mist.actor?frame.mist.scene:~0u;
    queued=false;
    probeReady=probeSubmitted=false;
    mistTrace=frame.mist.actor?((1u<<18)|(U(frame.mist.grounded)<<19)):0;
    mark(Step::Validate);
    // Transitions can submit just a framebuffer clear. Run the normal pass
    // so the clear reaches the window and previous-frame history is retired.
    // Only submissions with draws actually require a geometry source.
    if(lost || !layout || outputs.empty() ||
       (!frame.draws.empty() && frame.vertices.empty() && frame.meshes.empty()) ||
       frame.vertices.size()>GeometryCache::maxVertices ||
       frame.indices.size()>GeometryCache::maxIndices || frame.pixels.size()>4194304)return false;
    for(const auto& g:frame.meshes)if(!g || g->vertices.empty() || g->indices.empty())return false;
    auto validImage=[&](U image,U width,U height){
        // HD snapshots include 2048x1200 plates. Native and
        // prepared textures retain the original 1024-pixel limit.
        const bool atlas=(image&atlasTexture) && !(image&preparedTexture);
        if(width>(atlas?2048u:1024u) || height>(atlas?1200u:1024u) || bool(width)!=bool(height))return false;
        const Wide size=Wide(width)*height;
        if(image&preparedTexture)
            return assets.data && size && 4*((image&~preparedTexture)+size)<=assets.bytes;
        if(image&atlasTexture){
            U slot=image&~atlasTexture;
            return slot<frame.atlases.size() && frame.atlases[slot] && frame.atlases[slot]->size()==size;
        }
        return image+size<=frame.pixels.size();
    };
    for(const auto& d:frame.draws){
        const bool indexed=d.params.flags&1;
        if(!indexed && d.uiState>=std::size(uiPipeline))return false;
        const U palette=indexed?(d.params.flags>>2)&paletteMask:0;
        if((d.params.flags&litFlag) && (palette<=lightWords || palette-1>frame.pixels.size() ||
           bool(d.params.flags&rigidLightFlag)==bool(d.bones)))return false;
        if(d.params.flags&materialFlag){
            if(!indexed || d.mode<SceneModes || d.mode>=SceneModes+materialCount ||
               palette-1>frame.pixels.size() ||
               palette<=materialWords+((d.params.flags&litFlag)?lightWords:0) ||
               bool(d.params.flags&rigidLightFlag)==bool(d.bones))return false;
            const U fog=frame.pixels[materialAt(d.params.flags)+fogIndex];
            if(fog && Wide(fog)-1+fogWords>frame.pixels.size())return false;
            const U base=materialAt(d.params.flags)+layerStart;
            for(U i=0;i<3;++i){
                const auto* mip=frame.pixels.data()+materialAt(d.params.flags)+mipStart+4*i;
                if(!mip[1])continue;
                const U levels=mip[2]&255;
                const auto* layer=frame.pixels.data()+base+i*layerWords;
                if(!assets.data || !(mip[0]&preparedTexture) || !levels || levels>3 ||
                   (mip[2]&~0x3ffu) ||
                   layer[1]>1024 || layer[2]>1024 || !(layer[1]>>levels) || !(layer[2]>>levels) ||
                   4ull*((mip[0]&~preparedTexture)+Wide(mip[1]))>assets.bytes)return false;
                U words=0;
                for(U j=1;j<=levels;++j)words+=(layer[1]>>j)*(layer[2]>>j);
                if(words!=mip[1])return false;
            }
            for(U i=1;i<3;++i){
                const auto* layer=frame.pixels.data()+base+i*layerWords;
                if(!layer[1])continue;
                if((layer[3]&sampledImage) || !validImage(layer[0],layer[1],layer[2]))return false;
            }
        }else if(d.mode>=SceneModes)return false;
        if(d.mesh>frame.meshes.size() || (d.mesh && !indexed))return false;
        const Geometry& data=d.mesh?*frame.meshes[d.mesh-1]:static_cast<const Geometry&>(frame);
        if(indexed && (!d.vertexCount || d.vertexCount>d.count ||
                       Wide(d.firstIndex)+d.count>data.indices.size()))return false;
        if(Wide(d.first)+(indexed?d.vertexCount:d.count)>data.vertices.size() || d.screen>2 || d.sampling>0x3fff ||
           (d.bones && (d.bones>20 || !palette ||
            Wide(palette)-1+12*d.bones>frame.pixels.size())))return false;
        if(!validImage(d.params.texel,d.params.width,d.params.height))return false;
        if(U offset=uiOffset(d.params.flags)){
            if(Wide(offset)-1+sizeof(UiData)/4>frame.pixels.size())return false;
            const auto* secondary=frame.pixels.data()+offset;
            if(!validImage(secondary[0],secondary[1],secondary[2]) || (secondary[9]&~(feedback?0x7bfffu:0x73fffu)))return false;
            const U fog=secondary[10],lights=secondary[11];
            if((fog && Wide(fog)-1+fogWords>frame.pixels.size()) ||
               (lights && Wide(lights)-1+lightWords>frame.pixels.size()))return false;
        }
    }
#ifdef __ANDROID__
    stages={};
    auto stageTime=diag::now();
#endif
    if(!preparePipelines(&frame))return false;
#ifdef __ANDROID__
    stages.pipeline=diag::now()-stageTime;stageTime=diag::now();
#endif
    // Resolve terrain masks, placement, visibility and LOD on the CPU
    // while Vulkan is still drawing the previous frame.
    const float span=gameWidth();
    if(view==View::Game && !frame.title && !frame.menu)visibility::viewport(span,features&Shadows);
    const float worldX=std::min(1.f,400.f/span),worldY=std::min(1.f,span/400.f);
    constexpr float menuWidth=240.f*16/9;
    const float fit=std::min(1.f,span/(frame.menu?menuWidth:400.f));
    // The logo uses a second perspective camera. It and the 3D inventory
    // previews belong to the presentation, outside scene lighting and grass.
    size_t sceneEnd=0;
    size_t memoryPass=frame.draws.size();
    const U* memoryColors=nullptr;
    for(size_t i=0;view!=View::Touch && i<frame.draws.size() && (frame.liveOverlay() || i<frame.panelFrom);++i){
        const auto& d=frame.draws[i];
        if(d.screen)continue;
        const auto& projection=d.params.projection;
        // The field camera zooms to the very same FOV as the logo.
        // Only the logo renders in an identity camera at the origin.
        if(frame.title && sceneEnd && (d.params.flags&materialFlag) &&
           std::abs(projection[0][1]-2.3906f)<.001f && std::abs(projection[1][0]+1.4343f)<.001f){
            const auto* eye=frame.pixels.data()+materialAt(d.params.flags)+viewIndex;
            if(std::bit_cast<float>(eye[3])==0 && std::bit_cast<float>(eye[7])==0 &&
               std::bit_cast<float>(eye[11])==0)break;
        }
        if(frame.menu && !frame.liveOverlay() && sceneEnd && !(d.params.flags&1) && !projection[3][2])break;
        if((d.params.flags&1) || projection[3][2]!=0)sceneEnd=i+1;
        else if(sceneEnd && !memoryColors && (memoryColors=frame.memoryFilter(i))){
            // Include the preceding blur, then resolve live scene color
            // before the dialogue. Direct-render fallback keeps the scene
            // in color instead of sampling stale guest VRAM.
            sceneEnd=memoryPass=i;
            break;
        }
    }
    // Menu previews are part of the panel, never a new world camera. Don't
    // evict terrain batches or upload roots for an empty world pass.
    const bool prepareGrass=blades && view!=View::Touch && sceneEnd;
    if(prepareGrass){
        meadow.prepare(frame,assets,8*mib/sizeof(Meadow::Root),features&Ambient,worldX,worldY,sceneEnd,
                       effects?layers[Scene].size.height:extent.height,generated);
    }
#ifdef __ANDROID__
    stages.terrain=diag::now()-stageTime;stageTime=diag::now();
#endif
    gpuMicros=0;
    mark(Step::Fence);
    // A late queue does not invalidate the scene. Leave all mapped
    // regions untouched until the prior frame's fence actually signals.
    // Software Vulkan can compile a large material pipeline on its
    // first offscreen draw. Only the host readback path waits for it.
    const uint64_t timeout=surface?1000000000ull:180000000000ull;
    const auto ready=vkWaitForFences(device,1,&fence,VK_TRUE,timeout);
#ifdef __ANDROID__
    stages.fence=diag::now()-stageTime;stageTime=diag::now();
#endif
    if(ready==VK_TIMEOUT && surface)return true;
    if(!succeeded(ready))return false;
    if(probePending){
        if(!coherent){
            VkMappedMemoryRange range{VK_STRUCTURE_TYPE_MAPPED_MEMORY_RANGE};
            range.memory=allocation;range.size=VK_WHOLE_SIZE;
            VK_TRY(vkInvalidateMappedMemoryRanges(device,1,&range));
        }
        std::memcpy(fogProbes.data(),mapped+mistOffset+MistWorld::staging,probeBytes);
        probeReady=true;probePending=false;
    }
    if(queryPending){
        uint64_t ticks[2]{};
        // Never wait for instrumentation. The normal reuse fence already
        // orders this read against the preceding command buffer.
        if(vkGetQueryPoolResults(device,frameQueries,0,2,sizeof(ticks),ticks,
                                 sizeof(uint64_t),VK_QUERY_RESULT_64_BIT)==VK_SUCCESS){
            const uint64_t mask=UINT64_MAX>>(64-timestampBits);
            const double us=double((ticks[1]-ticks[0])&mask)*timestampPeriod*.001;
            if(us>=0 && us<UINT32_MAX)gpuMicros=std::max(1u,uint32_t(us));
        }
        queryPending=false;
    }
    if(!upload(frame) || lost)return false;
    const U pixelWords=(cacheAt-pixelsAt)/4;
    if(sampled.snapshotsPlaced()){
        if(!images.reservePixels(frame.pixels.size(),pixelWords))return false;
    }else if(!images.place(frame,[&](const Atlas& image,U word){
        std::memcpy(mapped+pixelsAt+4*word,image.data(),4*image.size());
        atlasUploaded+=4*image.size();
    },pixelWords))return false;
    if(!geometry.place(frame,[&](const Geometry& g,GeometryCache::Base base){
        auto vb=g.vertices.size()*sizeof(Vertex),ib=g.indices.size()*sizeof(uint16_t);
        std::memcpy(mapped+vertexAt+base.vertex*sizeof(Vertex),g.vertices.data(),vb);
        std::memcpy(mapped+indexAt+base.index*sizeof(uint16_t),g.indices.data(),ib);
        meshUploaded+=vb+ib;
    },(indexAt-vertexAt)/sizeof(Vertex),(pixelsAt-indexAt)/sizeof(uint16_t)))return false;
#ifdef __ANDROID__
    stages.upload=diag::now()-stageTime;stageTime=diag::now();
#endif
    U index{};
    if(surface){
        mark(Step::Acquire);
        auto rc=vkAcquireNextImageKHR(device,chain,1000000000,acquire,{},&index);
#ifdef __ANDROID__
        stages.acquire=diag::now()-stageTime;
#endif
        if(rc!=VK_SUBOPTIMAL_KHR && !surfaceResult(rc)){
            // Planning reserved tiles before acquisition. Nothing copied
            // those texels yet, so no subsequent draw can reuse the plan.
            sampled.clear();
            return rc==VK_TIMEOUT || rc==VK_NOT_READY;
        }
    }
    auto& out=outputs[index];
    // Leave staging, material storage and readback offsets unchanged.
    const VkDeviceSize rootsAt=bufferBytes;
    if(prepareGrass)meadow.upload(mapped+rootsAt);
    if(!frame.vertices.empty())std::memcpy(mapped+vertexAt,frame.vertices.data(),frame.vertices.size()*sizeof(Vertex));
    const bool responsive=view==View::Game && ((frame.dekPage>=Frame::Gear && frame.dekPage<=Frame::Map) ||
        frame.dekPage==Frame::Notebook || frame.dekPage==Frame::Schedule);
    const bool files=view==View::Game && FileLayout::active(frame);
    const FileLayout fileLayout(span);
    if(files)fileLayout.particles(frame,reinterpret_cast<Vertex*>(mapped+vertexAt));
    const PauseLayout pause(frame,span);
    const bool inventory=responsive && InventoryView::handles(frame.dekPage);
    const InventoryView inventoryView(frame,span);
    if(inventory)inventoryView.render(frame,reinterpret_cast<Vertex*>(mapped+vertexAt));
    else if(responsive)pause.upload(frame,reinterpret_cast<Vertex*>(mapped+vertexAt));
    if(!frame.indices.empty())std::memcpy(mapped+indexAt,frame.indices.data(),frame.indices.size()*2);
    if(!frame.pixels.empty())std::memcpy(mapped+pixelsAt,frame.pixels.data(),frame.pixels.size()*4);
    // Relocate only the GPU copy. The source model can be submitted again.
    // The filter, UV generator and alpha test bits must survive relocation.
    auto relocate=[&](U at,U control,SampledImages::View view){
        U image=view.image;
        if(const U origin=sampled.origin(view)){
            image=origin;
            const U mode=frame.pixels[control]|sampledImage;
            std::memcpy(mapped+pixelsAt+4*control,&mode,4);
        }else if(image&preparedTexture)image=resident.find(image)->second.word;
        else if(image&atlasTexture)image=images[image&~atlasTexture];
        else return;
        std::memcpy(mapped+pixelsAt+4*at,&image,4);
    };
    for(const auto& d:frame.draws){
        if(!visible(d))continue;
        if(U offset=uiOffset(d.params.flags)){
            const auto* second=frame.pixels.data()+offset;
            if(second[1])relocate(offset,offset+9,sampled.ui(second));
        }
        if(!(d.params.flags&materialFlag))continue;
        const U base=materialAt(d.params.flags);
        for(U i=0;i<3;++i){
            const U at=base+layerStart+i*layerWords;
            const U mip=base+mipStart+i*4;
            if(hd.pack && hd.layer(d,i,frame.pixels.data(),mapped+pixelsAt,at,mip))continue;
            const auto* layer=frame.pixels.data()+at;
            if(frame.pixels[mip+1])
                relocate(mip,mip+2,sampled.chain(layer,frame.pixels.data()+mip));
            if(i && layer[1])relocate(at,at+3,sampled.secondary(layer));
        }
    }
    VK_TRY(vkResetCommandBuffer(cmd,0));
    VkCommandBufferBeginInfo begin{VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO};
    begin.flags=VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
    VK_TRY(vkBeginCommandBuffer(cmd,&begin));
    if(frameQueries){
        vkCmdResetQueryPool(cmd,frameQueries,0,2);
        vkCmdWriteTimestamp(cmd,VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT,frameQueries,0);
    }
    transferMaterials();
    // The guest transfers once per game frame. Reapplying that transfer
    // at display frequency compounds the fade and shortens the trails.
    const bool reads=feedback && feedbackCopy && view!=View::Touch && frame.samplesHistory();
    const bool capture=!generated && reads;
    if(feedback && (!feedbackReady || (reads && !feedbackValid)))writeFeedback({});
    VkRenderPassBeginInfo rp{VK_STRUCTURE_TYPE_RENDER_PASS_BEGIN_INFO};
    rp.renderPass=pass;rp.framebuffer=out.framebuffer;rp.renderArea.extent=extent;
    VkClearValue clear[2]{};clear[0].color.float32[3]=1;clear[1].depthStencil.depth=1;
    rp.clearValueCount=2;rp.pClearValues=clear;
    VkPipeline bound{};
    U screen{};
    Draw::Constants previous{};
    auto bindMesh=[&](){
        bound={};
        screen=~0u;
        VkDeviceSize offset=vertexAt;
        vkCmdBindVertexBuffers(cmd,0,1,&buffer,&offset);
        if(!frame.indices.empty() || !frame.meshes.empty())vkCmdBindIndexBuffer(cmd,buffer,indexAt,VK_INDEX_TYPE_UINT16);
        vkCmdBindDescriptorSets(cmd,VK_PIPELINE_BIND_POINT_GRAPHICS,layout,0,1,&set,0,nullptr);
    };
    const bool wide=extent.width>extent.height;
    const bool dual=view==View::Dual,lower=view==View::Touch;
    const float spanX=dual?(wide?720:400):(lower?320:span),spanY=dual&&!wide?480:240;
    const float scale=std::min(extent.width/spanX,extent.height/spanY);
    const float left=(extent.width-scale*spanX)/2,top=(extent.height-scale*spanY)/2;
    // The Deck layout uses negative bearings in its wide margins.
    // Keep the full canvas in clip space even on narrower displays.
    const bool panel=frame.panelFrom!=~0u;
    const float unit=std::min(1.f,span/400.f)*scale;
    auto panelViewport=[&](bool sheet){
        if(responsive || files)return VkViewport{left,top,span*scale,240*scale,0,1};
        if(frame.dekPage){
            // Secondary pages stay inside the same game viewport.
            const float u=scale*std::min(span/432.f,1.f);
            return VkViewport{(extent.width-432*u)*.5f,(extent.height-240*u)*.5f,432*u,240*u,0,1};
        }
        if(frame.pausePage)return VkViewport{left+span*.5f*scale-200*unit,
            top+120*scale-120*unit,400*unit,240*unit,0,1};
        return VkViewport{left+span*.5f*scale+(sheet?-24.f:-200.f)*unit,
                          top+120*scale+(sheet?-84.f:-88.f)*unit,
                          (sheet?224.f:174.f)*unit,(sheet?168.f:104.4f)*unit,0,1};
    };
    bool clipped=false,promptClip=false;
    LocationBanner location;
    auto draw=[&](const Draw& d,bool offscreen,bool world){
        if(ScreenEffects::revision(d) && (frame.startupPrompt || frame.samplesHistory()))return;
        auto flags=d.params.flags;
        auto next=(flags&1)?scenePipeline[pipelineIndex(frame,d)]:uiPipeline[d.uiState][(flags>>1)&1];
        if(!next){
            ++skippedPipelines;
            if(renderLog)renderLog->add(RenderJournal::Draw,(flags&1)?"scene skipped":"UI skipped",
                renderNumber,renderScene,~0u,0,(flags&1)?U(pipelineIndex(frame,d)):U(d.uiState),d.marker);
            return;
        }
        if(next!=bound){
            vkCmdBindPipeline(cmd,VK_PIPELINE_BIND_POINT_GRAPHICS,next);
            bound=next;
        }
        if(!(flags&1)){
            vkCmdSetDepthBias(cmd,d.uiDepthBias*depthSteps,0,0);
        }else if(flags&materialFlag){
            const auto* data=frame.pixels.data()+materialAt(flags);
            float constants[4]{};
            std::memcpy(constants+3,data+3,4);
            vkCmdSetBlendConstants(cmd,constants);
            vkCmdSetDepthBias(cmd,sceneDepthBias(d,data,depthSteps),0,0);
        }
        auto params=d.params;
        const bool bars=view==View::Game && ScreenEdges::letterbox(params,d,span,
            offscreen?1.f:240*scale/extent.height);
        const bool fullTarget=bars && !offscreen;
        const bool first=screen==~0u;
        // The sun, moon and glow quads are large in world units, not screen fills.
        // writeFeedback copies the entire viewport to the SDK transfer
        // target. Its return quad has an identity model and screen-space
        // vertices. Applying HUD fit again recursively shrinks the image.
        const bool cover=bars || (!(flags&1) && !d.params.projection[3][2] && d.count<=6 &&
            (frame.samplesHistory(d) ||
             (std::abs(d.params.model[0][0])>=310.f && std::abs(d.params.model[1][1])>=230.f)));
        // Some menus park unused objects just below the authored canvas.
        // Keep these hidden as the canvas shrinks on a squarer display.
        const bool fileDraw=files && !offscreen && !d.screen;
        const auto fileLayer=fileDraw?FileLayout::layer(frame,d):FileLayout::Card;
        const bool floor=responsive && pause.local && d.marker==InventorySkin::floorLayer;
        // Restrict only the MenuStartup prompt atlas (including the HD
        // variants and glow batch) to its authored screen. Feedback and
        // title artwork must continue to use the entire wide viewport.
        const bool prompt=frame.startupPrompt && !d.screen && !offscreen && span>400 &&
            !(flags&1) && !params.projection[3][2] && params.height && params.height%128==0 &&
            params.width==2*params.height && !cover;
        const bool crop=prompt || floor || (fileDraw?fileLayer==FileLayout::Card:
            !world && !responsive && frame.menu && !d.screen && !cover && fit<1.f);
        if(first || crop!=clipped || prompt!=promptClip){
            promptClip=prompt;
            VkRect2D clip{{0,0},offscreen?layers[Scene].size:extent};
            if(prompt){
                clip.offset.x=int32_t(std::lround(left+(span-400)*scale*.5f));
                clip.extent.width=extent.width-2*U(clip.offset.x);
            }else if(floor){
                // Zoomed rooms extend beyond the pane. Clip both the strip
                // and its markers to the same inner edge at every aspect.
                const float cx=extent.width*.5f,cy=extent.height*.5f+1.5f*unit;
                clip.offset={int32_t(std::lround(cx-110*unit)),int32_t(std::lround(cy-91*unit))};
                clip.extent={U(std::lround(cx+110*unit))-U(clip.offset.x),
                             U(std::lround(cy+91*unit))-U(clip.offset.y)};
            }else if(crop && fileDraw){
                const float u=fileLayout.fit*scale;
                clip.offset={int32_t(std::lround((extent.width-432*u)/2)),int32_t(std::lround((extent.height-240*u)/2))};
                clip.extent={U(std::lround(432*u)),U(std::lround(240*u))};
            }else if(crop){
                const float y=offscreen?0:top;
                const float h=offscreen?float(clip.extent.height):240*scale;
                clip.offset.y=int32_t(std::lround(y+h*.5f*(1-fit)));
                const auto bottom=std::min(clip.extent.height,U(std::lround(y+h*.5f*(1+fit))));
                clip.extent.height=bottom-U(clip.offset.y);
            }
            clipped=crop;
            vkCmdSetScissor(cmd,0,1,&clip);
        }
        const bool face=!offscreen && !dual && !lower && !(flags&1) && d.marker==Frame::faceOverlay;
        const bool sheet=panel && !world && !offscreen && size_t(&d-frame.draws.data())>=frame.panelFrom;
        const U canvas=fullTarget?5:face?4:sheet?3:d.screen;
        if(canvas!=screen){
            screen=canvas;
            VkViewport v{left+(dual&&screen?(wide?400:40)*scale:0),top+(dual&&screen&&!wide?240*scale:0),
                         (screen?320:span)*scale,240*scale,0,1};
            if(offscreen)v={0,0,float(layers[Scene].size.width),float(layers[Scene].size.height),0,1};
            else if(fullTarget)v={0,0,float(extent.width),float(extent.height),0,1};
            else if(panel && !(world && frame.liveOverlay()))v=panelViewport(sheet);
            else if(face)v={0,0,float(extent.width),float(extent.height),0,1};
            vkCmdSetViewport(cmd,0,1,&v);
        }
        if(face){
            // Editable controls may be entirely outside the world viewport,
            // especially in portrait. Only their sprites span the display.
            for(float& x:params.projection[1])x*=400.f*unit/extent.width;
            for(float& y:params.projection[0])y*=240.f*unit/extent.height;
        }else if(fileDraw){
            fileLayout.project(params,fileLayer);
        }else if(responsive && !offscreen){
            const size_t index=size_t(&d-frame.draws.data());
            if(inventory)inventoryView.project(params,d,index);
            else pause.project(params,d);
        }else if(!d.screen && !panel){
            // The original projection swaps the two screen axes. Keep the
            // authored position of menu controls and their 3D previews aligned.
            // Full-size fades, clears and backgrounds cover the entire viewport.
            if(!cover){
                const bool perspective=world && params.projection[3][2]!=0;
                const float sx=perspective?worldX:400.f*fit/span;
                const float sy=perspective?worldY:fit;
                for(auto& v:params.projection[1])v*=sx;
                for(auto& v:params.projection[0])v*=sy;
                if(!world && view==View::Game && !frame.menu && !frame.title && !frame.pausePage)
                    location.anchor(params,frame,d,sx);
                if(!world && frame.gameplay && view==View::Game){
                    const bool edge=d.marker>=Frame::hudTL && d.marker<=Frame::hudBR;
                    const bool clock=!edge && d.marker==PauseLayout::menuBatch &&
                        d.params.width==512 && d.params.height==256 && d.count &&
                        Wide(d.first)+d.count<=frame.vertices.size() &&
                        frame.vertices[d.first].position[1]>=200;
                    if(edge || clock){
                        const float x=clock?0:(d.marker>=Frame::hudTR?1:-1)*(1-sx);
                        const float y=(clock || (d.marker&1)?1:-1)*(1-sy);
                        for(int i=0;i<4;++i){
                            params.projection[1][i]-=x*params.projection[3][i];
                            params.projection[0][i]-=y*params.projection[3][i];
                        }
                    }
                }
            }
        }
        // Pack the sampling controls above the 16-bit image width to
        // stay within Vulkan's guaranteed 128 bytes of push constants.
        params.width|=d.sampling<<16;
        if(hd.primary(params)){ /* already in the pixel buffer */ }
        else if(const U origin=sampled.origin(d)){
            params.texel=origin;
            params.width|=sampledImage<<16;
        }else if(params.texel&preparedTexture)params.texel=resident.find(params.texel)->second.word;
        else if(params.texel&atlasTexture)params.texel=images[params.texel&~atlasTexture];
        // All mesh pipelines share this layout. Projection and model are
        // often unchanged across consecutive material draws.
        U start=0;
        if(!first && !std::memcmp(params.projection,previous.projection,sizeof(params.projection))){
            start=offsetof(Draw::Constants,model);
            if(!std::memcmp(params.model,previous.model,sizeof(params.model)))
                start=offsetof(Draw::Constants,texel);
        }
        vkCmdPushConstants(cmd,layout,VK_SHADER_STAGE_VERTEX_BIT|VK_SHADER_STAGE_FRAGMENT_BIT,
                           start,sizeof(params)-start,reinterpret_cast<const unsigned char*>(&params)+start);
        previous=params;
        if(flags&1){
            const auto base=geometry[d.mesh];
            vkCmdDrawIndexed(cmd,d.count,1,d.firstIndex+base.index,int32_t(d.first+base.vertex),0);
        }else vkCmdDraw(cmd,d.count,1,d.first,0);
    };
    // Finish the perspective scene before compositing text and menus. The
    // lower display and orthographic overlays retain their original pixels.
    bool useLighting=false;
    bool haveSun=false;
    Sun sun,actors;
    // Keep the original submission order. Resolve lighting immediately
    // after the last solid receiver, before the trailing sprite/effect run.
    // Earlier blends can be interleaved with later opaque actors. They
    // record per-pixel transmission in scene alpha until overwritten.
    size_t foreground=sceneEnd;
    const Draw* receiver=nullptr;
    if(effects && (features&(Ambient|Shadows|Mist)))for(size_t i=0;i<sceneEnd;++i){
        const auto& d=frame.draws[i];
        if(d.screen)continue;
        const auto& p=d.params.projection;
        if(!(d.params.flags&materialFlag) ||
           p[3][2]>=-.25f || p[2][3]<=0 || std::abs(p[1][0])<.01f || std::abs(p[0][1])<.01f)continue;
        const auto state=materialStates[d.mode-SceneModes];
        // Sky domes can write depth with ALWAYS before a translucent
        // weather layer. They must not start the opaque receiver run.
        if(!state.write || !state.depth || state.blend || state.compare==VK_COMPARE_OP_ALWAYS)continue;
        // A two-triangle, alpha-tested image can write depth at its
        // surviving pixels without being a solid lighting receiver.
        if(receiver && d.count<=6 && d.params.width && d.params.height &&
           (frame.pixels[materialAt(d.params.flags)+1]&7u)!=7u)continue;
        foreground=i+1;
        if(!receiver || d.count>receiver->count)receiver=&d;
    }
    if(receiver){
        const auto& p=receiver->params.projection;
        float view[3][4]{};
        const bool mist=(features&Mist) && frame.mist.actor;
        if(caster || mist){
            std::memcpy(view,frame.pixels.data()+materialAt(receiver->params.flags)+viewIndex,sizeof(view));
            const U size=std::max(1u,layers[SunDepth].size.height);
            if(Sun::valid(view)){
                sun.fit(view,size,false,frame.sunClock,frame.sunClock==~0u?nullptr:frame.sunFocus);
                actors.fit(view,Sun::detail(size),true,frame.sunClock,frame.sunClock==~0u?nullptr:frame.sunFocus);
                haveSun=bool(caster);
            }
        }
        const float w=-p[3][2];
        const float params[]={1,1,0,0,-w/(worldX*p[1][0]),-w/(worldY*p[0][1]),p[2][2]/w,-p[2][3]/w,
            // AO intensity occupies [0,2]. Reserve [4,6] for isolated AO output.
            features&Ambient?picture.ao+(picture.aoOnly?4.f:0.f):0.f,haveSun?picture.shadow:0.f,
            sun.east,sun.elevation};
        std::memcpy(lightParameters,params,sizeof(params));
        std::memcpy(lightParameters+12,sun.axis,sizeof(sun.axis));
        std::memcpy(lightParameters+24,actors.axis,8*sizeof(float));
        if(features&Mist)lightParameters[30]=0;
        if(mist && picture.mistCoverage && Sun::valid(view))frame.mist.encode(lightParameters,view);
        if(features&Mist){
            uploadMist(frame,sceneEnd,view);
            if(lightParameters[30]>=1.f)mistTrace|=1u<<27;
            if(lightParameters[30]<1.f)std::memcpy(lightParameters+24,actors.axis,8*sizeof(float));
        }
        useLighting=true;
    }
    if(useLighting && caster){
        auto light=rp;
        light.renderPass=sunPass;light.framebuffer=layers[SunDepth].framebuffer;
        light.renderArea.extent=layers[SunDepth].size;
        light.clearValueCount=1;light.pClearValues=clear+1;
        vkCmdBeginRenderPass(cmd,&light,VK_SUBPASS_CONTENTS_INLINE);
        bindMesh();
        VkPipeline boundCaster{};
        auto bindCaster=[&](VkPipeline pipe){
            if(pipe!=boundCaster)vkCmdBindPipeline(cmd,VK_PIPELINE_BIND_POINT_GRAPHICS,pipe);
            boundCaster=pipe;
        };
        const U size=light.renderArea.extent.height;
        auto shadowTile=[&](const Sun& camera,U x,U side){
            VkViewport v{float(x),0,float(side),float(side),0,1};
            VkRect2D clip{{int32_t(x),0},{side,side}};
            vkCmdSetViewport(cmd,0,1,&v);vkCmdSetScissor(cmd,0,1,&clip);
            for(size_t i=0;i<sceneEnd;++i){
                const auto& d=frame.draws[i];
                if((x && !d.bones) || d.screen || !(d.params.flags&materialFlag) || d.params.projection[3][2]>=-.25f)continue;
                const auto& state=materialStates[d.mode-SceneModes];
                // A luminous companion is not a solid sun occluder.
                if(meadow.foreground(frame,i,sceneEnd))continue;
                if(!state.write || !state.depth || state.blend || state.compare==VK_COMPARE_OP_ALWAYS)continue;
                const U test=frame.pixels[materialAt(d.params.flags)+1]&7u;
                auto params=d.params;
                if(test==7)bindCaster(caster);
                else{
                    if(!params.width || !params.height || (test!=4 && test!=6 && !(test==5 && !(d.sampling&255))))continue;
                    bindCaster(cutoutCaster);
                    params.width|=d.sampling<<16;
                    if(hd.primary(params)){ /* match the colour pass */ }
                    else if(const U origin=sampled.origin(d)){
                        params.texel=origin;params.width|=sampledImage<<16;
                    }else if(params.texel&preparedTexture)params.texel=resident.find(params.texel)->second.word;
                    else if(params.texel&atlasTexture)params.texel=images[params.texel&~atlasTexture];
                }
                camera.project(params);
                vkCmdPushConstants(cmd,layout,VK_SHADER_STAGE_VERTEX_BIT|VK_SHADER_STAGE_FRAGMENT_BIT,
                                   0,sizeof(params),&params);
                auto base=geometry[d.mesh];
                vkCmdDrawIndexed(cmd,d.count,1,d.firstIndex+base.index,int32_t(d.first+base.vertex),0);
            }
        };
        if(haveSun){
            shadowTile(sun,0,size);
            shadowTile(actors,size,Sun::detail(size));
        }
        vkCmdEndRenderPass(cmd);
        sampleBarrier();
    }
    // A long pause must not advance the wind phase on the first frame back.
    if(blades){
        const Wide now=std::chrono::duration_cast<std::chrono::milliseconds>(
            std::chrono::steady_clock::now().time_since_epoch()).count();
        if(!frame.pausePage && now>=lastMillis)grassMillis+=now-lastMillis;
        lastMillis=now;
    }
    auto vegetation=[&](bool offscreen){
        if(!blades || meadow.batches.empty())return;
        vkCmdBindPipeline(cmd,VK_PIPELINE_BIND_POINT_GRAPHICS,blades);
        VkViewport v{left,top,span*scale,240*scale,0,1};
        if(offscreen)v={0,0,float(layers[Scene].size.width),float(layers[Scene].size.height),0,1};
        vkCmdSetViewport(cmd,0,1,&v);
        auto ms=grassMillis;
#ifndef __ANDROID__
        if(testWindMs)ms=*testWindMs;
#endif
        vkCmdBindIndexBuffer(cmd,buffer,rootsAt+8*mib,VK_INDEX_TYPE_UINT16);
        auto group=[&](U first,U count,U index,U stride){
            while(count){
                U n=std::min(count,Meadow::blockRoots);
                vkCmdDrawIndexed(cmd,n*stride,1,index,int32_t(first*Meadow::vertexStride),0);
                count-=n;first+=n;
            }
        };
        for(auto& batch:meadow.batches){
            batch.push[16]=float((rootsAt-pixelsAt)/16);
            batch.push[19]=float(ms%3600000)*.001f;
            batch.push[25]=float(offscreen);
            batch.push[26]=picture.wind;
            batch.push[27]=features&Ambient?picture.ao:0.f;
            vkCmdPushConstants(cmd,layout,VK_SHADER_STAGE_VERTEX_BIT|VK_SHADER_STAGE_FRAGMENT_BIT,
                               0,sizeof(batch.push),batch.push);
            if(batch.push[24]>0){
                const U full=batch.count-batch.medium;
                group(batch.first,full,Meadow::detailedStart,Meadow::detailedIndices);
                group(batch.first+full,batch.medium,Meadow::mediumStart,Meadow::mediumIndices);
            }else group(batch.first,batch.count,0,Meadow::ribbonIndices);
            const U first=batch.first+batch.count;
            group(first,batch.distant,Meadow::distantStart,3);
        }
        vkCmdBindPipeline(cmd,VK_PIPELINE_BIND_POINT_GRAPHICS,cards);
        for(auto& batch:meadow.batches)if(batch.cards){
            vkCmdPushConstants(cmd,layout,VK_SHADER_STAGE_VERTEX_BIT|VK_SHADER_STAGE_FRAGMENT_BIT,
                               0,sizeof(batch.push),batch.push);
            group(batch.first+batch.count+batch.distant,batch.cards,Meadow::cardStart,6);
        }
    };
    // Place foliage between opaque geometry and the fairy pass. Keep
    // the game's depth tests for walls, and the original order of all
    // translucent draws. Restore mesh state after the grass index buffer.
    auto drawWorld=[&](bool offscreen,size_t end){
        bindMesh();
        bool pending=blades && !meadow.batches.empty();
        for(size_t i=0;i<end;++i){
            const auto& d=frame.draws[i];
            if(d.screen)continue;
            if(pending && meadow.foreground(frame,i,sceneEnd)){
                vegetation(offscreen);
                bindMesh();
                pending=false;
            }
            draw(d,offscreen,true);
        }
        if(pending)vegetation(offscreen);
    };
    // A native replay follows the game's offscreen request. A user-selected
    // bloom pass must work even when all the other enhancements are off.
    const bool skipGlow=features==Bloom && !picture.enhanceBloom && !frame.glowRequested;
    VkClearValue backdrop{};
    for(unsigned i=0;i<3;++i)
        backdrop.color.float32[i]=float((frame.upperClear>>(24-8*i))&255)/255.f;
    backdrop.color.float32[3]=1.f;
    LayerIndex finalScene=Scene;
    if(effects && sceneEnd){
        auto beginScene=rp;
        // This attachment contains only the upper scene. Keep the swapchain
        // clear black for the lower display and outside the game viewport.
        VkClearValue sceneClear[]{backdrop,clear[1]};
        beginScene.pClearValues=sceneClear;
        beginScene.renderPass=scenePass;
        beginScene.framebuffer=layers[Scene].framebuffer;
        beginScene.renderArea.extent=layers[Scene].size;
        vkCmdBeginRenderPass(cmd,&beginScene,VK_SUBPASS_CONTENTS_INLINE);
        drawWorld(true,foreground);
        vkCmdEndRenderPass(cmd);
        sampleBarrier();
        if(useLighting){
            // Evaluate the volume at a bounded resolution. Keep lighting,
            // silhouettes and depth reconstruction at full scene resolution.
            const bool volume=fogPass && lightParameters[30]>=1.f && !picture.aoOnly;
            if(volume)filter(fogPass,Depth,FogOpacity,0.f);
            filter(litScene,volume?FogOpacity:Depth,Resolved,0.f);
            finalScene=Resolved;
            // The fragment stage has finished reading Scene and Depth.
            // Preserve the lit color and its depth for the effect draws.
            // Also order a later postpass write to the old Scene.
            VkMemoryBarrier ready{VK_STRUCTURE_TYPE_MEMORY_BARRIER};
            ready.srcAccessMask=VK_ACCESS_SHADER_READ_BIT|VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT|
                                VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT;
            ready.dstAccessMask=VK_ACCESS_COLOR_ATTACHMENT_READ_BIT|VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT|
                                VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_READ_BIT|VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT;
            constexpr auto stages=VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT|
                VK_PIPELINE_STAGE_EARLY_FRAGMENT_TESTS_BIT|VK_PIPELINE_STAGE_LATE_FRAGMENT_TESTS_BIT;
            vkCmdPipelineBarrier(cmd,stages|VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT,stages,
                                 0,1,&ready,0,nullptr,0,nullptr);
            if(foreground<sceneEnd && !picture.aoOnly){
                beginScene.renderPass=resumePass;
                beginScene.framebuffer=foregroundTarget;
                vkCmdBeginRenderPass(cmd,&beginScene,VK_SUBPASS_CONTENTS_INLINE);
                bindMesh();
                for(size_t i=foreground;i<sceneEnd;++i){
                    const auto& d=frame.draws[i];
                    if(!d.screen)draw(d,true,true);
                }
                vkCmdEndRenderPass(cmd);
                sampleBarrier();
            }
        }
        if((features&Bloom) && !skipGlow){
            filter(prefilter,finalScene,Highlights,picture.threshold);
            filter(blur,Highlights,Horizontal,0.f);
            filter(blur,Horizontal,Glow,1.f);
        }
        if(plainScene && !skipGlow){
            const auto dest=useLighting?Scene:Resolved;
            filter(plainScene,finalScene,dest,0.f);
            finalScene=dest;
        }
    }
    vkCmdBeginRenderPass(cmd,&rp,VK_SUBPASS_CONTENTS_INLINE);
    if(frame.upperClear && !lower && !(effects && sceneEnd)){
        const auto edge=[](float x,U limit){
            return std::clamp<int32_t>(std::lround(x),0,int32_t(limit));
        };
        const int32_t x=edge(left,extent.width),y=edge(top,extent.height);
        const int32_t right=edge(left+span*scale,extent.width);
        const int32_t bottom=edge(top+240*scale,extent.height);
        if(right>x && bottom>y){
            VkClearAttachment color{VK_IMAGE_ASPECT_COLOR_BIT,0,backdrop};
            VkClearRect area{{{x,y},{U(right-x),U(bottom-y)}},0,1};
            vkCmdClearAttachments(cmd,1,&color,1,&area);
        }
    }
    if(!effects && sceneEnd){
        // Render directly to the display. Give the HUD its usual fresh
        // depth buffer without an offscreen scene or fullscreen passes.
        drawWorld(false,sceneEnd);
        VkClearAttachment depthClear{VK_IMAGE_ASPECT_DEPTH_BIT,0,clear[1]};
        VkClearRect area{{{0,0},extent},0,1};
        vkCmdClearAttachments(cmd,1,&depthClear,1,&area);
    }else if(sceneEnd){
        VkViewport topView{left,top,span*scale,240*scale,0,1};
        if(panel && !frame.liveOverlay())topView=panelViewport(false);
        fullscreen(presentScene,finalScene,topView,0.f,memoryColors);
    }
    // Keep the final color before HUD composition. The gameplay HUD can
    // disappear on the update that opens the inventory. Its visibility
    // doesn't determine whether the world image is valid.
    if(sceneEnd && effects)pauseScene=finalScene;
    if(frame.title || frame.menu || frame.dekPage==Frame::Files ||
       frame.dekPage==Frame::FilePrompt || frame.startupPrompt)pauseScene=LayerCount;
    const bool retained=(inventory || frame.liveOverlay()) && !sceneEnd && pauseScene!=LayerCount;
    if(retained)fullscreen(presentScene,pauseScene,
        inventory?panelViewport(false):VkViewport{left,top,span*scale,240*scale,0,1},inventory?.25f:0.f);
    bindMesh();
    for(size_t i=retained && inventory?inventoryView.firstPanelDraw():0;i<frame.draws.size();++i){
        const auto& d=frame.draws[i];
        if(i==memoryPass)continue;
        if(retained && !(d.params.flags&1) && d.marker==Frame::pauseCapture)continue;
        if(!visible(d) || (!d.screen && i<sceneEnd))continue;
        draw(d,false,false);
    }
    vkCmdEndRenderPass(cmd);
    if(capture){
        auto bounded=[](float a,U max){return int(std::clamp(a+.5f,0.f,float(max)));};
        VkOffset3D start{bounded(left,extent.width),bounded(top,extent.height),0};
        VkOffset3D end{bounded(left+scale*(dual?400.f:span),extent.width),
                       bounded(top+scale*240,extent.height),1};
        if(start.x<end.x && start.y<end.y)writeFeedback(out.image,start,end);
    }
    if(!surface){
        VkBufferImageCopy copy{};copy.imageSubresource={VK_IMAGE_ASPECT_COLOR_BIT,0,0,1};
        copy.imageExtent={extent.width,extent.height,1};
        copy.bufferOffset=readOffset;
        vkCmdCopyImageToBuffer(cmd,target,VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,buffer,1,&copy);
        VkMemoryBarrier mb{VK_STRUCTURE_TYPE_MEMORY_BARRIER};
        mb.srcAccessMask=VK_ACCESS_TRANSFER_WRITE_BIT;mb.dstAccessMask=VK_ACCESS_HOST_READ_BIT;
        vkCmdPipelineBarrier(cmd,VK_PIPELINE_STAGE_TRANSFER_BIT,VK_PIPELINE_STAGE_HOST_BIT,0,1,&mb,0,nullptr,0,nullptr);
    }
    if(fogTraceSupported){
        std::memset(mapped+mistOffset+MistWorld::staging,0,probeBytes);
        VkMemoryBarrier trace{VK_STRUCTURE_TYPE_MEMORY_BARRIER};
        trace.srcAccessMask=VK_ACCESS_SHADER_WRITE_BIT;trace.dstAccessMask=VK_ACCESS_HOST_READ_BIT;
        vkCmdPipelineBarrier(cmd,VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT,VK_PIPELINE_STAGE_HOST_BIT,
                             0,1,&trace,0,nullptr,0,nullptr);
    }
    if(frameQueries)vkCmdWriteTimestamp(cmd,VK_PIPELINE_STAGE_BOTTOM_OF_PIPE_BIT,frameQueries,1);
    VK_TRY(vkEndCommandBuffer(cmd));
    VkSubmitInfo submit{VK_STRUCTURE_TYPE_SUBMIT_INFO};
    submit.commandBufferCount=1;submit.pCommandBuffers=&cmd;
    // Acquisition must also precede the automatic render-pass layout transition.
    VkPipelineStageFlags wait=VK_PIPELINE_STAGE_ALL_COMMANDS_BIT;
    if(surface){
        submit.waitSemaphoreCount=submit.signalSemaphoreCount=1;submit.pWaitSemaphores=&acquire;
        submit.pWaitDstStageMask=&wait;submit.pSignalSemaphores=&out.finished;
    }
    VkMappedMemoryRange host{VK_STRUCTURE_TYPE_MAPPED_MEMORY_RANGE};
    host.memory=allocation;host.size=VK_WHOLE_SIZE;
    if(!coherent)VK_TRY(vkFlushMappedMemoryRanges(device,1,&host));
    VK_TRY(vkResetFences(device,1,&fence));
    mark(Step::Submit);
#ifdef __ANDROID__
    stageTime=diag::now();
#endif
    VK_TRY(vkQueueSubmit(queue,1,&submit,fence));
#ifdef __ANDROID__
    stages.submit=diag::now()-stageTime;
#endif
    probeSubmitted=probePending=fogTraceSupported;
    queryPending=frameQueries!=VK_NULL_HANDLE;
    feedbackReady=bool(feedback);
    if(!generated)feedbackValid=capture;
    if(surface){
        VkPresentInfoKHR info{VK_STRUCTURE_TYPE_PRESENT_INFO_KHR};
        info.waitSemaphoreCount=info.swapchainCount=1;info.pWaitSemaphores=&out.finished;
        info.pSwapchains=&chain;info.pImageIndices=&index;
        mark(Step::Present);
#ifdef __ANDROID__
        stageTime=diag::now();
#endif
        auto rc=vkQueuePresentKHR(queue,&info);
#ifdef __ANDROID__
        stages.present=diag::now()-stageTime;
#endif
        queued=rc==VK_SUBOPTIMAL_KHR || surfaceResult(rc);
        return queued;
    }
    VK_TRY(vkWaitForFences(device,1,&fence,VK_TRUE,timeout));
    if(!coherent)VK_TRY(vkInvalidateMappedMemoryRanges(device,1,&host));
    return true;
}
void Device::destroyTargets(){
    destroyLayers();
    vkDestroyImageView(device,feedbackView,nullptr);
    vkDestroyImage(device,feedback,nullptr);
    vkFreeMemory(device,feedbackMemory,nullptr);
    feedbackView={};feedback={};feedbackMemory={};
    feedbackReady=feedbackValid=false;
    vkDestroySemaphore(device,acquire,nullptr);
    for(auto& out:outputs){
        vkDestroyFramebuffer(device,out.framebuffer,nullptr);
        vkDestroyImageView(device,out.view,nullptr);
        vkDestroySemaphore(device,out.finished,nullptr);
    }
    if(chain)vkDestroySwapchainKHR(device,chain,nullptr);
    vkDestroyImageView(device,depthView,nullptr);
    vkDestroyImage(device,depth,nullptr);
    vkFreeMemory(device,depthMemory,nullptr);
    outputs.clear();
    acquire={};chain={};depthView={};depth={};depthMemory={};
}
#if defined(__ANDROID__) || defined(SARIA_TEST_HEADLESS)
bool Device::detachSurface(){
    if(!surface)return true;
    // Complete all presents before releasing the old ANativeWindow. Only
    // the swapchain and sized images depend on its dimensions.
    VK_TRY(vkDeviceWaitIdle(device));
    VK_TRY(vkResetCommandPool(device,pool,0));
    destroyTargets();
    vkDestroySurfaceKHR(instance,surface,nullptr);
    surface={};
    stale=false;
    return true;
}
bool Device::attachSurface(void* window){
    if(surface)return !stale;
    if(!window)return false;
    if(!createSurface(window))return false;
    VkBool32 supported=VK_FALSE;
    if(!surfaceResult(vkGetPhysicalDeviceSurfaceSupportKHR(gpu,family,surface,&supported)))return false;
    if(!supported || !targets(window) || (effects && !createLayers()))return false;
    if(effects)updateLayerBindings();
#if defined(ZELDA_LOCAL_RENDERER) || __has_include("mm_curves.inc")
    // detachSurface waited for all queued reads before retiring this binding.
    if(!initFeedback())return false;
    VkDescriptorImageInfo history{linear,feedbackView,VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL};
    VkWriteDescriptorSet binding{VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET};
    binding.dstSet=set;binding.dstBinding=2;binding.descriptorCount=1;
    binding.descriptorType=VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
    binding.pImageInfo=&history;
    vkUpdateDescriptorSets(device,1,&binding,0,nullptr);
#endif
    return true;
}
#endif
Device::~Device(){
    if(device){
        vkDeviceWaitIdle(device);
        vkDestroyCommandPool(device,pool,nullptr);
        if(frameQueries)vkDestroyQueryPool(device,frameQueries,nullptr);
        vkDestroyFence(device,fence,nullptr);
        destroyTargets();
        vkDestroyPipeline(device,cards,nullptr);
        vkDestroyPipeline(device,blades,nullptr);
        vkDestroyPipeline(device,cutoutCaster,nullptr);
        vkDestroyPipeline(device,caster,nullptr);
        destroyFilters();
        for(auto& pair:uiPipeline)for(auto state:pair)vkDestroyPipeline(device,state,nullptr);
        for(auto state:scenePipeline)vkDestroyPipeline(device,state,nullptr);
        vkDestroyPipelineCache(device,pipelineCache,nullptr);
        vkDestroyPipelineLayout(device,layout,nullptr);
        vkDestroyDescriptorPool(device,descriptors,nullptr);
        vkDestroyDescriptorSetLayout(device,descriptorLayout,nullptr);
        vkDestroyImageView(device,materialView,nullptr);
        vkDestroyImage(device,materialImage,nullptr);
        vkFreeMemory(device,materialMemory,nullptr);
        vkDestroyRenderPass(device,pass,nullptr);
        vkDestroyImage(device,target,nullptr);
        vkFreeMemory(device,imageMemory,nullptr);
        releaseArena();
        vkDestroyDevice(device,nullptr);
    }
    if(surface)vkDestroySurfaceKHR(instance,surface,nullptr);
    if(instance)vkDestroyInstance(instance,nullptr);
}
}
