// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include "compute.hpp"
namespace saria {
// Startup draws use one color target, no depth test and a triangle strip.
// Set 0 holds the vertex parameters at 2 and an optional sampler at 3.
struct Graphics {
    VkDescriptorSetLayout descriptors{};
    VkPipelineLayout layout{};
    VkPipeline pipeline{};
};
extern "C" {
__attribute__((visibility("default"))) VkResult saria_graphics(
    VkDevice device,VkPipelineCache cache,const char* vertex,VkRenderPass render_pass,
    const VkPipelineVertexInputStateCreateInfo* inputs,bool textured,bool blend,Graphics* out);
__attribute__((visibility("default"))) void saria_free_graphics(VkDevice device,Graphics* out);
}
}
