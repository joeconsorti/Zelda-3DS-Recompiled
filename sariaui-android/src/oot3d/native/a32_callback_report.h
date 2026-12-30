// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include <cstdio>
#include "oot3d/native/a32_module.h"

namespace OOT3D::NativePrototype {
struct CallbackField { Word base_reg, displacement, load_pc; };

// Trace one lexical predecessor path. Conditional branches fall through and
// predicated producers are labelled as such. The values read here are from the
// initial cartridge image; a store or another incoming edge may change them.
struct RegisterSourceStep {
    Word pc, base_reg, offset, condition;
    bool load;
};

template<class Read, class ReadInitial>
std::optional<CallbackField> WriteRegisterOrigin(std::FILE* file, Word base, std::size_t words,
        Word pc, Word reg, Read read, ReadInitial initial) {
    if (pc < base || (pc & 3) || (pc - base) / 4 >= words || reg >= 15) return {};
    std::vector<RegisterSourceStep> steps;
    std::optional<CallbackField> field;
    bool direct_field = true;
    std::optional<Word> value;
    Word guarded_edges = 0, at = pc;
    const char* boundary = "text start";
    while (at > base) {
        at -= 4;
        const auto word = read((at - base) / 4);
        const Word condition = word >> 28;
        if (IsDirectBranch(word)) {
            if (word & (1u << 24)) { boundary = "call"; break; }
            if (condition == 14) { boundary = "unconditional jump"; break; }
            ++guarded_edges;
            continue;
        }
        if (IsArmNop(word)) continue;
        if (const auto op = Decode(word)) {
            if ((op->opcode >= 8 && op->opcode <= 11) || op->rd != reg) continue;
            if ((op->opcode == 13 || op->opcode == 15) && op->immediate) {
                value = op->opcode == 13 ? op->operand : ~op->operand;
                boundary = condition == 14 ? "immediate" : "predicated immediate";
                break;
            }
            if (op->opcode == 13 && !op->immediate && !op->register_shift && !op->shift_count && !op->shift_kind) {
                reg = op->operand;
                steps.push_back({at,reg,0,condition,false});
            } else if (op->immediate && (op->opcode == 2 || op->opcode == 4)) {
                reg = op->rn;
                if (op->operand) direct_field = false;
                steps.push_back({at,reg,op->opcode == 4 ? op->operand : 0u-op->operand,condition,false});
            } else {
                boundary = "computed register value";
                break;
            }
        } else if (const auto mem = DecodeTransfer(word)) {
            const Word offset = mem->add ? mem->offset : 0u-mem->offset;
            if (mem->Loads() && (mem->rd == reg || (mem->slot == 9 && mem->rd + 1 == reg))) {
                if (mem->register_offset || mem->slot != 1) { boundary = "indexed or non-word load"; break; }
                const Word index = mem->pre_indexed ? offset : 0;
                if (direct_field && mem->rn != 15) field = CallbackField{mem->rn, index, at};
                direct_field = false;
                reg = mem->rn;
                steps.push_back({at,reg,index,condition,true});
            } else if (mem->write_back && mem->rn == reg) {
                if (mem->register_offset) { boundary = "indexed writeback"; break; }
                direct_field = false;
                steps.push_back({at,reg,offset,condition,false});
            } else continue;
        } else if (const auto block = DecodeBlockTransfer(word)) {
            if (block->ReturnsFromStack()) { boundary = "return"; break; }
            const Word bytes = 4 * std::popcount(block->registers);
            if (block->load && (block->registers & (1u << reg))) {
                direct_field = false;
                const Word first = block->up ? (block->pre ? 4u : 0u) : (block->pre ? 0u : 4u) - bytes;
                const Word index = first + 4 * std::popcount(block->registers & ((1u << reg)-1));
                reg = block->base;
                steps.push_back({at,reg,index,condition,true});
            } else if (block->write_back && block->base == reg) {
                direct_field = false;
                steps.push_back({at,reg,block->up ? bytes : 0u-bytes,condition,false});
            } else continue;
        } else if (const auto fp = DecodeVfpStack(word)) {
            if (fp->write_back && fp->base == reg) {
                steps.push_back({at,reg,fp->up ? 4*fp->count : 0u-4*fp->count,condition,false});
                direct_field = false;
            }
        } else if (!DecodeVfpMemoryTransfer(word) && !DecodeVfpArithmetic(word) && !DecodeVfpCompare(word)) {
            boundary = "control or untracked producer";
            break;
        }
        if (reg == 15) { value = at + 8; boundary = "PC-relative"; break; }
    }
    if (!file) return field;
    std::fprintf(file, "  origin candidate at %08x via %s %08x r%u; conditional fallthroughs %u\n",
                 pc, boundary, at, reg, guarded_edges);
    for (auto i = steps.rbegin(); i != steps.rend(); ++i) {
        if (value) *value += i->offset;
        std::fprintf(file, "    %08x %s r%u %+d cond %x", i->pc, i->load ? "load" : "address",
                     i->base_reg, std::bit_cast<std::int32_t>(i->offset), i->condition);
        if (value && i->load) {
            std::fprintf(file, " slot %08x", *value);
            value = (*value & 3) ? std::nullopt : initial(*value);
            if (!value) std::fputs(" unreadable in initial image", file);
        }
        if (value) std::fprintf(file, " initial %08x", *value);
        std::fputc('\n', file);
    }
    if (value) {
        const auto target = *value & ~1u;
        const bool inside = target >= base && (target-base)/4 < words;
        const char* kind = !inside ? "outside ARM text" : (*value & 1) ? "Thumb" :
                           (target & 3) ? "unaligned ARM" : "ARM";
        std::fprintf(file, "    candidate initial target %08x %s\n", *value, kind);
    }
    return field;
}

// Find the field without following or exposing live guest memory.
template<class Read>
inline std::optional<CallbackField> FindCallbackField(Word base, Word pc, Word reg, Read read) {
    if (pc < base) return {};
    return WriteRegisterOrigin(nullptr, base, (pc-base)/4 + 1, pc, reg, read,
                               [](Word) -> std::optional<Word> { return {}; });
}

template<class Read>
void WriteJumpTableOrigin(std::FILE* file, Word base, std::size_t words, Word pc, Read read) {
    if (pc < base || (pc & 3) || (pc-base)/4 >= words) return;
    const std::size_t index = (pc-base)/4;
    const Word dispatch = read(index), reg = dispatch & 15;
    if (!IsIndexedBranch(dispatch)) return;
    for (std::size_t i = index; i > 0;) {
        const Word word = read(--i);
        if (IsArmNop(word)) continue;
        if (const auto op = Decode(word)) {
            if (op->opcode == 10 && op->immediate && op->rn == reg && (word >> 28) == 14) {
                const auto count = op->operand;
                const auto available = words-index > 1 ? words-index-2 : 0;
                std::fprintf(file, "  table candidate at %08x index r%u compare %08x bound %u gap %zu\n",
                             pc, reg, base + 4 * Word(i), count, index-i-1);
                if (count > available)
                    std::fprintf(file, "    cases %zu through %u have no slot in text\n", available, count - 1);
                const auto present = std::min<std::size_t>(count, available);
                for (Word slot = 0; slot < present; ++slot) {
                    const Word target = read(index + 2 + slot);
                    std::fprintf(file, "    case %u slot %08x", slot, pc + 8 + 4 * slot);
                    if (target < base || (target-base)/4 >= words) std::fputs(" outside text", file);
                    else std::fprintf(file, " target %08x %s", target, target & 3 ? "unaligned ARM" : "ARM");
                    std::fputc('\n', file);
                }
                return;
            }
        }
        if (PreservesTableBound(word, reg)) continue;
        std::fprintf(file, "  index r%u or flags not traced across %08x\n", reg, base + 4 * Word(i));
        return;
    }
    std::fprintf(file, "  index r%u has no preceding compare before text start\n", reg);
}

// These are diagnostic leads only. An identical field offset in a different
// object does not establish the receiver type or justify admitting a target.
template<class Read, class Wanted, class Report>
inline void VisitCallbackStores(Word base, std::size_t words, Read read, bool frame_lights,
                                Wanted wanted, Report report) {
    for (std::size_t i = 0; i < words; ++i) {
        const Word word = read(i);
        if ((word & 0xff700000) != 0xe5000000) continue; // STR Rt,[Rn,#imm] without writeback
        const auto op = DecodeTransfer(word);
        if (!op) continue;
        const Word displacement = op->add ? op->offset : 0u - op->offset;
        if (!wanted(displacement)) continue;
        const Word pc = base + Word(4 * i);
        const auto target = StaticDispatchTarget(base, words, pc, 0xe12fff30 | op->rd, read, frame_lights);
        if (target) report(displacement, pc, target->address);
    }
}
} // namespace OOT3D::NativePrototype
