// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include "api.hpp"
#include <vulkan/vulkan.h>
namespace saria {
// Three bindings per dispatch: input and output storage, then parameters.
// The detile pipeline ignores binding 2. Vertices have 16 float4 attributes.
struct alignas(16) VertexParams {
    float f[96][4];
    U i[4][4];
    U b, count;
};
static_assert(sizeof(VertexParams)==1616 && offsetof(VertexParams,count)==1604);
struct Compute {
    VkDescriptorSetLayout descriptors{};
    VkPipelineLayout layout{};
    VkPipeline pipeline{};
    bool vertex{};
};
extern "C" {
__attribute__((visibility("default"))) VkResult saria_prepare(VkDevice device, VkPipelineCache cache,
                                                              const char* name, Compute* out);
__attribute__((visibility("default"))) void saria_release(VkDevice device, Compute* out);
// The caller owns the queue, command buffer, barriers and descriptor lifetime.
// For vertices, count must match the value in VertexParams and fit the buffers.
__attribute__((visibility("default"))) bool saria_record(VkCommandBuffer cmd, const Compute* program,
                                                        VkDescriptorSet set, U count);
}
}
