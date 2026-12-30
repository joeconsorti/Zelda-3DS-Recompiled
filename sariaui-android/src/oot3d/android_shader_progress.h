// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include <chrono>
#include <cstddef>
#include <string>

#include "video_core/rasterizer_interface.h"

namespace OOT3D {

// Disk cache stages may report thousands of entries during a single display frame.
class AndroidShaderProgress {
public:
    using Clock = std::chrono::steady_clock;
    using Stage = VideoCore::LoadCallbackStage;

    bool ShouldPublish(Stage stage, std::size_t count, std::size_t total, const std::string& object,
                       Clock::time_point now = Clock::now()) {
        if (stage != Stage::Build && stage != Stage::Decompile) {
            return false;
        }
        if (stage == last_stage && object == last_object && total == last_total) {
            if (count == last_count || (count > last_count && count < total && now < next_update)) {
                return false;
            }
        }
        last_stage = stage;
        last_object = object;
        last_total = total;
        last_count = count;
        next_update = now + std::chrono::milliseconds(80);
        return true;
    }

private:
    Stage last_stage{Stage::Prepare};
    std::string last_object;
    std::size_t last_total{};
    std::size_t last_count{};
    Clock::time_point next_update{};
};
} // namespace OOT3D
