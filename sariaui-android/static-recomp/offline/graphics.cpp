// SPDX-License-Identifier: GPL-2.0-or-later
#include "graphics.hpp"
namespace saria {
extern "C" void saria_free_graphics(VkDevice device,Graphics* out) {
    if (!out || !device) return;
    vkDestroyPipeline(device,out->pipeline,nullptr);
    vkDestroyPipelineLayout(device,out->layout,nullptr);
    vkDestroyDescriptorSetLayout(device,out->descriptors,nullptr);
    *out={};
}
extern "C" VkResult saria_graphics(
    VkDevice device,VkPipelineCache cache,const char* vertex,VkRenderPass render_pass,
    const VkPipelineVertexInputStateCreateInfo* inputs,bool textured,bool blend,Graphics* out) {
    if (!device || !render_pass || !inputs || !out || out->pipeline || out->layout ||
        out->descriptors || !vertex || std::strncmp(vertex,"draw/",5))
        return VK_ERROR_INITIALIZATION_FAILED;
    const VkDescriptorSetLayoutBinding bindings[]={
        {2,VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER,1,VK_SHADER_STAGE_VERTEX_BIT,nullptr},
        {3,VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER,1,VK_SHADER_STAGE_FRAGMENT_BIT,nullptr}};
    VkDescriptorSetLayoutCreateInfo ds{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO};
    ds.bindingCount=textured?2:1;
    ds.pBindings=bindings;
    VkResult rc=vkCreateDescriptorSetLayout(device,&ds,nullptr,&out->descriptors);
    if (rc!=VK_SUCCESS) return rc;
    VkPipelineLayoutCreateInfo lc{VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO};
    lc.setLayoutCount=1;
    lc.pSetLayouts=&out->descriptors;
    rc=vkCreatePipelineLayout(device,&lc,nullptr,&out->layout);
    VkPipelineShaderStageCreateInfo stage[2]{};
    const char* names[]={vertex,textured?"startup/texture.frag":"startup/solid.frag"};
    for (U i=0;i<2 && rc==VK_SUCCESS;++i) {
        U size{};
        auto words=saria_shader(names[i],&size);
        if (!words) {
            rc=VK_ERROR_INITIALIZATION_FAILED;
            break;
        }
        VkShaderModuleCreateInfo sc{VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO};
        sc.codeSize=size;
        sc.pCode=words;
        stage[i].sType=VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
        stage[i].stage=i?VK_SHADER_STAGE_FRAGMENT_BIT:VK_SHADER_STAGE_VERTEX_BIT;
        stage[i].pName="main";
        rc=vkCreateShaderModule(device,&sc,nullptr,&stage[i].module);
    }
    if (rc==VK_SUCCESS) {
        VkPipelineInputAssemblyStateCreateInfo ia{VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO};
        ia.topology=VK_PRIMITIVE_TOPOLOGY_TRIANGLE_STRIP;
        VkPipelineViewportStateCreateInfo vs{VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO};
        vs.viewportCount=vs.scissorCount=1;
        VkPipelineRasterizationStateCreateInfo rs{VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO};
        rs.lineWidth=1.0f;
        VkPipelineMultisampleStateCreateInfo ms{VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO};
        ms.rasterizationSamples=VK_SAMPLE_COUNT_1_BIT;
        VkPipelineColorBlendAttachmentState color{};
        color.colorWriteMask=15;
        color.blendEnable=blend;
        color.srcColorBlendFactor=color.srcAlphaBlendFactor=VK_BLEND_FACTOR_SRC_ALPHA;
        color.dstColorBlendFactor=color.dstAlphaBlendFactor=VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA;
        VkPipelineColorBlendStateCreateInfo cb{VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO};
        cb.attachmentCount=1;
        cb.pAttachments=&color;
        constexpr VkDynamicState states[]={VK_DYNAMIC_STATE_VIEWPORT,VK_DYNAMIC_STATE_SCISSOR};
        VkPipelineDynamicStateCreateInfo dynamic{VK_STRUCTURE_TYPE_PIPELINE_DYNAMIC_STATE_CREATE_INFO};
        dynamic.dynamicStateCount=2;
        dynamic.pDynamicStates=states;
        VkGraphicsPipelineCreateInfo pc{VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO};
        pc.stageCount=2;
        pc.pStages=stage;
        pc.pVertexInputState=inputs;
        pc.pInputAssemblyState=&ia;
        pc.pViewportState=&vs;
        pc.pRasterizationState=&rs;
        pc.pMultisampleState=&ms;
        pc.pColorBlendState=&cb;
        pc.pDynamicState=&dynamic;
        pc.layout=out->layout;
        pc.renderPass=render_pass;
        rc=vkCreateGraphicsPipelines(device,cache,1,&pc,nullptr,&out->pipeline);
    }
    for (auto& s:stage) vkDestroyShaderModule(device,s.module,nullptr);
    if (rc!=VK_SUCCESS) saria_free_graphics(device,out);
    return rc;
}
}
