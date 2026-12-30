// SPDX-License-Identifier: GPL-2.0-or-later
// Build a second, immutable program from the exact same US Rev 1 text and
// the Android app's bundled runtime. No code comes from a seed or a save.
// Only the two bundled text sections are added. Mutable tables, messages,
// overrides, player data and the space between sections have no entries.
namespace OOT3D::NativePrototype {
std::vector<std::uint32_t> PrepareRandomizerText(std::span<const std::uint8_t> text,
                                                GameServices& plan) {
    using U = std::uint32_t;
    using namespace Randomizer;
    constexpr U start = saria::phone::base;
    constexpr U guest_end = GuestBase+0x32530;
    constexpr U reward = 0x900000, reward_end = reward+4288;
    const auto& data=Data();
    if (data.Find("__text_end").address!=guest_end || data.reward_base!=reward ||
        data.bytes.size()<0x32530 || data.rewards.size()<4288 ||
        text.size()!=3971496 || CodePatches().size()!=653)
        throw std::runtime_error("Unexpected bundled randomizer version");
    std::vector<U> program((reward_end-start)/4,~0u);
    std::memcpy(program.data(),text.data(),text.size());
    std::memcpy(&program[(GuestBase-start)/4],data.bytes.data(),guest_end-GuestBase);
    std::memcpy(&program[(reward-start)/4],data.rewards.data(),reward_end-reward);
    plan.gaps={{start+static_cast<U>(text.size()),GuestBase},{guest_end,reward}};
    const auto& patches=CodePatches();
    for (auto [pc,word]:patches) {
        if (!pc && word==0xe320f000) continue; // disabled sword-trail patch in US metadata
        if (pc<start || (pc&3) || pc-start>=text.size())
            throw std::runtime_error("Invalid bundled code patch");
        program[(pc-start)/4]=word;
    }
    // Preserve the original priority for stock price and movement sites
    // replaced by the randomizer. The save bridge is common to both images.
    std::erase_if(plan.sites,[&](const auto& site){return patches.contains(site.pc);});
    for (const auto& hook:data.reward_hooks) {
        if (hook.address<GuestBase || hook.address>=guest_end || hook.target<reward ||
            hook.target>=reward_end || ((hook.address | hook.target)&3) ||
            program[(hook.address-start)/4]!=hook.instruction)
            throw std::runtime_error("Invalid bundled reward hook");
        program[(hook.address-start)/4]=0xea000000|(((hook.target-hook.address-8)>>2)&0xffffff);
    }
    auto service=[&](U pc,U original,U index) {
        if ((pc&3) || pc<start || pc>=guest_end || program[(pc-start)/4]!=original)
            throw std::runtime_error("Invalid bundled game service");
        plan.sites.push_back({pc,0xef000000 | (Randomizer::FirstSVC+index),"Randomizer"});
    };
    service(ResourceResultSite.pc,ResourceResultSite.instruction,12);
    service(ObjectArchiveSite.pc,ObjectArchiveSite.instruction,13);
    service(data.Find("ItemTable_CallEffect").address,0xe1a03000,14);
    service(data.Find("EnLinkPuppet_Draw").address+0x1d8,0xe3a02000,15);
    for (U pc=GuestBase;pc<guest_end;pc+=4) {
        const U word=program[(pc-start)/4];
        const U index=word-(0xef000000 | Randomizer::FirstSVC);
        if ((index>=1 && index<=5) || index==11) service(pc,word,index);
    }
    std::sort(plan.sites.begin(),plan.sites.end(),[](const auto& a,const auto& b){return a.pc<b.pc;});
    return program;
}
}
