// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include <array>
#include <atomic>
#include <cmath>
#include <optional>

#include "oot3d/input.h"

namespace OOT3D::AndroidPointer {
inline constexpr bool DefaultMenuTouch=true;
inline std::atomic<bool> menu_touch_enabled{DefaultMenuTouch};
inline std::atomic<bool> guest_pause_touch_ready{false};
enum class Menu { None, Ocarina, FileSelect, BossChallenge, Death, Pause, Save };
inline constexpr Menu ActiveMenu(bool enabled, bool settings_open, bool ocarina, bool file_select,
                                 bool boss, bool death, bool pause, bool save) {
    if (!enabled || settings_open) return Menu::None;
    if (ocarina) return Menu::Ocarina;
    if (file_select) return Menu::FileSelect;
    if (boss) return Menu::BossChallenge;
    if (death) return Menu::Death;
    return pause ? (save ? Menu::Save : Menu::Pause) : Menu::None;
}
enum class PausePage { None, Items, Gear };
inline constexpr PausePage TouchPausePage(Menu menu,bool items,bool gear) {
    return menu!=Menu::Pause || items==gear ? PausePage::None :
        (items ? PausePage::Items : PausePage::Gear);
}
inline constexpr bool HideMovePads(Menu menu,bool items,bool gear) {
    return TouchPausePage(menu,items,gear)!=PausePage::None;
}

using MenuPoint=std::array<unsigned,2>;
// One guest frame can span several of the 234 Hz HID samples. Preserve each
// contact and its release, even if Android delivers both equip taps in between.
class PauseTouch {
public:
    void Press(PausePage page, const std::array<float, 2>& mapped) {
        if (page == PausePage::None || !(mapped[0] >= 0.f && mapped[0] < 1.f &&
                                         mapped[1] >= 0.f && mapped[1] < 1.f)) {
            Cancel();
            return;
        }
        if (page != page_) Cancel();
        page_ = page;
        if (ignored_) return;
        const MenuPoint point{static_cast<unsigned>(mapped[0] * 320.f),
                              static_cast<unsigned>(mapped[1] * 240.f)};
        if (!held_) {
            if (count_ == contacts_.size()) {
                ignored_ = true;
                return;
            }
            contacts_[(head_ + count_) % contacts_.size()] = {point, point, FrameSamples, 0};
            ++count_;
            held_ = true;
            return;
        }
        auto& contact = contacts_[(head_ + count_ - 1) % contacts_.size()];
        if (contact.latest != point) {
            contact.latest = point;
            contact.end_samples = FrameSamples;
        }
    }

    bool Pending() const { return count_ || gap_ || ignored_; }
    PausePage HeldPage() const { return held_ || ignored_ ? page_ : PausePage::None; }

    void Release() {
        held_ = false;
        ignored_ = false;
    }

    void Cancel() {
        Release();
        page_ = PausePage::None;
        head_ = count_ = gap_ = 0;
    }

    std::optional<MenuPoint> Sample(PausePage page) {
        if (page == PausePage::None || page != page_) {
            Cancel();
            return {};
        }
        if (gap_) {
            --gap_;
            return {};
        }
        if (!count_) return {};
        auto& contact = contacts_[head_];
        if (contact.start_samples) {
            --contact.start_samples;
            if (contact.latest == contact.first && contact.end_samples) --contact.end_samples;
            return contact.first;
        }
        if (contact.end_samples || (held_ && count_ == 1)) {
            if (contact.end_samples) --contact.end_samples;
            return contact.latest;
        }
        head_ = (head_ + 1) % contacts_.size();
        --count_;
        gap_ = FrameSamples - 1; // This sample is already up.
        return {};
    }

private:
    static constexpr unsigned FrameSamples = 10;
    struct Contact {
        MenuPoint first, latest;
        unsigned start_samples, end_samples;
    };
    std::array<Contact, 8> contacts_{};
    PausePage page_ = PausePage::None;
    unsigned head_ = 0, count_ = 0, gap_ = 0;
    bool held_ = false, ignored_ = false;
};
inline constexpr std::optional<MenuPoint> GuestTouch(std::optional<MenuPoint> pointer,
        std::optional<unsigned> synthetic_tab,bool hidden_pointer) {
    if (synthetic_tab) return MenuPoint{*synthetic_tab,220};
    return hidden_pointer ? std::nullopt : pointer;
}
#if defined(ANDROID) && defined(ENABLE_OOT3D_PRESENTATION)
Menu CurrentMenu();
bool HideMovePadsForCurrentMenu();
std::optional<MenuPoint> SamplePauseTouch(bool guest_pause_active);
#endif
inline std::optional<std::array<float, 2>> TopMenuPoint(unsigned x, unsigned y, const auto& rect) {
    if (!rect.GetWidth() || !rect.GetHeight() || x < rect.left || x >= rect.right ||
        y < rect.top || y >= rect.bottom) return {};
    return std::array{float(x - rect.left) / rect.GetWidth(),
                      float(y - rect.top) / rect.GetHeight()};
}

}

namespace OOT3D::Android {

// MotionEvent values are passed by Kotlin along with view-normalized coordinates.
// Preserve coordinates outside the view during a drag, just as desktop does.
inline std::optional<PointerEvent> TranslatePointer(float x, float y, int action,
                                                    unsigned width, unsigned height) {
    if (action == 3) { // ACTION_CANCEL releases the held button without activating a widget.
        return PointerEvent{-1.f, -1.f, 0, false};
    }
    if (!width || !height || !std::isfinite(x) || !std::isfinite(y)) return std::nullopt;
    const float px = x * width;
    const float py = y * height;
    if (!std::isfinite(px) || !std::isfinite(py)) return std::nullopt;
    switch (action) {
    case 0: return PointerEvent{px, py, 0, true};   // ACTION_DOWN
    case 1: return PointerEvent{px, py, 0, false};  // ACTION_UP
    case 2: return PointerEvent{px, py, -1, false}; // ACTION_MOVE
    default: return std::nullopt; // Kotlin owns pointer ID tracking and multi-touch.
    }
}

} // namespace OOT3D::Android
