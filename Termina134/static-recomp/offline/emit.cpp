// SPDX-License-Identifier: GPL-2.0-or-later
// Host build tool. The Android library does not contain this code.
#include "../phone/native.hpp"
#ifdef TERMINA_BOOT
#include "../fresh_bindings.hpp"
#include "../display_start.hpp"
#endif
#ifdef SARIA_PORT
#include "../port/bindings.hpp"
#include "../port/plus_sites.hpp"
#endif
#include <algorithm>
#include <fstream>
#include <iostream>
#include <stdexcept>

using namespace saria;
using namespace saria::phone;

int main(int argc, char** argv) try {
    static_assert(std::endian::native==std::endian::little);
    if (argc!=2) throw std::runtime_error("expected text byte count");
    const auto size=std::stoul(argv[1]);
    if (!size || size%4 || size>0x900000) throw std::runtime_error("invalid input length");
    std::vector<U> input(size/4);
    std::ifstream text("text.bin",std::ios::binary);
    if (!text.read(reinterpret_cast<char*>(input.data()),size) || text.peek()!=EOF)
        throw std::runtime_error("short or oversized text");
    U literals{};
    GameOptions options{};
    options.flat_literal_count=&literals;
    options.flat_image=true;
#ifdef TERMINA_BOOT
    options.native_import=port::freshLookup;
    options.uniform_import=port::SetUniforms;
    options.native_site=port::freshSite;
    options.redirect_site=port::freshRedirect;
    port::nativeDisplay(input);
#endif
#ifdef SARIA_PORT
    options.native_import=port::lookup;
    options.uniform_import=port::SetUniforms;
    options.native_site=port::nativeSite;
    std::vector<GameSite> plus;
    for(U i=0;i<input.size();++i){
        const U pc=base+i*4;
        const U opcode=port::plusInstruction(pc,input[i]);
        if(opcode!=input[i])plus.push_back({pc,opcode,"SariaUI+"});
    }
    options.sites=plus;
#ifndef SARIA_VERIFY_VIEWS
    // Keep the game's display callbacks and double-buffer bookkeeping.
    // Vulkan owns the display, so omit hardware initialization, command
    // queue startup, the final command flush and the LCD buffer handoff.
    auto display=[&](U pc,U expected,U replacement){
        if(size!=3971496 || input[(pc-base)/4]!=expected)
            throw std::runtime_error("unrecognized display routine");
        input[(pc-base)/4]=replacement;
    };
    auto forward=[](U pc,U target){return 0xea000000u|((target-pc-8)/4);};
    // A Vulkan session has neither a hardware initialization flag nor
    // an interrupt queue address. Continue at callback registration.
    display(0x3125e0,0xeb03be48,forward(0x3125e0,0x3125f8));
    display(0x31264c,0xe3550000,forward(0x31264c,0x312c64));
    // Preserve the load of SL used by the common success epilogue.
    display(0x312c64,0xe59fa13c,0xe59fa13c);
    display(0x312c68,0xe3550000,forward(0x312c68,0x312f88));
    // The native object path stores poses and material overrides on
    // each mesh. Preserve the allocation for the game's visibility bits,
    // omitting the four arrays of offsets into obsolete command buffers.
    display(0x3fb068,0xe5940004,forward(0x3fb068,0x3fb1b0));
    display(0x3fb1b0,0xe5940068,0xe5940068);
    display(0x3fb1c0,0xe0860107,0xe1a08006); // mov r8, r6
    display(0x3fb1c4,0xe0800103,forward(0x3fb1c4,0x3fb1d0));
    display(0x3fb240,0xe5940488,forward(0x3fb240,0x3fb27c));
    display(0x31026c,0xebffc9ea,0xe320f000);
    display(0x3fd388,0xeb00615e,0xe320f000);
#endif
    // The original texture and material setup waits 100 us after each
    // command. The port resolves those resources synchronously from the
    // immutable pack. Keep display waits and unrelated delays intact.
    constexpr GameSite delays[]={
        {0x2d4ab0,0xe3a00064,"buffer delay length"},
        {0x2d4ac8,0xea00e6cd,"buffer delay tail"},
        {0x2ff9f8,0xe3a00064,"texture delay length"},
        {0x2ffa10,0xea003afb,"texture delay tail"},
        {0x320098,0xebffb959,"vertex buffer delay"},
        {0x320124,0xebffb936,"index buffer delay"},
        {0x320328,0xebffb8b5,"model texture delay"},
        {0x32b2f0,0xe3a00064,"texture delay length"},
        {0x32b308,0xeaff8cbd,"texture delay tail"},
        {0x348d78,0xebff1621,"material delay"},
        {0x348db0,0xebff1613,"material delay"},
        {0x348de8,0xebff1605,"material delay"},
        {0x348e20,0xebff15f7,"material delay"},
        {0x348e58,0xebff15e9,"material delay"},
        {0x348ed8,0xebff15c9,"material delay"},
        {0x4c0824,0xebf93776,"texture array delay"},
    };
    for(const auto& item:delays){
        if(size!=3971496 || input[(item.pc-base)/4]!=item.opcode)
            throw std::runtime_error("unrecognized texture delay");
        // Return zero from the texture tail, preserving the stack unwind.
        auto& op=input[(item.pc-base)/4];
        if(op==0xe3a00064)op=0xe3a00000;        // mov r0, #0
        else if(op>>24==0xea)op=0xe12fff1e;     // tail call becomes bx lr
        else op=0xe320f000;                     // ordinary call becomes nop
    }
    constexpr U material=0x452648;
    if(size!=3971496 || port::nativeSite(material,input[(material-base)/4])!=port::SelectMaterial)
        throw std::runtime_error("unrecognized material dispatch");
#endif
    auto code=compile_game(input,options);
#ifdef SARIA_PORT
    for(const auto& site:plus)
        if(code.offsets[(site.pc-base)/4]==~0u)throw std::runtime_error("uncompiled enhancement");
    std::cerr<<"Compiled "<<plus.size()<<" SariaUI+ sites\n";
    for (auto item:port::imports) {
        if (item.pc<base || item.pc>=base+size || (item.pc&3) ||
            code.offsets[(item.pc-base)/4]==~0u || port::lookup(item.pc)!=item.function)
            throw std::runtime_error("invalid platform binding");
    }
#endif
    if (code.offsets.front()==~0u) throw std::runtime_error("unsupported entry point");
    const auto linked=link_transfers(code,true);
    auto write=[](const char* path,const auto& words) {
        std::ofstream f(path,std::ios::binary);
        f.write(reinterpret_cast<const char*>(words.data()),words.size()*sizeof(U));
        f.close();
        if (!f) throw std::runtime_error("failed to write native module");
    };
    write("arm64.bin",code.words);
    write("entries.bin",code.offsets);
    std::cout<<"{\"input_words\":"<<input.size()<<",\"translated_slots\":"<<code.count
             <<",\"non_entries\":"<<input.size()-code.count<<",\"direct_transfers\":"<<linked
             <<",\"direct_literals\":"<<literals<<",\"native_bytes\":"<<code.words.size()*4<<"}\n";
    return 0;
} catch (const std::exception& e) {
    std::cerr<<e.what()<<'\n';
    return 1;
}
