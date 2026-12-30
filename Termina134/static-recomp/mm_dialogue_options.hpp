// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include "mm3d/hud_adjustments.h"
#include <atomic>

namespace saria::port {
// The launcher supplies options before the live session applies its authored
// profile. Publish both offsets together and reapply after each profile load.
// Description panes have their own authored poses and ignore these values.
struct DialogueOptions {
    static inline std::atomic<unsigned> clockSize{50};
    static inline std::atomic<unsigned> settings{100u|(20u<<8)};
    static void apply(){
        const auto packed=settings.load();
        MM3D::HudAdjustments::textbox_scale=(packed & 255)*.01f;
        MM3D::HudAdjustments::textbox_y=float(int(packed>>8)-20);
    }
    static void set(int percent,int offset){
        settings=unsigned(std::clamp(percent,80,110))|
            (unsigned(std::clamp(offset,-20,5)+20)<<8);
        apply();
    }
};
}
