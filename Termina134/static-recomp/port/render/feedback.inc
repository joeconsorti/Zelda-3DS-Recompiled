// SPDX-License-Identifier: GPL-2.0-or-later
// Use the actual scene extent, including expanded aspect and render scale.
// The shader converts the guest's padded, rotated UVs back to screen UVs.
bool Device::initFeedback(){
    VkImageCreateInfo im{VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO};
    im.imageType=VK_IMAGE_TYPE_2D;
    feedbackSize=effects?layers[Scene].size:extent;
    if(!effects){
        const float span=gameWidth();
        const float scale=std::min(extent.width/span,extent.height/240.f);
        feedbackSize={U(std::max(1l,std::lround(span*scale))),U(std::max(1l,std::lround(240*scale)))};
    }
    im.extent={feedbackSize.width,feedbackSize.height,1};
    im.format=VK_FORMAT_R8G8B8A8_UNORM;
    im.mipLevels=im.arrayLayers=1;
    im.samples=VK_SAMPLE_COUNT_1_BIT;
    im.usage=VK_IMAGE_USAGE_TRANSFER_DST_BIT|VK_IMAGE_USAGE_SAMPLED_BIT;
    VkFormatProperties src{},dst{};
    vkGetPhysicalDeviceFormatProperties(gpu,format,&src);
    vkGetPhysicalDeviceFormatProperties(gpu,im.format,&dst);
    feedbackCopy=feedbackCopy && (src.optimalTilingFeatures&VK_FORMAT_FEATURE_BLIT_SRC_BIT) &&
        (dst.optimalTilingFeatures&VK_FORMAT_FEATURE_BLIT_DST_BIT);
    if(!(src.optimalTilingFeatures&VK_FORMAT_FEATURE_SAMPLED_IMAGE_FILTER_LINEAR_BIT))
        feedbackFilter=VK_FILTER_NEAREST;
    VK_TRY(vkCreateImage(device,&im,nullptr,&feedback));
    if(!allocateImage(feedback,VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT,feedbackMemory))return false;
    VK_TRY(vkBindImageMemory(device,feedback,feedbackMemory,0));
    VkImageViewCreateInfo view{VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO};
    view.image=feedback;view.viewType=VK_IMAGE_VIEW_TYPE_2D;view.format=im.format;
    view.subresourceRange={VK_IMAGE_ASPECT_COLOR_BIT,0,1,0,1};
    VK_TRY(vkCreateImageView(device,&view,nullptr,&feedbackView));
    return true;
}
void Device::writeFeedback(VkImage src,VkOffset3D start,VkOffset3D end){
    VkImageMemoryBarrier barrier{VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER};
    barrier.srcQueueFamilyIndex=barrier.dstQueueFamilyIndex=VK_QUEUE_FAMILY_IGNORED;
    barrier.subresourceRange={VK_IMAGE_ASPECT_COLOR_BIT,0,1,0,1};
    auto transition=[&](VkImage image,VkImageLayout before,VkImageLayout after,
                        U reads,U writes,U from,U to){
        barrier.image=image;barrier.oldLayout=before;barrier.newLayout=after;
        barrier.srcAccessMask=reads;barrier.dstAccessMask=writes;
        vkCmdPipelineBarrier(cmd,from,to,0,0,nullptr,0,nullptr,1,&barrier);
    };
    constexpr auto sample=VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
    constexpr auto dest=VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
    constexpr auto source=VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL;
    constexpr auto present=VK_IMAGE_LAYOUT_PRESENT_SRC_KHR;
    constexpr U transfer=VK_PIPELINE_STAGE_TRANSFER_BIT,fragment=VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT;
    transition(feedback,feedbackReady?sample:VK_IMAGE_LAYOUT_UNDEFINED,dest,
               feedbackReady?VK_ACCESS_SHADER_READ_BIT:0,VK_ACCESS_TRANSFER_WRITE_BIT,
               feedbackReady?fragment:VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT,transfer);
    if(src){
        transition(src,surface?present:source,source,VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT,
                   VK_ACCESS_TRANSFER_READ_BIT,VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT,transfer);
        VkImageBlit region{};
        region.srcSubresource=region.dstSubresource={VK_IMAGE_ASPECT_COLOR_BIT,0,0,1};
        region.srcOffsets[0]=start;region.srcOffsets[1]=end;region.dstOffsets[1]={int32_t(feedbackSize.width),int32_t(feedbackSize.height),1};
        vkCmdBlitImage(cmd,src,source,feedback,dest,1,&region,feedbackFilter);
        if(surface)transition(src,source,present,VK_ACCESS_TRANSFER_READ_BIT,0,transfer,
                              VK_PIPELINE_STAGE_BOTTOM_OF_PIPE_BIT);
    }else{
        VkClearColorValue black{};black.float32[3]=1.f;
        vkCmdClearColorImage(cmd,feedback,dest,&black,1,&barrier.subresourceRange);
    }
    transition(feedback,dest,sample,VK_ACCESS_TRANSFER_WRITE_BIT,VK_ACCESS_SHADER_READ_BIT,transfer,fragment);
}
