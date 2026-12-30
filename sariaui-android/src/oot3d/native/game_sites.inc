// SPDX-License-Identifier: GPL-2.0-or-later
// Included alongside the corresponding Android gameplay service definitions.
// The original bytes remain in guest memory for data reads and site probes.
namespace OOT3D::NativePrototype {
GameServices PrepareGameServices(std::span<const std::uint8_t> text, bool lights) {
    using U = std::uint32_t;
    constexpr U start = saria::phone::base;
    auto read = [&](U addr) -> std::optional<U> {
        if (addr < start || std::uint64_t(addr - start) + 4 > text.size()) return {};
        U value;
        std::memcpy(&value, text.data() + (addr - start), sizeof(value));
        return value;
    };
    GameServices result;
    result.clock = DayNightCycle::Resolve(read);
    for (U pc = start; pc < start + text.size(); pc += 4) {
        const U word = *read(pc);
        auto select = [&](U op, const char* group) {
            if (op == word) return false;
            result.sites.push_back({pc,op,group});
            return true;
        };
        if (select(result.clock.Patch(pc,word), "DayNightCycle")) continue;
        if (select(StockFootShadow::Instruction(pc,word), "StockFootShadow")) continue;
        if (lights && select(FrameLights::Instruction(pc,word), "FrameLights")) continue;

        if (GraphicsMemory::Instruction(pc,word)!=word) {
            for (U i=0; i<GraphicsMemory::Sites.size(); ++i)
                if (pc==GraphicsMemory::Sites[i].pc) select(0xef000000 | (HeapSizeSVC+i), "GraphicsMemory");
            continue;
        }
        if (select(GraphicsAllocations::Instruction(pc,word), "GraphicsAllocations")) continue;
        if (select(HeapDiagnostics::Instruction(pc,word), "HeapDiagnostics")) continue;
        if (pc == Prices::TextSite.pc && word == Prices::TextSite.instruction) {
            select(0xef000000 | Prices::TextSVC, "Prices");
            continue;
        }
        // Only the original save/file-flow services belong to this image.
        // Never substitute instructions from a dynamically activated payload.
        if (pc >= 0x2e0000 && pc < 0x450000) {
            for (U i=0; i<Randomizer::Sites.size(); ++i) {
                const auto& site = Randomizer::Sites[i];
                if (pc==site.pc && word==site.instruction) {
                    select(0xef000000 | (Randomizer::FirstSVC + 6 + i), "SaveFlow");
                    break;
                }
            }
            if (!result.sites.empty() && result.sites.back().pc==pc) continue;
        }
        if (select(HDFont::Instruction(pc,word), "HDFont")) continue;
        if (select(MasterQuest::Instruction(pc,word), "MasterQuest")) continue;
        if (select(MinimapControl::Instruction(pc,word), "MinimapControl")) continue;
        if (select(FileSelectTiming::Instruction(pc,word), "FileSelectTiming")) continue;
        if (select(HeartPulse::Instruction(pc,word), "HeartPulse")) continue;
        if (select(BossChallenge::Instruction(pc,word), "BossChallenge")) continue;
        if (select(DeathMenu::Instruction(pc,word), "DeathMenu")) continue;
        if (select(FileSelect::Instruction(pc,word), "FileSelect")) continue;
        if (select(Ocarina::Instruction(pc,word), "Ocarina")) continue;
        if (select(PauseFramerate::Instruction(pc,word), "PauseFramerate")) continue;
        if (select(PauseDescription::Instruction(pc,word), "PauseDescription")) continue;
        if (select(PauseHeader::Instruction(pc,word), "PauseHeader")) continue;
        if (select(PauseMenu::Instruction(pc,word), "PauseMenu")) continue;
        if (select(OrbitCamera::Instruction(pc,word), "OrbitCamera")) continue;
        if (select(DialogueCamera::Instruction(pc,word), "DialogueCamera")) continue;
        if (select(Camera::Instruction(pc,word), "Camera")) continue;
        if (select(ScreenModels::Instruction(pc,word), "ScreenModels")) continue;
        if (select(ItemEquip::Instruction(pc,word), "ItemEquip")) continue;
        if (select(ItemUse::Instruction(pc,word), "ItemUse")) continue;
        if (select(Music::Instruction(pc,word), "Music")) continue;
        if (select(Rumble::Instruction(pc,word), "Rumble")) continue;
        if (select(Difficulty::Instruction(pc,word), "Difficulty")) continue;
        if (select(Prices::Instruction(pc,word), "Prices")) continue;
        if (select(Shops::Instruction(pc,word), "Shops")) continue;
        if (select(ActorDrawDistance::Instruction(pc,word), "ActorDrawDistance")) continue;
        if (select(SunReadbackProbe::Instruction(pc,word), "SunReadbackProbe")) continue;
        if (select(ArrowCycle::Instruction(pc,word), "ArrowCycle")) continue;
        if (select(RollDash::Instruction(pc,word), "RollDash")) continue;
        if (select(SwimBurst::Instruction(pc,word), "SwimBurst")) continue;
        if (select(QOL::Instruction(pc,word), "QOL")) continue;
        if (select(Interpolation::Pose::FishingFoliage::Instruction(pc,word), "Interpolation::Pose::FishingFoliage")) continue;
        if (select(Interpolation::Pose::Instruction(pc,word), "Interpolation::Pose")) continue;
        if (select(Interpolation::Instruction(pc,word), "Interpolation")) continue;
        if (select(DPad::Instruction(pc,word), "DPad")) continue;
        if (select(HUD::Instruction(pc,word), "HUD")) continue;
        if (select(TitleScreen::Instruction(pc,word), "TitleScreen")) continue;
    }
    return result;
}
}
