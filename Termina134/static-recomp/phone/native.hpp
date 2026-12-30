// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include "../runtime.hpp"
#include <vector>
#include <span>
namespace saria::phone {
constexpr U base=0x100000;
struct Module {
    std::vector<U> words,offsets;
    U count{};
};
Module compile(std::span<const U> text,std::span<const U> roots);
// Sorted service replacements resolved against a verified input image.
struct GameSite {
    U pc, opcode;
    const char* group;
};
struct GameGap { U begin, end; }; // non-code intervals between immutable segments
struct GameOptions {
    U (*ticks)(U){};
    U (*hook)(U,U){};
    bool direct_reads{};
    std::span<const GameSite> sites{};
    std::span<const GameGap> gaps{};
    // Only offline builds guarantee that the full original text is present
    // at the beginning of a contiguous, writable allocation for every call.
    U* flat_literal_count{};
    U (*native_import)(U){};
    // A named host call that resumes at the following instruction.
    U (*native_site)(U,U){};
    // Offline entry uses a single unit per slot and keeps the RAM base in x23.
    bool flat_image{};
    // Optional synchronous import taking row, row count and RAM address.
    U uniform_import{};
    // A single displaced call may require a checked continuation, e.g. a
    // camera wall query and then the normal retail view constructor.
    bool (*redirect_site)(U){};
};
// Translate the complete ARM text in address order, without a function list.
// Non-instruction literals and unsupported encodings have no entry point.
Module compile_game(std::span<const U> text,GameOptions options={});
// Apply only to compiler output or an authenticated cache, before mapping RX.
U link_transfers(Module& image, bool flat=false);
std::vector<U> profile(std::span<const U> text);
enum Helper : U {
    branch, trap, service, shift_flags, alu_shift, multi, load_store, swap_ex,
    coprocessor, fp_mem, fp_binary, fp_unary, fp_compare, fp_move, status_reg,
    mul_long, dsp, fence, reject, host_call, uniform_copy=32
};
extern "C" Status phone_helper(Context*,U,U,U);
extern "C" Status phone_enter(Context*,const U*,const U*,U,U);
}
