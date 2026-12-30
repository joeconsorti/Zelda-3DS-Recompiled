// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include <algorithm>
#include <array>
#include <optional>

namespace OOT3D::PausePrompts {
enum class Page { Items, Gear, Map };

// Output coordinates relative to the active game viewport, in units of 1/240
// of its height. Map uses this same bottom-left origin as the inventory.
struct PauseTabs {
    static constexpr std::array order{Page::Gear, Page::Items, Page::Map};
    static constexpr float rail = 152, top = 214, bottom = 240;
    // Leave room for the southernmost cursor and the world label.
    // The parchment reaches y=240 on the authored canvas. On a
    // narrow screen it shrinks about y=120. Keep its lower edge at
    // least two units behind the footer, even if that means lowering it.
    static constexpr float mapRise(float width){
        float fit=std::clamp(width/(240.f*16/9),.75f,1.f);
        return std::min(16.f,120.f-96.f/fit);
    }
    bool map_allowed;

    constexpr unsigned count() const { return map_allowed ? 3 : 2; }
    constexpr float edge(unsigned i) const { return rail * i / count(); }

    constexpr std::optional<Page> hit(float x, float y) const {
        if (!(x >= 0 && x < rail && y >= top && y < bottom)) return {};
        for (unsigned i = 0; i < count(); ++i)
            if (x < edge(i + 1)) return order[i];
        return {};
    }

    constexpr Page step(Page from, int direction) const {
        for (unsigned i = 0; i < count(); ++i) {
            if (order[i] != from) continue;
            if (direction < 0 && i > 0) return order[i - 1];
            if (direction > 0 && i + 1 < count()) return order[i + 1];
        }
        return from;
    }
};
} // namespace OOT3D::PausePrompts
