// SPDX-License-Identifier: GPL-2.0-or-later
// Modified for Zelda 3DS Recompiled relative to SariaUI-v1.0.0. Project revision 2026-12-30.
#pragma once
#include <memory>
#include <mutex>
#include <span>
#include <fmt/format.h>
#include "video_core/renderer_vulkan/vk_platform.h"
namespace Vulkan { class Instance; }
namespace OOT3D {
class Overlay {
public:
    Overlay(const Vulkan::Instance& instance, vk::Format format, unsigned image_count,
            std::mutex& submit_mutex);
    ~Overlay(); // The caller joins the presenter and drains the GPU first.
    void Draw(vk::CommandBuffer command, vk::Framebuffer framebuffer,
              unsigned width, unsigned height);
    // Prepare the actual ImGui draw list first so Android can keep clean
    // compositions untouched when there are no native overlay vertices.
    bool Prepare(unsigned width, unsigned height);
    void DrawPrepared(vk::CommandBuffer command, vk::Framebuffer framebuffer,
                      unsigned width, unsigned height);
private:
    struct Impl;
    std::unique_ptr<Impl> impl;
};
} // namespace OOT3D
