// SPDX-License-Identifier: GPL-2.0-or-later
// Validate the image creation and transfer commands without needing a driver.
#define VK_NO_PROTOTYPES
#include <vulkan/vulkan.h>
#include <algorithm>
#include <cassert>
#include <cmath>
#include <cstdio>
namespace {
using U=uint32_t;
VkExtent3D created{};
VkOffset3D blit{};
void vkGetPhysicalDeviceFormatProperties(int,VkFormat,VkFormatProperties* p){
    p->optimalTilingFeatures=VK_FORMAT_FEATURE_BLIT_SRC_BIT|VK_FORMAT_FEATURE_BLIT_DST_BIT|
                             VK_FORMAT_FEATURE_SAMPLED_IMAGE_FILTER_LINEAR_BIT;
}
VkResult vkCreateImage(int,VkImageCreateInfo* im,void*,VkImage*){
    created=im->extent;return VK_SUCCESS;
}
VkResult vkCreateImageView(int,VkImageViewCreateInfo*,void*,VkImageView*){return VK_SUCCESS;}
VkResult vkBindImageMemory(int,VkImage,int,int){return VK_SUCCESS;}
void vkCmdPipelineBarrier(...){}
void vkCmdClearColorImage(...){}
void vkCmdBlitImage(int,VkImage,VkImageLayout,VkImage,VkImageLayout,U,VkImageBlit* b,VkFilter filter){
    assert(filter==VK_FILTER_LINEAR);
    blit=b->dstOffsets[1];
}
struct Device {
    int gpu{},device{},cmd{},surface{},feedbackMemory{};
    VkFormat format=VK_FORMAT_R8G8B8A8_UNORM;
    VkImage feedback{};
    VkImageView feedbackView{};
    VkFilter feedbackFilter=VK_FILTER_LINEAR;
    bool effects=true,feedbackCopy=true,feedbackReady=false;
    enum { Scene };
    struct Layer { VkExtent2D size; } layers[1]{};
    VkExtent2D feedbackSize{},extent{1280,720};
    float gameWidth()const{return 240.f*16/9;}
    bool allocateImage(VkImage,int,int&){return true;}
    bool initFeedback();
    void writeFeedback(VkImage,VkOffset3D,VkOffset3D);
};
#define VK_TRY(call) if((call)!=VK_SUCCESS)return false
#include "../render/feedback.inc"
}
int main(){
    Device d;
    for(int scale=1;scale<=6;++scale)for(float aspect:{4.f/3,16.f/9,21.f/9}){
        U h=240*scale,w=U(std::lround(aspect*h));
        d.layers[0].size={w,h};
        assert(d.initFeedback() && created.width==w && created.height==h);
        d.writeFeedback(reinterpret_cast<VkImage>(&d),{0,0,0},{1280,720,1});
        assert(U(blit.x)==w && U(blit.y)==h);
    }
    d.effects=false;
    d.extent={1280,960};
    assert(d.initFeedback() && created.width==1280 && created.height==720);
    std::puts("Feedback allocation and blit dimensions passed for 18 scene sizes and direct mode");
}
