// SPDX-License-Identifier: GPL-2.0-or-later
#include "compute.hpp"
namespace saria {
extern "C" void saria_release(VkDevice device,Compute* out) {
    if (!out || !device) return;
    vkDestroyPipeline(device,out->pipeline,nullptr);
    vkDestroyPipelineLayout(device,out->layout,nullptr);
    vkDestroyDescriptorSetLayout(device,out->descriptors,nullptr);
    *out={};
}
extern "C" VkResult saria_prepare(VkDevice device,VkPipelineCache cache,const char* name,Compute* out) {
    if (!device || !out || !name || out->descriptors || out->layout || out->pipeline)
        return VK_ERROR_INITIALIZATION_FAILED;
    U bytes{};
    const auto* words=saria_shader(name,&bytes);
    const bool vertex=!std::strncmp(name,"vertex/",7);
    if (!words || (!vertex && std::strcmp(name,"startup/detile.comp")))
        return VK_ERROR_INITIALIZATION_FAILED;
    const VkDescriptorSetLayoutBinding bindings[]={
        {0,VK_DESCRIPTOR_TYPE_STORAGE_BUFFER,1,VK_SHADER_STAGE_COMPUTE_BIT,nullptr},
        {1,VK_DESCRIPTOR_TYPE_STORAGE_BUFFER,1,VK_SHADER_STAGE_COMPUTE_BIT,nullptr},
        {2,VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER,1,VK_SHADER_STAGE_COMPUTE_BIT,nullptr}};
    VkDescriptorSetLayoutCreateInfo ds{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO};
    ds.bindingCount=vertex?3:2;
    ds.pBindings=bindings;
    VkResult rc=vkCreateDescriptorSetLayout(device,&ds,nullptr,&out->descriptors);
    if (rc!=VK_SUCCESS) return rc;
    VkPipelineLayoutCreateInfo lc{VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO};
    lc.setLayoutCount=1;
    lc.pSetLayouts=&out->descriptors;
    rc=vkCreatePipelineLayout(device,&lc,nullptr,&out->layout);
    if (rc==VK_SUCCESS) {
        VkShaderModuleCreateInfo sc{VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO};
        sc.codeSize=bytes;
        sc.pCode=words;
        VkShaderModule module{};
        rc=vkCreateShaderModule(device,&sc,nullptr,&module);
        if (rc==VK_SUCCESS) {
            VkComputePipelineCreateInfo pc{VK_STRUCTURE_TYPE_COMPUTE_PIPELINE_CREATE_INFO};
            pc.layout=out->layout;
            pc.stage.sType=VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
            pc.stage.stage=VK_SHADER_STAGE_COMPUTE_BIT;
            pc.stage.module=module;
            pc.stage.pName="main";
            rc=vkCreateComputePipelines(device,cache,1,&pc,nullptr,&out->pipeline);
            vkDestroyShaderModule(device,module,nullptr);
        }
    }
    if (rc!=VK_SUCCESS) saria_release(device,out);
    else out->vertex=vertex;
    return rc;
}
extern "C" bool saria_record(VkCommandBuffer cmd,const Compute* program,VkDescriptorSet set,U count) {
    if (!cmd || !set || !program || !program->pipeline ||
        (program->vertex ? !count || count>65535*64 : count!=128*128)) return false;
    vkCmdBindPipeline(cmd,VK_PIPELINE_BIND_POINT_COMPUTE,program->pipeline);
    vkCmdBindDescriptorSets(cmd,VK_PIPELINE_BIND_POINT_COMPUTE,program->layout,0,1,&set,0,nullptr);
    if (program->vertex) vkCmdDispatch(cmd,(count+63)/64,1,1);
    else vkCmdDispatch(cmd,8,16,1);
    return true;
}
}
