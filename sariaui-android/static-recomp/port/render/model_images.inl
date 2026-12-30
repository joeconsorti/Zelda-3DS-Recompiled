// SPDX-License-Identifier: GPL-2.0-or-later
// Included by device.cpp inside saria::port. Only the render thread owns
// these objects. The previous submission fence is complete before eviction.
void Device::discardModel(ModelImage& m){
    if(m.descriptor)vkFreeDescriptorSets(device,modelPool,1,&m.descriptor);
    vkDestroySampler(device,m.sampler,nullptr);
    vkDestroyImageView(device,m.view,nullptr);
    vkDestroyImage(device,m.image,nullptr);
    vkFreeMemory(device,m.memory,nullptr);
    modelBytes-=m.bytes;
    m={};
}
void Device::clearModels(){
    for(auto& m:models)discardModel(m);
    models.clear();
    modelSets.clear();
    vkDestroyDescriptorPool(device,modelPool,nullptr);
    modelPool={};
}

bool Device::makeModel(ModelImage& m,U offset,U lower){
    const U levels=1+(m.options&255);
    VkImageCreateInfo im{VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO};
    im.imageType=VK_IMAGE_TYPE_2D;im.format=VK_FORMAT_R8G8B8A8_UNORM;
    im.extent={m.width,m.height,1};im.mipLevels=levels;im.arrayLayers=1;
    im.samples=VK_SAMPLE_COUNT_1_BIT;im.tiling=VK_IMAGE_TILING_OPTIMAL;
    im.usage=VK_IMAGE_USAGE_SAMPLED_BIT|VK_IMAGE_USAGE_TRANSFER_DST_BIT;
    VK_TRY(vkCreateImage(device,&im,nullptr,&m.image));
    bool dedicated=false;
    auto req=imageRequirements(m.image,dedicated);
    if(modelBytes+req.size>24*mib ||
       !allocate(req,VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT,m.memory,dedicated?m.image:VK_NULL_HANDLE))return false;
    modelBytes+=m.bytes=req.size;
    VK_TRY(vkBindImageMemory(device,m.image,m.memory,0));
    VkImageViewCreateInfo view{VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO};
    view.image=m.image;view.viewType=VK_IMAGE_VIEW_TYPE_2D;view.format=im.format;
    view.subresourceRange={VK_IMAGE_ASPECT_COLOR_BIT,0,levels,0,1};
    VK_TRY(vkCreateImageView(device,&view,nullptr,&m.view));

    VkSamplerCreateInfo si{VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO};
    si.magFilter=(m.filter&linearFilter)?VK_FILTER_LINEAR:VK_FILTER_NEAREST;
    si.minFilter=levels==1?si.magFilter:(m.options&512)?VK_FILTER_NEAREST:VK_FILTER_LINEAR;
    si.mipmapMode=(m.options&256)?VK_SAMPLER_MIPMAP_MODE_LINEAR:VK_SAMPLER_MIPMAP_MODE_NEAREST;
    auto wrap=[](U v){
        return (v&3)==0?VK_SAMPLER_ADDRESS_MODE_REPEAT:
               (v&3)==1?VK_SAMPLER_ADDRESS_MODE_MIRRORED_REPEAT:VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
    };
    si.addressModeU=wrap(m.filter>>8);si.addressModeV=wrap(m.filter>>10);
    si.minLod=float((m.options>>10)&15);si.maxLod=float(levels-1);
    VK_TRY(vkCreateSampler(device,&si,nullptr,&m.sampler));
    VkDescriptorSetAllocateInfo sets{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO};
    sets.descriptorPool=modelPool;sets.descriptorSetCount=1;sets.pSetLayouts=&descriptorLayout;
    VK_TRY(vkAllocateDescriptorSets(device,&sets,&m.descriptor));
    VkDescriptorBufferInfo storage{buffer,pixelsAt,bufferBytes-pixelsAt+((features&Grass)?8*mib:0)};
    VkDescriptorImageInfo sampledModel{m.sampler,m.view,VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL};
    VkWriteDescriptorSet writes[2]{};
    for(U i=0;i<2;++i){
        writes[i].sType=VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
        writes[i].dstSet=m.descriptor;writes[i].dstBinding=i;writes[i].descriptorCount=1;
    }
    writes[0].descriptorType=VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;writes[0].pBufferInfo=&storage;
    writes[1].descriptorType=VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;writes[1].pImageInfo=&sampledModel;
    vkUpdateDescriptorSets(device,2,writes,0,nullptr);

    VkBufferImageCopy regions[8]{};
    for(U i=0;i<levels;++i){
        auto& copy=regions[i];
        copy.bufferOffset=pixelsAt+4ull*(i?lower:offset);
        copy.imageSubresource={VK_IMAGE_ASPECT_COLOR_BIT,i,0,1};
        copy.imageExtent={m.width>>i,m.height>>i,1};
        if(i)lower+=copy.imageExtent.width*copy.imageExtent.height;
    }
    VkImageMemoryBarrier barrier{VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER};
    barrier.image=m.image;barrier.subresourceRange=view.subresourceRange;
    barrier.srcQueueFamilyIndex=barrier.dstQueueFamilyIndex=VK_QUEUE_FAMILY_IGNORED;
    barrier.newLayout=VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
    barrier.dstAccessMask=VK_ACCESS_TRANSFER_WRITE_BIT;
    vkCmdPipelineBarrier(cmd,VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT,VK_PIPELINE_STAGE_TRANSFER_BIT,
                         0,0,nullptr,0,nullptr,1,&barrier);
    vkCmdCopyBufferToImage(cmd,buffer,m.image,barrier.newLayout,levels,regions);
    barrier.oldLayout=barrier.newLayout;barrier.newLayout=VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
    barrier.srcAccessMask=VK_ACCESS_TRANSFER_WRITE_BIT;barrier.dstAccessMask=VK_ACCESS_SHADER_READ_BIT;
    vkCmdPipelineBarrier(cmd,VK_PIPELINE_STAGE_TRANSFER_BIT,VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT,
                         0,0,nullptr,0,nullptr,1,&barrier);
    ++modelUploads;
    return true;
}

