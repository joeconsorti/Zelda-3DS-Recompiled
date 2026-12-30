// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include <cstdio>
#include <cstdlib>
#include <map>
#include <string>
#include <string_view>
#include <unistd.h>
#include "oot3d/native/a32_callback_report.h"

namespace OOT3D::NativePrototype {

// Expose a unique, app-private file only after all sections and buffered writes finish.
template<class Write>
std::optional<std::string> WritePreparationReport(const std::string& directory, Write write) {
    if (directory.empty() || directory.front() != '/') return {};
    std::string path = directory + "/saria-aot-report-XXXXXX";
    const int fd = mkstemp(path.data());
    if (fd < 0) return {};
    if (auto* file = fdopen(fd, "w")) {
        write(file);
        const bool complete = std::fputs("\nEnd of preparation report.\n", file) >= 0 && !std::ferror(file);
        const bool closed = std::fclose(file) == 0;
        if (complete && closed) return path.substr(path.rfind('/') + 1);
    } else {
        close(fd);
    }
    unlink(path.c_str());
    return {};
}

// Record potential callback/vtable targets in the initial image, including tagged Thumb
// pointers. A pointer-shaped constant is evidence for investigation, never a dispatch permit.
template<class Visitor>
std::size_t VisitCodePointers(Word text_base, std::size_t text_bytes,
                              std::span<const std::uint8_t> bytes, Visitor visit) {
    std::size_t hits = 0;
    for (std::size_t i = 0; i + sizeof(Word) <= bytes.size(); i += sizeof(Word)) {
        Word value;
        std::memcpy(&value, bytes.data() + i, sizeof(value));
        const Word target = value & ~1u;
        if (target < text_base || target - text_base >= text_bytes || (!(value & 1) && (target & 3))) continue;
        visit(static_cast<Word>(i), target, (value & 1) != 0);
        ++hits;
    }
    return hits;
}

inline std::size_t WriteCodePointerSurvey(std::FILE* file, Word text_base, std::size_t text_bytes,
                                          Word segment_base, std::span<const std::uint8_t> bytes,
                                          std::vector<Word>* arm_entries = nullptr,
                                          std::vector<Word>* thumb_entries = nullptr) {
    return VisitCodePointers(text_base, text_bytes, bytes, [&](Word offset, Word target, bool thumb) {
        std::fprintf(file, "%08x %08x %s\n", segment_base + offset, target, thumb ? "Thumb" : "ARM");
        auto* entries = thumb ? thumb_entries : arm_entries;
        if (entries) entries->push_back(target);
    });
}

// An ARM ADR forms a potential code address even when the initialized image does
// not store the pointer. Use the same immediate decoder as the native emitter.
template<class Visitor>
std::size_t VisitArmAdrTargets(Word base, std::span<const std::uint8_t> text, Visitor visit) {
    std::size_t found = 0;
    const auto words = text.size() / sizeof(Word);
    for (std::size_t i = 0; i < words; ++i) {
        Word word;
        std::memcpy(&word, text.data() + sizeof(Word) * i, sizeof(word));
        const auto op = Decode(word);
        if (!op || !op->immediate || op->rn != 15 || op->set_flags ||
            (op->opcode != 2 && op->opcode != 4)) continue;
        const Word pc = base + static_cast<Word>(sizeof(Word) * i);
        const Word target = pc + 8 + (op->opcode == 4 ? op->operand : 0u - op->operand);
        if ((target & 3) || target < base || (target - base) / 4 >= words) continue;
        visit(pc, target);
        ++found;
    }
    return found;
}

inline std::size_t WriteCallbackPathSurvey(std::FILE* file, Word base, std::span<const std::uint8_t> text,
                                    bool lights, std::vector<Word>& entries) {
    std::sort(entries.begin(), entries.end());
    entries.erase(std::unique(entries.begin(), entries.end()), entries.end());
    const auto failures = Module::InspectCandidateEntries(base, text, lights, entries);
    std::fprintf(file, "\nCallback path survey: %zu distinct aligned ARM candidate entries, %zu findings.\n"
                 "Each root is treated as a possible call. Path reachability and object types are unverified.\n"
                 "PC | incoming PC | instruction | function entry | finding\n", entries.size(), failures.size());
    for (const auto& hit : failures) {
        if (hit.pc < base || (hit.pc & 3) || hit.pc - base >= text.size())
            std::fprintf(file, "%08x %08x -------- %08x %s\n", hit.pc, hit.from, hit.function_entry, hit.reason);
        else {
            Word word;
            std::memcpy(&word, text.data() + (hit.pc - base), sizeof(word));
            std::fprintf(file, "%08x %08x %08x %08x %s\n", hit.pc, hit.from, word, hit.function_entry, hit.reason);
        }
    }
    return failures.size();
}

// The gameplay compiler has no Thumb backend. Every halfword is independently
// considered as a possible entry. Report classified control transfers, including
// pairs whose second half can also be entered independently, without dumping text.
enum class ThumbForm : unsigned {
    Other, Branch, Conditional, Call, CallArm, BranchRegister, CallRegister, PopPc, WritePc,
    Supervisor, Breakpoint, Undefined, CallPrefix, CallSuffix, Count
};
struct ThumbFinding {
    ThumbForm form{};
    std::optional<Word> target;
};
inline ThumbFinding InspectThumbHalfword(Word pc, unsigned first, std::optional<unsigned> next) {
    const auto relative = [&](Word value, unsigned bits) {
        const Word sign = 1u << (bits - 1);
        return pc + 4 + (((value ^ sign) - sign) << 1);
    };
    if ((first & 0xf800) == 0xf000) {
        if (next && ((*next & 0xf800) == 0xf800 || (*next & 0xf801) == 0xe800)) {
            const Word dest = relative(((first & 2047) << 11) | (*next & 2047), 22);
            const bool arm = (*next & 0xf800) == 0xe800;
            return {arm ? ThumbForm::CallArm : ThumbForm::Call, arm ? dest & ~3u : dest};
        }
        return {ThumbForm::CallPrefix, {}};
    }
    if ((first & 0xf800) == 0xf800 || (first & 0xf801) == 0xe800) return {ThumbForm::CallSuffix, {}};
    if ((first & 0xf800) == 0xe000) return {ThumbForm::Branch, relative(first & 2047, 11)};
    if ((first & 0xf000) == 0xd000) {
        if ((first & 0xff00) == 0xdf00) return {ThumbForm::Supervisor, {}};
        if ((first & 0xff00) == 0xde00) return {ThumbForm::Undefined, {}};
        return {ThumbForm::Conditional, relative(first & 255, 8)};
    }
    if ((first & 0xff07) == 0x4700) return {(first & 128) ? ThumbForm::CallRegister : ThumbForm::BranchRegister, {}};
    if ((first & 0xff00) == 0xbd00) return {ThumbForm::PopPc, {}};
    if ((first & 0xff87) == 0x4487 || (first & 0xff87) == 0x4687) return {ThumbForm::WritePc, {}};
    if ((first & 0xff00) == 0xbe00) return {ThumbForm::Breakpoint, {}};
    return {ThumbForm::Other, {}};
}

struct ThumbSurveyCounts {
    std::size_t halfwords{}, candidate_entries{}, control_sites{};
};
inline ThumbSurveyCounts WriteThumbSurvey(std::FILE* file, Word base, std::span<const std::uint8_t> text,
                                          std::vector<Word>& entries) {
    ThumbSurveyCounts counts;
    if (text.empty() || (base & 1) || text.size() % 2 || std::uint64_t(base) + text.size() > (1ull << 32)) {
        std::fputs("\nThumb sweep unavailable: invalid text range.\n", file);
        return counts;
    }
    const auto in_text = [&](Word pc) { return pc >= base && !(pc & 1) && pc - base < text.size(); };
    std::sort(entries.begin(), entries.end());
    entries.erase(std::unique(entries.begin(),entries.end()), entries.end());
    const auto half = [&](std::size_t i) { return unsigned(text[i]) | (unsigned(text[i+1]) << 8); };
    constexpr std::array<std::string_view, static_cast<unsigned>(ThumbForm::Count)> names{
        "other halfword or data", "B", "B conditional", "BL", "BLX immediate to ARM", "BX register",
        "BLX register", "POP PC", "write PC", "SVC", "BKPT", "undefined encoding", "unpaired call prefix",
        "call suffix if entered alone"
    };
    std::array<std::size_t, names.size()> histogram{};
    std::fprintf(file, "\nWhole Thumb halfword inventory (independent of ARM reachability)\n"
                 "All halfword PCs from %08x through %08x inclusive, stride 2, lack a native Thumb backend.\n"
                 "Transfer-shaped words and tagged pointer destinations follow; their use as code is unverified.\n"
                 "PC | form ID | tagged root | optional target and range status\n",
                 base, base + static_cast<Word>(text.size()-2));
    auto root = std::lower_bound(entries.begin(), entries.end(), base);
    for (std::size_t i = 0; i < text.size(); i += 2) {
        const Word pc = base + static_cast<Word>(i);
        while (root != entries.end() && *root < pc) ++root;
        const bool tagged = root != entries.end() && *root == pc;
        const auto op = InspectThumbHalfword(pc, half(i), i + 2 < text.size() ? std::optional{half(i+2)} : std::nullopt);
        const auto form = static_cast<unsigned>(op.form);
        ++histogram[form];
        ++counts.halfwords;
        counts.candidate_entries += tagged;
        counts.control_sites += op.form != ThumbForm::Other;
        if (!tagged && op.form == ThumbForm::Other) continue;
        std::fprintf(file, "%08x %u %u", pc, form, unsigned(tagged));
        if (op.target) std::fprintf(file, " %08x %s", *op.target, in_text(*op.target) ? "in text" : "outside text");
        std::fputc('\n', file);
    }
    std::fputs("Thumb form IDs and counts\n", file);
    for (unsigned i = 0; i < names.size(); ++i) std::fprintf(file,"%u %zu %s\n",i,histogram[i],names[i].data());
    std::fprintf(file, "Thumb sweep complete: %zu halfword positions, %zu distinct tagged entries, "
                 "%zu control/exception encoding candidates.\n", counts.halfwords, counts.candidate_entries, counts.control_sites);
    return counts;
}

struct CpuSurveyCounts {
    std::size_t later{}, words{}, inventory{}, issue_sites{}, covered_words{};
};

template<class ReadInitial>
CpuSurveyCounts WriteCpuSurvey(std::FILE* file, Word base, std::span<const std::uint8_t> text,
                               bool lights, const std::vector<CoverageFailure>& failures,
                               ReadInitial initial) {
    CpuSurveyCounts counts;
    const auto words = text.size() / 4;
    const auto valid = [&](Word pc) { return pc >= base && !(pc & 3) && (pc - base) / 4 < words; };
    const auto read = [&](std::size_t i) {
        Word word;
        std::memcpy(&word, text.data() + 4 * i, sizeof(word));
        return word;
    };
    const auto nearby = [&](const char* label, Word pc) {
        if (!valid(pc)) return;
        const Word i = (pc - base) / 4, first = i - std::min(i, MaxDispatchSetup);
        std::fprintf(file, "  %s %08x (from %08x):", label, pc, base + 4 * first);
        for (Word j = first; j <= i; ++j) std::fprintf(file, " %08x", read(j));
        std::fputc('\n', file);
    };
    std::set<std::pair<Word, std::string_view>> confirmed;
    std::unordered_set<Word> fields, explained;
    std::map<Word, std::array<std::size_t, 2>> services;
    const auto explain = [&](Word pc, Word word) -> std::optional<CallbackField> {
        if (!IsIndexedBranch(word) && !IsRegisterBranch(word) && !IsLinkReturn(word) && !IsCreateThread(word)) return {};
        if (!explained.insert(pc).second) return {};
        if (IsIndexedBranch(word)) {
            WriteJumpTableOrigin(file, base, words, pc, read);
            return {};
        }
        const Word reg = IsLinkReturn(word) ? 14 : (IsCreateThread(word) ? 1 : word & 15);
        const auto field = WriteRegisterOrigin(file, base, words, pc, reg, read, initial);
        if (field) fields.insert(field->displacement);
        return field;
    };
    const auto site = [&](const CoverageFailure& failure, bool proven) {
        const Word pc = failure.pc;
        std::fprintf(file, "PC %08x from %08x", pc, failure.from);
        if (!valid(pc)) {
            std::fprintf(file, "  %s\n", failure.reason);
            return;
        }
        const Word word = read((pc - base) / 4);
        std::fprintf(file, " ARM %08x  %s\n", word, failure.reason);
        if ((word >> 28) != 15 && (word & 0x0f000000) == 0x0f000000)
            ++services[word & 0xffffff][proven ? 0 : 1];
        const auto origin = explain(pc, word);
        if (IsIndexedBranch(word)) {
            if (proven) nearby("Jump table dispatch at", pc);
            return;
        }
        if (!IsLinkReturn(word) && !IsRegisterBranch(word)) return;
        std::fprintf(file, "  function %08x caller %08x link origin %08x\n",
                     failure.function_entry, failure.caller, failure.link_origin);
        if (proven) {
            nearby("Branch at", pc);
            if (failure.caller != failure.function_entry) nearby("Caller at", failure.caller);
            if (IsLinkReturn(word)) {
                nearby("LR became unknown or path started at", failure.link_origin);
                if (failure.from != pc && failure.from != pc - 4) nearby("Incoming branch at", failure.from);
            }
        }
        if (!IsRegisterBranch(word)) return;
        std::fprintf(file, "  target register r%u\n", word & 15);
        const auto field = origin;
        if (!field) return;
        std::fprintf(file, "  callback loaded at %08x from r%u %+d bytes\n",
                     field->load_pc, field->base_reg, static_cast<std::int32_t>(field->displacement));
        if (!valid(failure.caller) || !valid(failure.function_entry) ||
            (failure.function_entry - base) / 4 + 1 >= words) return;
        const Word call = read((failure.caller - base) / 4);
        if ((call & 0x0f000000) != 0x0b000000 || BranchTarget(failure.caller, call) != failure.function_entry ||
            read((failure.function_entry - base) / 4 + 1) != (0xe1a00000u | (field->base_reg << 12))) return;
        if (auto receiver = ConstantBefore(base, words, failure.caller, 0, read, lights)) {
            const auto slot = receiver->address + field->displacement;
            std::fprintf(file, "  caller r0=%08x slot=%08x", receiver->address, slot);
            if (auto value = initial(slot)) std::fprintf(file, " initial=%08x", *value);
            std::fputc('\n', file);
        }
    };

    std::fprintf(file, "ARM text base %08x, %zu bytes\n\nConfirmed reachable blockers (%zu addresses)\n",
                 base, text.size(), failures.size());
    for (const auto& failure : failures) {
        confirmed.emplace(failure.pc, failure.reason);
        site(failure, true);
    }
    std::fputs("\nPossible blockers on paths traced past an earlier failure\n"
               "After a rejected unconditional transfer the next address starts an independent speculative region.\n", file);
    for (const auto& failure : Module::InspectPastFailures(base, text, lights)) {
        if (confirmed.contains({failure.pc, failure.reason})) continue;
        ++counts.later;
        site(failure, false);
    }
    std::fputs("\nSupervisor call ID | confirmed sites | possible later sites\n", file);
    for (const auto& [id, n] : services)
        std::fprintf(file, "SVC %06x %zu %zu\n", id, n[0], n[1]);

    std::fputs("\nWhole ARM text inventory, independent of reachability\n"
               "Includes embedded data and return sites whose callers may be valid. "
               "Finding rows include each local failure or required proof. OK ranges cover every other tested word.\n"
               "PC       ARM word ID [outgoing target] or OK first-PC last-PC inclusive (stride 4)\n", file);
    std::size_t after_issue = 0;
    const auto ok_range = [&](std::size_t first, std::size_t end) {
        if (first < end) std::fprintf(file, "OK %08x %08x\n", base + Word(first * 4), base + Word((end - 1) * 4));
    };
    std::map<std::string_view, std::pair<unsigned, std::size_t>> reasons;
    const bool complete = Module::SurveyText(base, text, lights,
        [&](Word pc, Word word, const char* reason, std::optional<Word> target) {
            const auto index = std::size_t((pc - base) / 4);
            if (index >= after_issue) {
                ok_range(after_issue, index);
                after_issue = index + 1;
                ++counts.issue_sites;
            }
            const auto [it, inserted] = reasons.try_emplace(reason, static_cast<unsigned>(reasons.size() + 1), 0);
            (void)inserted;
            ++it->second.second;
            ++counts.inventory;
            std::fprintf(file, "%08x %08x %u", pc, word, it->second.first);
            if (target) std::fprintf(file, " %08x", *target);
            std::fputc('\n', file);
            explain(pc, word);
        });
    if (complete) ok_range(after_issue, words);
    std::fputs("\nInventory issue IDs and occurrence counts\n", file);
    for (const auto& [reason, entry] : reasons)
        std::fprintf(file, "%u %zu %s\n", entry.first, entry.second, reason.data());
    counts.words = complete ? words : 0;
    counts.covered_words = counts.words - counts.issue_sites;
    std::fprintf(file, "ARM position accounting: %zu positions with findings + %zu positions without local findings = %zu tested.\n",
                 counts.issue_sites, counts.covered_words, counts.words);
    std::fprintf(file, "ARM scan %s: %zu aligned words inspected, %zu inventory rows, "
                 "%zu confirmed sites, %zu additional path candidates.\n",
                 complete ? "complete" : "incomplete (invalid text range)", counts.words,
                 counts.inventory, failures.size(), counts.later);
    if (!fields.empty()) {
        std::fputs("\nPossible callback stores sharing a reported field offset (receiver types unverified)\n", file);
        VisitCallbackStores(base, words, read, lights, [&](Word offset) { return fields.contains(offset); },
                            [&](Word offset, Word pc, Word target) {
            std::fprintf(file, "field %+d store %08x code %08x\n", static_cast<std::int32_t>(offset), pc, target);
        });
    }

    return counts;
}
} // namespace OOT3D::NativePrototype
