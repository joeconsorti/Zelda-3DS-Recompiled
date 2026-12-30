// SPDX-License-Identifier: GPL-2.0-or-later
#include "device.hpp"
#include "../../offline/api.hpp"
#include <algorithm>
#include <cmath>
namespace saria::port {
#define CHECK_VK(expr) do { if((expr)!=VK_SUCCESS)return false; } while(0)

bool Device::makeLayer(LayerIndex index,U w,U h){
    auto& layer=layers[index];
    layer.size={w,h};
    VkImageCreateInfo info{VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO};
    info.imageType=VK_IMAGE_TYPE_2D;info.format=index==Depth?sceneDepthFormat:index==SunDepth?VK_FORMAT_D16_UNORM:format;info.extent={w,h,1};
    info.mipLevels=info.arrayLayers=1;info.samples=VK_SAMPLE_COUNT_1_BIT;
    info.usage=((index==Depth || index==SunDepth)?VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT:VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT) |
               VK_IMAGE_USAGE_SAMPLED_BIT;
    if(index==Depth)info.usage|=VK_IMAGE_USAGE_TRANSFER_SRC_BIT;
    if(index==FogMap){
        info.format=VK_FORMAT_R8G8B8A8_UNORM;
        info.usage=VK_IMAGE_USAGE_SAMPLED_BIT|VK_IMAGE_USAGE_TRANSFER_DST_BIT;
    }
    CHECK_VK(vkCreateImage(device,&info,nullptr,&layer.image));
    return true;
}

// All layers are optimally tiled, have the same lifetime and can be sampled
// concurrently. Give each its own aligned, non-overlapping image range.
bool Device::bindLayers(){
    constexpr U local=VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT;
    VkMemoryRequirements requirements[LayerCount]{};
    VkMemoryRequirements shared{0,1,~0u};
    VkDeviceSize offsets[LayerCount]{};
    bool dedicated[LayerCount]{};
    for(U i=0;i<LayerCount;++i){
        const auto req=imageRequirements(layers[i].image,dedicated[i]);
        requirements[i]=req;
        if(dedicated[i])continue;
        shared.memoryTypeBits&=req.memoryTypeBits;
        const auto mask=req.alignment-1;
        if(shared.size>UINT64_MAX-mask)return false;
        offsets[i]=(shared.size+mask)&~mask;
        if(offsets[i]>UINT64_MAX-req.size)return false;
        shared.size=offsets[i]+req.size;
    }
    // Disjoint memory types or a fragmented heap can still support separate
    // allocations. Keep their ownership independent from the shared block.
    const bool pooled=shared.size && shared.memoryTypeBits && allocate(shared,local,layerBlock);
    for(U i=0;i<LayerCount;++i){
        auto& layer=layers[i];
        if(pooled && !dedicated[i]){
            CHECK_VK(vkBindImageMemory(device,layer.image,layerBlock,offsets[i]));
        }else{
            const VkImage exclusive=dedicated[i]?layer.image:VK_NULL_HANDLE;
            if(!allocate(requirements[i],local,layer.memory,exclusive))return false;
            CHECK_VK(vkBindImageMemory(device,layer.image,layer.memory,0));
        }
    }
    return true;
}

bool Device::layerView(LayerIndex index){
    auto& layer=layers[index];
    VkImageViewCreateInfo view{VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO};
    view.image=layer.image;view.format=index==Depth?sceneDepthFormat:index==SunDepth?VK_FORMAT_D16_UNORM:format;view.viewType=VK_IMAGE_VIEW_TYPE_2D;
    view.subresourceRange={(index==Depth || index==SunDepth)?VK_IMAGE_ASPECT_DEPTH_BIT:VK_IMAGE_ASPECT_COLOR_BIT,0,1,0,1};
    if(index==FogMap)view.format=VK_FORMAT_R8G8B8A8_UNORM;
    CHECK_VK(vkCreateImageView(device,&view,nullptr,&layer.view));
    if(index==Depth || index==FogMap)return true;
    VkImageView views[]={layer.view,layers[Depth].view};
    VkFramebufferCreateInfo fb{VK_STRUCTURE_TYPE_FRAMEBUFFER_CREATE_INFO};
    fb.renderPass=index==SunDepth?sunPass:index==Scene?scenePass:filterPass;
    fb.width=layer.size.width;fb.height=layer.size.height;fb.layers=1;
    fb.attachmentCount=index==Scene?2:1;fb.pAttachments=views;
    CHECK_VK(vkCreateFramebuffer(device,&fb,nullptr,&layer.framebuffer));
    if(features&(Ambient|Shadows|Mist)){
        if(index==Resolved){
            fb.renderPass=resumePass;
            fb.attachmentCount=2;
            CHECK_VK(vkCreateFramebuffer(device,&fb,nullptr,&foregroundTarget));
        }else if(index==Scene && (features&(Bloom|FXAA))){
            fb.renderPass=filterPass;
            fb.attachmentCount=1;
            CHECK_VK(vkCreateFramebuffer(device,&fb,nullptr,&postTarget));
        }
    }
    return true;
}

bool Device::makeFilter(const char* name,VkRenderPass targetPass,VkPipeline& result,bool lighting){
    VkPipelineShaderStageCreateInfo stages[2]{};
    for(U i=0;i<2;++i){
        U bytes{};
        VkShaderModuleCreateInfo module{VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO};
        module.pCode=saria_shader(i?name:"scene/fullscreen",&bytes);module.codeSize=bytes;
        if(!module.pCode || vkCreateShaderModule(device,&module,nullptr,&stages[i].module)!=VK_SUCCESS){
            vkDestroyShaderModule(device,stages[0].module,nullptr);
            return false;
        }
        stages[i].sType=VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
        stages[i].stage=i?VK_SHADER_STAGE_FRAGMENT_BIT:VK_SHADER_STAGE_VERTEX_BIT;
        stages[i].pName="main";
    }
    // Specialize once per configuration. The display pass only scales.
    const U modes[]={U(!lighting && (features&FXAA)),U(lighting),U(!lighting && (features&Bloom)),
                     std::bit_cast<U>(picture.glow),std::bit_cast<U>(picture.fxaa),U(lighting && (features&Mist))};
    const VkSpecializationMapEntry entries[]={{0,0,4},{1,4,4},{2,8,4},{3,12,4},{4,16,4},{5,20,4}};
    const VkSpecializationInfo variant{6,entries,sizeof(modes),modes};
    if(&result==&litScene || &result==&plainScene)stages[1].pSpecializationInfo=&variant;
    VkPipelineVertexInputStateCreateInfo vi{VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO};
    VkPipelineInputAssemblyStateCreateInfo ia{VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO};
    ia.topology=VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST;
    VkPipelineViewportStateCreateInfo vp{VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO};
    vp.viewportCount=vp.scissorCount=1;
    VkPipelineRasterizationStateCreateInfo rs{VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO};
    rs.lineWidth=1;
    VkPipelineMultisampleStateCreateInfo ms{VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO};
    ms.rasterizationSamples=VK_SAMPLE_COUNT_1_BIT;
    VkPipelineDepthStencilStateCreateInfo ds{VK_STRUCTURE_TYPE_PIPELINE_DEPTH_STENCIL_STATE_CREATE_INFO};
    VkPipelineColorBlendAttachmentState attachment{};
    // The combined shader leaves alpha to its destination.
    attachment.colorWriteMask=targetPass==pass?7:15;
    VkPipelineColorBlendStateCreateInfo cb{VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO};
    cb.attachmentCount=1;cb.pAttachments=&attachment;
    VkDynamicState states[]={VK_DYNAMIC_STATE_VIEWPORT,VK_DYNAMIC_STATE_SCISSOR};
    VkPipelineDynamicStateCreateInfo dyn{VK_STRUCTURE_TYPE_PIPELINE_DYNAMIC_STATE_CREATE_INFO};
    dyn.dynamicStateCount=2;dyn.pDynamicStates=states;
    VkGraphicsPipelineCreateInfo pc{VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO};
    pc.stageCount=2;pc.pStages=stages;pc.pVertexInputState=&vi;pc.pInputAssemblyState=&ia;
    pc.pViewportState=&vp;pc.pRasterizationState=&rs;pc.pMultisampleState=&ms;
    pc.pDepthStencilState=&ds;pc.pColorBlendState=&cb;pc.pDynamicState=&dyn;
    pc.layout=filterLayout;pc.renderPass=targetPass;
    auto rc=compilePipeline(pc,&result,0,name,{});
    for(auto stage:stages)vkDestroyShaderModule(device,stage.module,nullptr);
    return rc==VK_SUCCESS;
}

bool Device::createLayers(){
    const bool wide=extent.width>extent.height;
    const float span=gameWidth();
    const auto scale=view!=View::Dual?std::min(extent.width/span,extent.height/240.f):std::min(extent.width/(wide?720.f:400.f),extent.height/(wide?240.f:480.f));
    U w=std::max(1l,std::lround(span*scale)),h=std::max(1l,std::lround(240*scale));
    if(resolution){
        w=U(std::lround(span*resolution));
        h=240*resolution;
    }
    const bool post=features&(Ambient|Shadows|Mist|FXAA|Bloom|HistoryBlend);
    const U sun=(features&Shadows)?Sun::size(h,shadowSize):1;
    if(!makeLayer(SunDepth,sun+(sun>1?Sun::detail(sun):0),sun))return false;
    const U divisor=8u>>std::min(2u,picture.level);
    const U gw=features&Bloom?std::max(1u,w/divisor):1;
    const U gh=features&Bloom?std::max(1u,h/divisor):1;
    previousScene=Scene;
    retainedWorld=LayerCount;
    const bool retain=features&HistoryBlend;
    if(!makeLayer(History,retain?w:1,retain?h:1))return false;
    if(!makeLayer(Depth,w,h) || !makeLayer(Resolved,post?w:1,post?h:1) || !makeLayer(Scene,w,h) ||
       !makeLayer(Highlights,features&Bloom?gw*2:1,features&Bloom?gh*2:1) ||
       !makeLayer(Horizontal,gw,features&Bloom?gh*2:1) || !makeLayer(Glow,gw,gh))return false;
    const U fogSide=(features&Mist)?MistWorld::width:1;
    mistField.ready=mistUploaded=false;
    mistWorld.reset(~0u);mistVisible=false;
    if(!makeLayer(FogMap,fogSide,(features&Mist)?MistWorld::height:1))return false;
    if(!bindLayers() || !layerView(Depth))return false;
    for(U i=0;i<LayerCount;i++)
        if(i!=Depth && !layerView(LayerIndex(i)))return false;
    return true;
}
bool Device::setupFilters(){
    VkSamplerCreateInfo si{VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO};
    si.magFilter=si.minFilter=VK_FILTER_LINEAR;
    si.addressModeU=si.addressModeV=si.addressModeW=VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
    CHECK_VK(vkCreateSampler(device,&si,nullptr,&linear));
    // The material atlas needs the linear sampler even in direct mode.
    if(!effects)return true;
    if(!createLayers())return false;
    si.magFilter=si.minFilter=VK_FILTER_NEAREST;
    CHECK_VK(vkCreateSampler(device,&si,nullptr,&nearest));
    si.magFilter=si.minFilter=VK_FILTER_LINEAR;
    si.compareEnable=VK_TRUE;
    si.compareOp=VK_COMPARE_OP_GREATER;
    CHECK_VK(vkCreateSampler(device,&si,nullptr,&shadowCompare));
    constexpr auto type=VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
    VkDescriptorSetLayoutBinding bindings[]={{0,type,1,VK_SHADER_STAGE_FRAGMENT_BIT,nullptr},
                                             {1,type,1,VK_SHADER_STAGE_FRAGMENT_BIT,nullptr},
                                             {3,type,1,VK_SHADER_STAGE_FRAGMENT_BIT,nullptr},
                                             {4,type,1,VK_SHADER_STAGE_FRAGMENT_BIT,nullptr},
                                             {2,type,1,VK_SHADER_STAGE_FRAGMENT_BIT,nullptr},
                                             {5,VK_DESCRIPTOR_TYPE_STORAGE_BUFFER,1,VK_SHADER_STAGE_FRAGMENT_BIT,nullptr}};
    VkDescriptorSetLayoutCreateInfo di{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO};
    di.bindingCount=fogTraceSupported?6:5;di.pBindings=bindings;
    CHECK_VK(vkCreateDescriptorSetLayout(device,&di,nullptr,&filterBindings));
    VkDescriptorPoolSize counts[]={{type,FilterCount*5},{VK_DESCRIPTOR_TYPE_STORAGE_BUFFER,FilterCount}};
    VkDescriptorPoolCreateInfo pool{VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO};
    pool.maxSets=FilterCount;pool.poolSizeCount=fogTraceSupported?2:1;pool.pPoolSizes=counts;
    CHECK_VK(vkCreateDescriptorPool(device,&pool,nullptr,&filterPool));
    for(U i=0;i<FilterCount;i++){
        VkDescriptorSetAllocateInfo alloc{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO};
        alloc.descriptorPool=filterPool;alloc.descriptorSetCount=1;alloc.pSetLayouts=&filterBindings;
        CHECK_VK(vkAllocateDescriptorSets(device,&alloc,&filterSets[i]));
    }
    updateLayerBindings();
    VkPushConstantRange range{VK_SHADER_STAGE_VERTEX_BIT|VK_SHADER_STAGE_FRAGMENT_BIT,0,128};
    VkPipelineLayoutCreateInfo layoutInfo{VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO};
    layoutInfo.setLayoutCount=1;layoutInfo.pSetLayouts=&filterBindings;
    layoutInfo.pushConstantRangeCount=1;layoutInfo.pPushConstantRanges=&range;
    CHECK_VK(vkCreatePipelineLayout(device,&layoutInfo,nullptr,&filterLayout));
    if((features&(Ambient|Shadows|Mist)) && !makeFilter(fogTraceSupported?"custom/fog_trace.frag":"custom/lighting.frag",filterPass,litScene,true))return false;
    if((features&(Bloom|FXAA|HistoryBlend)) && !makeFilter("custom/lighting.frag",filterPass,plainScene))return false;
    if((features&Bloom) && (!makeFilter("custom/bloom.frag",filterPass,prefilter) ||
        !makeFilter("custom/glow.frag",filterPass,blur)))return false;
    return makeFilter("custom/resolve.frag",pass,presentScene);
}
void Device::bindProbes(){
    if(!fogTraceSupported)return;
    static_assert(MistWorld::staging%256==0);
    VkDescriptorBufferInfo storage{buffer,mistOffset+MistWorld::staging,probeBytes};
    VkWriteDescriptorSet write{VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET};
    write.dstSet=filterSets[Depth];write.dstBinding=5;write.descriptorCount=1;
    write.descriptorType=VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;write.pBufferInfo=&storage;
    vkUpdateDescriptorSets(device,1,&write,0,nullptr);
}
void Device::updateLayerBindings(){
    bindProbes();
    constexpr auto type=VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
    for(U i=0;i<FilterCount;i++){
        for(U binding=0;binding<5;binding++){
            U src=i==PostLit?Resolved:i;
            if(i==PostLit){
                if(binding==2)src=Depth;
                if(binding==3 && (features&Bloom))src=Glow;
            }
            if(binding==2 && (i==Depth || i==Scene))
                src=i==Depth && (features&Shadows)?SunDepth:Depth;
            if(i==Depth && binding==1)src=Scene;
            if((features&HistoryBlend) && (i==Resolved || i==History)){
                // Binding zero supplies history colour. The statically declared
                // shadow comparison sampler still requires a depth view.
                if(binding==2)src=Depth;
                if(binding==1)src=Scene;
                if(binding==3)src=features&Bloom?Glow:Scene;
            }
            if(i==Depth && binding==3)src=Scene; // glow is built after foreground
            if(i==Scene && binding==3 && (features&Bloom))src=Glow;
            if(binding==4 && i==Depth)src=(features&Mist)?FogMap:Scene;
            const bool depth=src==Depth || src==SunDepth;
            auto& source=layers[src];
            const auto sampler=depth?(binding==2?shadowCompare:nearest):linear;
            VkDescriptorImageInfo image{sampler,source.view,
                depth?VK_IMAGE_LAYOUT_DEPTH_STENCIL_READ_ONLY_OPTIMAL:VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL};
            VkWriteDescriptorSet write{VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET};
            write.descriptorCount=1;write.descriptorType=type;write.dstBinding=binding;
            write.dstSet=filterSets[i];write.pImageInfo=&image;
            vkUpdateDescriptorSets(device,1,&write,0,nullptr);
        }
    }
}
// Read only the projected solar disc. Reuse the ordinary submission fence
// on the next render instead of waiting for the GPU on the game thread.
void Device::sampleFlare(U point,float worldX,float worldY){
    const auto& layer=layers[Depth];
    const auto [width,height]=layer.size;
    if(width<3 || height<3)return;
    auto pixel=[](U coord,float extent,float scale,U size){
        float uv=.5f+((float(coord)+.5f)/extent-.5f)*scale;
        return std::clamp(int(uv*size)-1,0,int(size)-3);
    };
    VkImageMemoryBarrier b{VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER};
    b.image=layer.image;
    b.srcQueueFamilyIndex=b.dstQueueFamilyIndex=VK_QUEUE_FAMILY_IGNORED;
    b.subresourceRange={VK_IMAGE_ASPECT_DEPTH_BIT,0,1,0,1};
    b.oldLayout=VK_IMAGE_LAYOUT_DEPTH_STENCIL_READ_ONLY_OPTIMAL;
    b.newLayout=VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL;
    b.srcAccessMask=VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT;
    b.dstAccessMask=VK_ACCESS_TRANSFER_READ_BIT;
    vkCmdPipelineBarrier(cmd,VK_PIPELINE_STAGE_EARLY_FRAGMENT_TESTS_BIT|VK_PIPELINE_STAGE_LATE_FRAGMENT_TESTS_BIT,
                         VK_PIPELINE_STAGE_TRANSFER_BIT,0,0,nullptr,0,nullptr,1,&b);
    VkBufferImageCopy copy{};
    copy.bufferOffset=flareOffset;
    copy.imageSubresource={VK_IMAGE_ASPECT_DEPTH_BIT,0,0,1};
    copy.imageOffset={pixel(point&65535,400,worldX,width),pixel(point>>16,240,worldY,height),0};
    copy.imageExtent={3,3,1};
    vkCmdCopyImageToBuffer(cmd,layer.image,b.newLayout,buffer,1,&copy);
    std::swap(b.oldLayout,b.newLayout);
    b.srcAccessMask=VK_ACCESS_TRANSFER_READ_BIT;
    b.dstAccessMask=VK_ACCESS_SHADER_READ_BIT;
    VkMemoryBarrier host{VK_STRUCTURE_TYPE_MEMORY_BARRIER};
    host.srcAccessMask=VK_ACCESS_TRANSFER_WRITE_BIT;
    host.dstAccessMask=VK_ACCESS_HOST_READ_BIT;
    vkCmdPipelineBarrier(cmd,VK_PIPELINE_STAGE_TRANSFER_BIT,VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT|
                         VK_PIPELINE_STAGE_HOST_BIT,0,1,&host,0,nullptr,1,&b);
    pendingFlare=point;
}
void Device::sampleBarrier(){
    VkMemoryBarrier barrier{VK_STRUCTURE_TYPE_MEMORY_BARRIER};
    barrier.srcAccessMask=VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT|VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT;
    barrier.dstAccessMask=VK_ACCESS_SHADER_READ_BIT|VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT;
    constexpr auto depthStages=VK_PIPELINE_STAGE_EARLY_FRAGMENT_TESTS_BIT|VK_PIPELINE_STAGE_LATE_FRAGMENT_TESTS_BIT;
    vkCmdPipelineBarrier(cmd,VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT|depthStages,
        VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT|depthStages,0,1,&barrier,0,nullptr,0,nullptr);
}
void Device::fullscreen(VkPipeline pipe,LayerIndex source,VkViewport view,float strength){
    VkRect2D clip{{0,0},pipe==presentScene?extent:VkExtent2D{U(view.width),U(view.height)}};
    vkCmdSetViewport(cmd,0,1,&view);vkCmdSetScissor(cmd,0,1,&clip);
    vkCmdBindPipeline(cmd,VK_PIPELINE_BIND_POINT_GRAPHICS,pipe);
    vkCmdBindDescriptorSets(cmd,VK_PIPELINE_BIND_POINT_GRAPHICS,filterLayout,0,1,&filterSets[source],0,nullptr);
    const bool post=pipe==litScene || pipe==plainScene;
    lightParameters[0]=lightParameters[1]=1.f;
    float parameters[]={1,1,0,0,strength,picture.radius*float(layers[Glow].size.height)/120.f};
    vkCmdPushConstants(cmd,filterLayout,VK_SHADER_STAGE_VERTEX_BIT|VK_SHADER_STAGE_FRAGMENT_BIT,
                       0,post?sizeof(lightParameters):sizeof(parameters),post?lightParameters:parameters);
    vkCmdDraw(cmd,3,1,0,0);
}
void Device::filter(VkPipeline pipe,LayerIndex source,LayerIndex dest,float strength){
    auto& layer=layers[dest];
    VkClearValue clear{};
    VkRenderPassBeginInfo rp{VK_STRUCTURE_TYPE_RENDER_PASS_BEGIN_INFO};
    rp.renderPass=filterPass;rp.framebuffer=dest==Scene?postTarget:layer.framebuffer;rp.renderArea.extent=layer.size;
    rp.clearValueCount=1;rp.pClearValues=&clear;
    vkCmdBeginRenderPass(cmd,&rp,VK_SUBPASS_CONTENTS_INLINE);
    fullscreen(pipe,source,{0,0,float(layer.size.width),float(layer.size.height),0,1},strength);
    vkCmdEndRenderPass(cmd);
    sampleBarrier();
}
void Device::destroyFilters(){
    for(auto pipe:{litScene,plainScene,presentScene,blur,prefilter})vkDestroyPipeline(device,pipe,nullptr);
    vkDestroyPipelineLayout(device,filterLayout,nullptr);
    vkDestroyDescriptorPool(device,filterPool,nullptr);
    vkDestroyDescriptorSetLayout(device,filterBindings,nullptr);
    vkDestroySampler(device,linear,nullptr);
    vkDestroySampler(device,nearest,nullptr);
    vkDestroySampler(device,shadowCompare,nullptr);
    vkDestroyRenderPass(device,sunPass,nullptr);
    vkDestroyRenderPass(device,resumePass,nullptr);
    vkDestroyRenderPass(device,scenePass,nullptr);
    vkDestroyRenderPass(device,filterPass,nullptr);
}
void Device::destroyLayers(){
    vkDestroyFramebuffer(device,foregroundTarget,nullptr);
    vkDestroyFramebuffer(device,postTarget,nullptr);
    foregroundTarget=postTarget={};
    for(auto& layer:layers)vkDestroyFramebuffer(device,layer.framebuffer,nullptr);
    for(auto& layer:layers){
        vkDestroyImageView(device,layer.view,nullptr);
        vkDestroyImage(device,layer.image,nullptr);
        vkFreeMemory(device,layer.memory,nullptr);
        layer={};
    }
    vkFreeMemory(device,layerBlock,nullptr);
    layerBlock={};
}
}
