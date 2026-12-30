// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include <future>
#include <array>
#include <atomic>
#include <thread>
#include <vector>
#include <vulkan/vulkan.h>

extern "C" void winPumpPipeline();
inline thread_local bool pcCompilerWorker{};

// Called only for scene materials, before the grass/caster state changes.
// The vertex layout, dynamic states and render pass are immutable until
// run returns. Each material owns all the fields changed inside the loop.
struct SceneBatch {
    struct Job {
        uint32_t index;
        VkPipelineShaderStageCreateInfo shaders[2];
        VkPipelineRasterizationStateCreateInfo raster;
        VkPipelineDepthStencilStateCreateInfo depth;
        VkPipelineColorBlendAttachmentState blend;
        VkResult status{VK_NOT_READY};
    };
    std::vector<Job> jobs;
    void add(uint32_t id,const VkGraphicsPipelineCreateInfo& pc){
        jobs.push_back({id,{pc.pStages[0],pc.pStages[1]},*pc.pRasterizationState,
            *pc.pDepthStencilState,pc.pColorBlendState->pAttachments[0]});
    }
    template<class Compile> void run(const VkGraphicsPipelineCreateInfo& pc,Compile compile){
        if(jobs.empty())return;
        std::atomic<size_t> next{};
        auto worker=[&]{
            for(;;){
                auto i=next.fetch_add(1,std::memory_order_relaxed);
                if(i>=jobs.size())return;
                auto& job=jobs[i];
                auto info=pc;
                auto blend=*pc.pColorBlendState;
                blend.pAttachments=&job.blend;
                info.pColorBlendState=&blend;
                info.pRasterizationState=&job.raster;
                info.pDepthStencilState=&job.depth;
                info.pStages=job.shaders;
                job.status=compile(info,job.index);
            }
        };
        // The Vulkan cache is internally synchronized (no EXTERNALLY_SYNCHRONIZED).
        // Keep one CPU free for window dispatch and limit driver memory spikes.
        const size_t threads=std::min<size_t>(jobs.size(),std::clamp(std::thread::hardware_concurrency()/2,1u,4u));
        std::array<std::future<void>,4> work;
        size_t launched=0;
        try{
            for(;launched<threads;++launched)
                work[launched]=std::async(std::launch::async,[&]{pcCompilerWorker=true;worker();});
        }catch(const std::system_error&){if(!launched)worker();}
        for(size_t i=0;i<launched;++i){
            while(work[i].wait_for(std::chrono::milliseconds(12))!=std::future_status::ready)winPumpPipeline();
            work[i].get();
        }
    }
};
