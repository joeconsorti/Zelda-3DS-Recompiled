// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include "../render_journal.hpp"
#include "geometry.hpp"
#include "meadow.hpp"
#include "sun.hpp"
#include "mist_world.hpp"
#include "../materials.hpp"
#include "images.hpp"
#include "sampled.hpp"
#include "oot3d/mod_textures.h"
#include "../../offline/assets.hpp"
#include <algorithm>
#include <atomic>
#include <unordered_map>
#ifdef __ANDROID__
#include "../flight_trace.hpp"
#define VK_USE_PLATFORM_ANDROID_KHR
#endif
#include <vulkan/vulkan.h>
#include "pipeline_store.hpp"
namespace saria::port {
// Rendering and input both use the activity's logical orientation. No
// vertex or fullscreen pass pre-rotates the image into panel coordinates.
inline bool configureSwapchain(VkSwapchainCreateInfoKHR& sc,const VkSurfaceCapabilitiesKHR& caps,
                               VkExtent2D window){
    auto extent=caps.currentExtent;
    if(extent.width==UINT32_MAX || extent.height==UINT32_MAX){
        if(!window.width || !window.height)return false;
        extent.width=std::clamp(window.width,caps.minImageExtent.width,caps.maxImageExtent.width);
        extent.height=std::clamp(window.height,caps.minImageExtent.height,caps.maxImageExtent.height);
    }
    if(!extent.width || !extent.height)return false;
    sc.imageExtent=extent;
    sc.preTransform=(caps.supportedTransforms&VK_SURFACE_TRANSFORM_IDENTITY_BIT_KHR)?
        VK_SURFACE_TRANSFORM_IDENTITY_BIT_KHR:caps.currentTransform;
    return true;
}

struct Device {
    RenderJournal* renderLog{};
    U renderNumber{},renderScene=~0u;
    VkResult compilePipeline(const VkGraphicsPipelineCreateInfo& pc,VkPipeline* out,
                             U id,const char* pass,VkPipelineCache cache){
        // Same modules, descriptors, blend, depth and render pass on retry.
        // Existing positive and negative pipeline caches still own the outcome.
        return createWithRecovery([&](bool retry){
            auto info=pc;
            if(retry){
                info.flags|=VK_PIPELINE_CREATE_DISABLE_OPTIMIZATION_BIT;
                info.flags&=~VkPipelineCreateFlags(0x100u); // FAIL_ON_PIPELINE_COMPILE_REQUIRED
            }
            return vkCreateGraphicsPipelines(device,retry?VK_NULL_HANDLE:cache,1,&info,nullptr,out);
        },[&](bool recovered,VkResult status){
            if(renderLog)renderLog->add(recovered?RenderJournal::Recovery:RenderJournal::Draw,
                pass,renderNumber,renderScene,~0u,0,id,pc.stageCount,int(status));
        });
    }
    Device()=default;
    Device(const Device&)=delete;
    ~Device();
    // A zero material budget keeps texture data in the storage buffer.
    bool init(void* window=nullptr,U materialBudget=UINT32_MAX,bool postProcessing=true);
    enum : U { FXAA=1, Bloom=2, Ambient=4, Shadows=8, Mist=512, Grass=16 };
    // Set before init. The active descriptor layout stays fixed until teardown.
    U features=Bloom|Ambient|Shadows;
    enum class View { Dual, Game, Touch };
#ifdef TERMINA_SESSION
    static constexpr View view=View::Game;
#else
    View view=View::Dual;
#endif
    bool expand{};
    U shadowSize{};
    struct Picture {
        float glow=.46f,threshold=.77f,radius=1.f;
        U level=1;
        float ao=1.f,shadow=1.f,fxaa=1.f,wind=1.f;
        bool enhanceBloom{},aoOnly{};
        static constexpr int mistDefault=1600;
        static constexpr int mistDistance(int units){
            return std::clamp(units,50,14400);
        }
        float mistDensity=.25f,mistRange=float(mistDefault);
        U mistHeight=35,mistCoverage=35;
        bool operator==(const Picture&)const=default;
        // Options.picture() passes percentages, except the bloom detail index.
        static constexpr Picture fromControls(const int (&v)[8]){
            return {std::clamp(v[0],0,200)*.01f,std::clamp(v[1],25,95)*.01f,
                    std::clamp(v[2],50,200)*.01f,U(std::clamp(v[3],0,2)),
                    std::clamp(v[4],0,200)*.01f,std::clamp(v[5],0,160)*.01f,
                    std::clamp(v[6],10,100)*.01f,std::clamp(v[7],0,200)*.01f,true};
        }
        constexpr U enabled(U mask)const{
            if(!glow)mask&=~Bloom;
            if(!ao)mask&=~Ambient;
            if(!shadow)mask&=~Shadows;
            return mask;
        }
        static constexpr U shadowPixels(int level){
            constexpr U sizes[]={256,512,768,1024,1536,2048};
            return sizes[std::clamp(level,0,5)];
        }
    } picture;
    U resolution{}; // Zero uses the output extent for host tools and recovery.
    static float gameSpan(U width,U height,bool expanded){
        return expanded && height && width ? std::clamp(240.f*width/height,320.f,240.f*32/9) : 400.f;
    }
    float gameWidth()const{
        if(view==View::Game && !expand)return 240.f*16/9;
        return gameSpan(extent.width,extent.height,expand && view==View::Game);
    }
    bool presented()const{return queued;}
    // Completed submission, measured only after its existing fence signals.
    uint32_t gpuMicros{};
    // Flight report bits 18..31. The display thread reads this immediately
    // after render. No image readback or extra synchronization is needed.
    static constexpr U probeBytes=16*12*sizeof(U);
    bool fogTraceSupported{},probePending{},probeReady{},probeSubmitted{};
    std::array<U,16*12> fogProbes{};
    void bindProbes();
    U mistTrace{},mistCells[5]{};
#ifdef __ANDROID__
    diag::Stages stages;
    U vendorId{},deviceId{},driverVersion{};
#endif
    enum class Step : int { Waiting, Window, DeviceSetup, Pipelines, Fence, Acquire, Submit, Present, Posted, Rebuild, Copy, Failed, Validate };
    // The activity reads the last display operation without taking a lock
    // that might itself be held up by a driver call.
    std::atomic<Step>* progress{};
    void mark(Step value){if(progress)progress->store(value,std::memory_order_relaxed);}
#if defined(__ANDROID__) || defined(SARIA_TEST_HEADLESS)
    bool createSurface(void* window);
    bool hasSurface()const{return surface!=VK_NULL_HANDLE;}
    bool detachSurface();
    bool attachSurface(void* window);
#endif
    // The immutable pack mapping must stay alive until the device is destroyed.
    void bindPack(Assets pack,const ModPack* mods=nullptr){hd.bind(mods);assets=pack;if(features&(Grass|Mist))meadow.load(pack);resident.clear();used=0;sampled.clear();geometry.clear();images.clear();}
    PipelineStore pipelineStore;
    static constexpr U warmTotal=64+SceneModes+materialCount+materialBaseCount;
    U warmDone{},runtimeMisses{},loadedBytes{};
    bool unavailable[SceneModes+2*materialCount]{};
    U skippedPipelines{};
    bool warmStep(U batch=1);
    bool savePipelines();
    bool render(const Frame& frame,bool generated=false);
#ifndef __ANDROID__
    // Lock only the wind clock during repeatable headless GPU readbacks.
    std::optional<U> testWindMs;
    U visibleRoots()const{
        U count=0;
        for(const auto& batch:meadow.batches)count+=batch.count+batch.distant+batch.cards;
        return count;
    }
    // Each host replay starts with no previous gameplay or pause image.
    // Keep the retained pause scene across all frames within that replay.
    void resetFeedback(){feedbackValid=false;pauseScene=LayerCount;}
#endif
    // Process active Android pressure only after the prior submission fence.
    void requestTrim(){trimPending=true;}
    U arenaBytes()const{return bufferBytes;}
    Wide uploadedBytes()const{return uploaded;}
    Wide sampledBytes()const{return sampledUploaded;}
    Wide imageBytes()const{return atlasUploaded;}
    Wide geometryBytes()const{return meshUploaded;}
    bool needsSurface()const{return stale;}
    bool deviceLost()const{return lost;}
    bool needsRebuild()const{return lost || !mapped;}
    const unsigned char* pixels()const{return mapped+readOffset;}
    static constexpr U width=400,height=480;
    U readbackBytes() const {return extent.width*extent.height*4;}
    bool readbackSize(U w,U h){
        if(device || !w || !h || w>4096 || h>4096 || Wide(w)*h>4096ull*2160)return false;
        extent={w,h};
        return true;
    }
private:
    U screenMask()const{return view==View::Dual?3u:view==View::Touch?2u:1u;}
    bool visible(const Draw& d)const{
        if(view==View::Game)return d.screen==0;
        return d.screen<2 && (screenMask()&(1u<<d.screen))!=0;
    }
    bool stale{},lost{},effects{},queued{};
    bool succeeded(VkResult rc){
        if(rc==VK_ERROR_DEVICE_LOST)lost=true;
        return rc==VK_SUCCESS;
    }
    bool surfaceResult(VkResult result){
        if(result==VK_INCOMPLETE || result==VK_ERROR_OUT_OF_DATE_KHR || result==VK_ERROR_SURFACE_LOST_KHR ||
           result==VK_ERROR_NATIVE_WINDOW_IN_USE_KHR)stale=true;
        return succeeded(result);
    }
    VkInstance instance{};
    VkPhysicalDevice gpu{};
    VkFormat sceneDepthFormat=VK_FORMAT_D16_UNORM;
    float depthSteps=1.f;
    VkPhysicalDeviceMemoryProperties memory{};
    PFN_vkGetImageMemoryRequirements2 imageRequirements2{};
    PFN_vkGetBufferMemoryRequirements2 bufferRequirements2{};
    VkMemoryRequirements imageRequirements(VkImage image,bool& dedicated)const;
    bool allocateImage(VkImage image,U flags,VkDeviceMemory& block,U preferred=0);
    VkDevice device{};
    VkQueue queue{};
    VkCommandPool pool{};
    VkCommandBuffer cmd{};
    Meadow meadow;
    VkPipeline blades{},cards{},caster{},cutoutCaster{};
    VkRenderPass sunPass{};
    VkRenderPass pass{},scenePass{},resumePass{},filterPass{};
    VkFramebuffer foregroundTarget{},postTarget{};
    struct Layer {
        VkImage image{};
        VkImageView view{};
        VkFramebuffer framebuffer{};
        VkDeviceMemory memory{};
        VkExtent2D size{};
    };
    enum LayerIndex {Scene,Highlights,Horizontal,Glow,Depth,Resolved,SunDepth,FogMap,FogOpacity,LayerCount};
    Layer layers[LayerCount]{};
    LayerIndex pauseScene=LayerCount;
    Wide grassMillis{},lastMillis{};
    VkDeviceMemory layerBlock{};
    VkSampler linear{},nearest{},shadowCompare{};
    VkDescriptorSetLayout filterBindings{};
    VkDescriptorPool filterPool{};
    VkDescriptorSet filterSets[LayerCount]{};
    VkPipelineLayout filterLayout{};
    VkPipeline prefilter{},blur{},presentScene{},litScene{},fogPass{},plainScene{};
    float lightParameters[32]{};
    MistField mistField;
    MistWorld mistWorld;
    bool mistUploaded{};
    VkDeviceSize mistOffset{};
    void uploadMist(const Frame& frame,size_t sceneEnd,const float (&view)[3][4]);
    bool mistVisible{};
    bool setupFilters();
    bool createLayers();
    void updateLayerBindings();
    void destroyLayers();
    void destroyTargets();
    void destroyFilters();
    bool makeLayer(LayerIndex index,U w,U h);
    bool bindLayers();
    bool layerView(LayerIndex index);
    bool makeFilter(const char* name,VkRenderPass targetPass,VkPipeline& result,bool lighting=false);
    void filter(VkPipeline pipeline,LayerIndex source,LayerIndex dest,float strength);
    void fullscreen(VkPipeline pipeline,LayerIndex source,VkViewport view,float strength,const U* colors=nullptr);
    void sampleBarrier();
    VkBuffer buffer{};
    VkDeviceMemory allocation{},imageMemory{};
    VkImage target{},depth{};
    VkDeviceMemory depthMemory{};
    VkImageView depthView{};
    VkDescriptorSetLayout descriptorLayout{};
    VkDescriptorPool descriptors{};
    VkDescriptorSet set{};
    VkPipelineLayout layout{};
    VkPipelineCache pipelineCache{};
    bool preparePipelines(const Frame* frame,U end=0);
    VkPipeline uiPipeline[32][2]{},scenePipeline[SceneModes+2*materialCount]{};
    VkFence fence{};
    VkQueryPool frameQueries{};
    uint32_t timestampBits{};
    float timestampPeriod{};
    bool queryPending{};
    VkSurfaceKHR surface{};
    VkSwapchainKHR chain{};
    VkSemaphore acquire{};
    struct Output { VkImage image{};VkImageView view{};VkFramebuffer framebuffer{};VkSemaphore finished{}; };
    std::vector<Output> outputs;
    VkExtent2D extent{width,height};
    VkFormat format=VK_FORMAT_R8G8B8A8_UNORM;
    U family{};
    unsigned char* mapped{};
    bool coherent{};
    static constexpr U mib=1024*1024,vertexAt=mib;
    // Each bucket reserves the first MiB for offscreen readback. Boundaries
    // are aligned for index, vertex and storage-buffer use on Android.
    struct Arena {U index,pixels,cache,end;};
    static constexpr Arena arenas[]={
        {4*mib,5*mib,8*mib,16*mib},
        {7*mib,8*mib,16*mib,32*mib},
        {14*mib,16*mib,32*mib,64*mib},
        {14*mib,16*mib,40*mib,72*mib}
    };
    static constexpr auto largest=arenas[std::size(arenas)-1];
    static_assert(largest.index==GeometryCache::indexAt && largest.pixels==GeometryCache::pixelsAt);
    static_assert(largest.cache-largest.pixels==4*ImageCache::capacity);
    U readOffset{},indexAt{},pixelsAt{},cacheAt{},bufferBytes{};
    bool trimPending{};
    void releaseArena();
    bool resizeArena(Arena arena);
    Assets assets{};
    ModTextures hd;
    struct Location {U word,bytes;};
    std::unordered_map<U,Location> resident;
    std::unordered_map<U,U> required;
    U used{};
    Wide uploaded{},sampledUploaded{};
    SampledImages sampled;
    VkExtent2D feedbackSize{};
    VkImage feedback{};
    VkImageView feedbackView{};
    VkDeviceMemory feedbackMemory{};
    bool feedbackCopy=true,feedbackReady{},feedbackValid{};
    VkFilter feedbackFilter=VK_FILTER_LINEAR;
    bool initFeedback();
    void writeFeedback(VkImage src,VkOffset3D start={},VkOffset3D end={});
    VkImage materialImage{};
    VkImageView materialView{};
    VkDeviceMemory materialMemory{};
    std::vector<VkBufferImageCopy> transfers;
    bool readable{};
    bool setupMaterials(U budget);
    bool replaceMaterials(SampledImages& replacement);
    void transferMaterials();
    GeometryCache geometry;
    ImageCache images;
    Wide meshUploaded{},atlasUploaded{};
    bool upload(const Frame& frame);
    bool allocate(VkMemoryRequirements req,U flags,VkDeviceMemory& result,VkImage exclusive={},VkBuffer exclusiveBuffer={});
    bool targets(void* window);
    bool setup();
};
}
