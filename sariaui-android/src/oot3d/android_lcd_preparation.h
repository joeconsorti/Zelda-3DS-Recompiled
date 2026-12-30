// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include <cstdint>

namespace OOT3D::Android {

// LCD resource work is needed by a real frame or a screenshot, not by every
// guest VBlank. A screenshot may need the hidden bottom screen independently
// of the presentation layout; do not redo the top preparation in that case.
class LcdPreparation {
public:
    void Begin(bool prepare_bottom) {
        wanted_bottom=prepare_bottom;
        prepared=bottom_ready=false;
    }
    void Ensure(bool extra_bottom,auto&& prepare,auto&& prepare_only_bottom) {
        if (!prepared) {
            bottom_ready=wanted_bottom || extra_bottom;
            prepare(bottom_ready);
            prepared=true;
        } else if (extra_bottom && !bottom_ready) {
            prepare_only_bottom();
            bottom_ready=true;
        }
    }
private:
    bool wanted_bottom=true;
    bool prepared{},bottom_ready{};
};

// The right LCD resolves to the left address if either right address is zero,
// exactly as LoadFBToScreenInfo does. Distinct stereo addresses stay distinct.
constexpr bool AliasesTopLeft(bool color_fill,bool second_buffer,
    std::uint32_t left_first,std::uint32_t left_second,
    std::uint32_t right_first,std::uint32_t right_second) {
    return color_fill || !right_first || !right_second ||
        (second_buffer ? left_second==right_second : left_first==right_first);
}
constexpr unsigned NativeLcdSource(unsigned requested,bool bottom_ready,bool right_aliases_left) {
    return (requested==2 && !bottom_ready) || (requested==1 && right_aliases_left) ? 0 : requested;
}

} // namespace OOT3D::Android
