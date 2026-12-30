// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include <algorithm>
#include <array>
#include <optional>
#include <utility>
#include "oot3d/frame_lights.h"
#include "oot3d/native/a32_transfer.h"

namespace OOT3D::NativePrototype {
// Build 76's frame-light handler changes registers and at most two words.
// Check the entire write set before applying a change to the guest stack or light arena.
template<class Bus>
struct LightAccess {
    Bus& bus;
    std::array<std::pair<Word, Word>, 2> writes{};
    unsigned count{};
    bool valid = true;

    std::optional<Word> Read(Word address) {
        for (unsigned i = count; i > 0; --i)
            if (writes[i - 1].first == address) return writes[i - 1].second;
        Word value{};
        if (!bus.LoadWord(address, value)) return {};
        return value;
    }

    void Write(Word address, Word value) {
        if (count == writes.size() || !bus.CanStoreWord(address)) {
            valid = false;
            return;
        }
        writes[count++] = {address, value};
    }
};

template<unsigned Site, class Bus>
Word RunFrameLight(void* context, Word* registers) {
    auto& bus = *static_cast<Bus*>(context);
    LightAccess<Bus> access{bus};
    std::array<Word, 16> updated;
    std::copy_n(registers, updated.size(), updated.begin());
    FrameLights::Handle(access, updated, Site);
    if (!access.valid) return 0;
    // Guest mappings remain fixed for the duration of this call on the CPU thread.
    for (unsigned i = 0; i < access.count; ++i) {
        auto& [address, value] = access.writes[i];
        if (!bus.StoreWord(address, value)) return 0;
    }
    std::copy(updated.begin(), updated.end(), registers);
    return 1;
}

template<class Bus>
void BindFrameLights(NativeMemory& memory) {
    memory.frame_lights = {RunFrameLight<0, Bus>, RunFrameLight<1, Bus>};
}

inline std::optional<unsigned> FrameLightSite(bool enabled, Word pc, Word word) {
    if (!enabled || FrameLights::Instruction(pc, word) == word) return {};
    return pc == FrameLights::ResetPC ? 0u : 1u;
}

inline void EmitFrameLight(unsigned site, std::vector<Word>& code) {
    constexpr auto slot = offsetof(NativeMemory, frame_lights) / sizeof(void*);
    // Pass (context,registers) to the statically linked SariaUI handler.
    code.push_back(0xb40000c3); // cbz x3,failed
    code.push_back(0xf9400070 | ((slot + static_cast<Word>(site)) << 10));
    code.push_back(0xb4000090); // cbz x16,failed
    code.push_back(0xaa0003e1); // mov x1,x0
    code.push_back(0xf9400060); // ldr x0,[x3]
    code.push_back(0xd61f0200); // br x16
    code.push_back(0x52800000); // failed: mov w0,#0
    code.push_back(0xd65f03c0); // ret
}
} // namespace OOT3D::NativePrototype