bool Device::prepareModels(const Frame& frame){
    ++modelSerial;
    modelSets.assign(frame.draws.size(),VK_NULL_HANDLE);
    std::erase_if(models,[&](ModelImage& m){
        if(!m.source.expired() && modelSerial-m.last<=2)return false;
        discardModel(m);
        return true;
    });
    if(frame.atlases.empty())return true;
    if(!modelPool){
        VkDescriptorPoolSize sizes[]={{VK_DESCRIPTOR_TYPE_STORAGE_BUFFER,maxModels},
                                      {VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER,maxModels}};
        VkDescriptorPoolCreateInfo pool{VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO};
        pool.flags=VK_DESCRIPTOR_POOL_CREATE_FREE_DESCRIPTOR_SET_BIT;
        pool.maxSets=maxModels;pool.poolSizeCount=2;pool.pPoolSizes=sizes;
        if(!succeeded(vkCreateDescriptorPool(device,&pool,nullptr,&modelPool)))return !lost;
    }
    for(const auto& d:frame.draws){
        const auto& p=d.params;
        if(!visible(d) || d.screen || (p.flags&1) ||
           (p.texel&(atlasTexture|preparedTexture))!=atlasTexture)continue;
        U slot=p.texel&~atlasTexture;
        const auto& source=frame.atlases[slot];
        const U ui=uiOffset(p.flags),chain=ui?frame.pixels[ui+8]:0;
        U lower=0,count=0,options=0;
        if(chain){
            if(Wide(chain)+3>frame.pixels.size())return false;
            const U* record=frame.pixels.data()+chain-1;
            lower=record[0];count=record[1];options=record[2];
            U last=options&255;
            if(!last || last>7 || ((options>>10)&15)>last ||
               !(p.width>>last) || !(p.height>>last) || Wide(lower)+count>frame.pixels.size())return false;
            U expected=0;
            for(U k=1;k<=last;k++)expected+=(p.width>>k)*(p.height>>k);
            if(count!=expected)return false;
        }
        const U filter=d.sampling&0x2f00;
        // Independent mip uploads can change while level zero stays put.
        // Reuse requires the same immutable base and all lower-level bytes.
        auto match=[&](const ModelImage& m){
            return m.width==p.width && m.height==p.height && m.filter==filter &&
                   m.options==options && m.source.lock()==source &&
                   m.lower.size()==count && (!count ||
                    !std::memcmp(m.lower.data(),frame.pixels.data()+lower,4ull*count));
        };
        auto found=std::find_if(models.begin(),models.end(),match);
        if(found==models.end()){
            if(models.size()>=maxModels)continue;
            auto& m=models.emplace_back();
            m.width=p.width;m.height=p.height;m.filter=filter;m.options=options;m.source=source;
            if(count)m.lower.assign(frame.pixels.begin()+lower,frame.pixels.begin()+lower+count);
            if(!makeModel(m,images[slot],lower)){
                discardModel(m);models.pop_back();
                if(lost)return false;
                continue; // The storage copy remains valid on allocation failure.
            }
            found=std::prev(models.end());
        }
        found->last=modelSerial;
        modelSets[&d-frame.draws.data()]=found->descriptor;
    }
    return true;
}
