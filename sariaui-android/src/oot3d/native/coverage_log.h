// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include <algorithm>
#if defined(SARIA_GAME_RECOMP)
#if !defined(SARIA_AOT_ONLY) || defined(SARIA_COVERAGE_JIT) || defined(SARIA_ROM_SCAN)
#error Gameplay reporting must never enable a fallback CPU
#endif
#include "oot3d/native/game_sites.h"
#endif
#include <array>
#include <atomic>
#include <chrono>
#include <compare>
#include <utility>
#include <cstdint>
#include <cstdio>
#include <map>
#include <mutex>
#include <optional>
#include <string>
#include <vector>

namespace OOT3D::NativePrototype::CoverageLog {
using Word = std::uint32_t;
struct Row {
    std::string kind, reason;
    Word pc, word;
    std::optional<Word> target;
    auto operator<=>(const Row&) const = default;
};
// Keep the latest data address outside the row key: a walking pointer is one site.
struct MemoryFault {
    Word address, width;
    bool write;
    const char* reason;
};
struct Event {
    Row row;
    Word lr;
    std::uint64_t hits;
    std::optional<MemoryFault> fault;
};
inline std::mutex mutex;
inline std::map<Row, std::size_t> indices;
inline std::vector<Event> entries;
inline std::size_t latest{};
inline std::uint64_t hits{};
struct Counts {
    std::uint64_t aot{}, jit{}, linked{};
};
inline Counts session;
#ifdef SARIA_GAME_RECOMP
// Count actual scheduler selections separately from instructions. Reject any
// unrecognized backend before it runs, even if a future build includes one.
inline std::atomic<std::uint64_t> selections{}, rejected{}, slices{}, kernel_calls{};
inline std::atomic<std::uint64_t> shader_calls{}, shader_misses{};
inline std::atomic<Word> last_pc{}, last_service{};
inline std::atomic<std::uint64_t> run_ns{}, draw_ns{}, hw_vertices{}, sw_vertices{}, shader_reuses{};
inline std::atomic<std::uint64_t> effect_pipelines{},startup_vs{},startup_fs{},startup_gs{},startup_pl{};
inline std::atomic<std::uint64_t> runtime_vs{},runtime_fs{},runtime_gs{},runtime_pl{};
struct Measure {
    std::atomic<std::uint64_t>& total;
    std::chrono::steady_clock::time_point start=std::chrono::steady_clock::now();
    ~Measure() {
        auto elapsed=std::chrono::steady_clock::now()-start;
        total.fetch_add(std::chrono::duration_cast<std::chrono::nanoseconds>(elapsed).count(),
                        std::memory_order_relaxed);
    }
};
inline bool VerifyBackend(bool prepared) {
    (prepared ? selections : rejected).fetch_add(1, std::memory_order_relaxed);
    return prepared;
}
struct ServiceEntry {
    Word pc, opcode;
    std::string group;
    std::uint64_t calls{};
};
inline std::vector<ServiceEntry> services, alternate_services;
inline std::atomic<std::uint64_t> randomized_slots{};
inline void InstallServices(const GameServices& plan, const GameServices& alternate) {
    std::lock_guard lock(mutex);
    services.clear();
    for (const auto& site : plan.sites)
        services.push_back({site.pc, site.opcode, site.group});
    alternate_services.clear();
    for (const auto& site : alternate.sites)
        alternate_services.push_back({site.pc, site.opcode, site.group});
}
inline bool Service(Word pc, Word svc, bool randomized) {
    std::lock_guard lock(mutex);
    auto& table=randomized?alternate_services:services;
    auto it=std::lower_bound(table.begin(),table.end(),pc,
        [](const auto& entry,Word addr){return entry.pc<addr;});
    if (it==table.end() || it->pc!=pc || (it->opcode & 0xfffffff)!=(0xf000000 | svc))
        return false;
    ++it->calls;
    return true;
}
inline std::string ServiceSummary(const std::vector<ServiceEntry>& table) {
    std::map<std::string, std::uint64_t> groups;
    std::size_t used=0, calls=0;
    for (const auto& s : table) {
        if ((s.opcode & 0xf000000)!=0xf000000) continue;
        ++calls;
        used+=s.calls!=0;
        groups[s.group]+=s.calls;
    }
    std::string text = "SariaUI sites=" + std::to_string(table.size()) +
        "  services reached=" + std::to_string(used) + "/" + std::to_string(calls) +
        "  direct patches=" + std::to_string(table.size()-calls) + "\nService calls";
    for (const auto& [name, hits] : groups)
        text+=" " + name + "=" + std::to_string(hits);
    return text+"\n";
}
#endif
inline std::atomic<std::uint64_t> hardware_batches{}, software_batches{}, declined_batches{};

// Publish once per CPU scheduling interval, including early exits.
struct Batch : Counts {
    ~Batch() {
        if (!aot && !jit) return;
        std::lock_guard lock(mutex);
        session.aot += aot;
        session.jit += jit;
        session.linked += linked;
    }
};

using Clock = std::chrono::steady_clock;
struct FrameSample {
    Clock::time_point time;
    Counts totals;
    std::uint64_t presented{},generated{};
#ifdef SARIA_GAME_RECOMP
    std::uint64_t run{},draw{},hw{},sw{};
#endif
};
inline std::array<FrameSample, 31> frames{};
inline std::size_t frame_count{};

inline void GameFrame(Clock::time_point now = Clock::now(), std::uint64_t presented=0,
                      std::uint64_t generated=0) {
    std::lock_guard lock(mutex);
    auto& sample=frames[frame_count % frames.size()];
    sample = {now, session, presented, generated};
#ifdef SARIA_GAME_RECOMP
    sample.run=run_ns.load(std::memory_order_relaxed);
    sample.draw=draw_ns.load(std::memory_order_relaxed);
    sample.hw=hw_vertices.load(std::memory_order_relaxed);
    sample.sw=sw_vertices.load(std::memory_order_relaxed);
#endif
    ++frame_count;
}

inline std::string Split(Counts counts, bool full) {
    const auto total = counts.aot + counts.jit;
    if (!total) return "Waiting for CPU instructions";
    const double percent = 100.0 * counts.aot / total;
    char line[160];
    std::snprintf(line, sizeof(line), "AOT %.3f%% / JIT %.3f%%", percent, 100.0 - percent);
    if (counts.jit && counts.aot && (100.0 - percent) < 0.001)
        std::snprintf(line,sizeof(line),"AOT >99.999%% / JIT <0.001%%");
    if (!full) return line;
    return std::string(line) + "  AOT=" + std::to_string(counts.aot) +
           " JIT=" + std::to_string(counts.jit) + " total=" + std::to_string(total);
}

inline std::string preparation;
inline void Reset(std::string description = {}) {
    std::lock_guard lock(mutex);
    preparation = std::move(description);
    session = {};
#ifdef SARIA_GAME_RECOMP
    selections=0; rejected=0; slices=0; kernel_calls=0;
    alternate_services.clear(); randomized_slots=0;
    effect_pipelines=0; startup_vs=0; startup_fs=0; startup_gs=0; startup_pl=0;
    runtime_vs=0; runtime_fs=0; runtime_gs=0; runtime_pl=0;
    run_ns=0; draw_ns=0; hw_vertices=0; sw_vertices=0; shader_reuses=0;
    last_pc=0; last_service=0; shader_calls=0; shader_misses=0;
    services.clear();
#endif
    hardware_batches = 0;
    software_batches = 0;
    declined_batches = 0;
    frame_count = 0;
    indices.clear();
    entries.clear();
    latest = 0;
    hits = 0;
}
inline void Record(const char* kind, Word pc, Word word, std::optional<Word> target,
                   Word lr, const char* reason, std::optional<MemoryFault> fault = {}) {
    std::lock_guard lock(mutex);
    Row key{kind, reason, pc, word, target};
    const auto [it, fresh] = indices.try_emplace(key, entries.size());
    if (fresh) entries.push_back({std::move(key), lr, 0, {}});
    latest = it->second;
    entries[latest].lr = lr;
    entries[latest].fault = fault;
    ++entries[latest].hits;
    ++hits;
}
inline std::string Line(const Event& e) {
    char pc[96], target[20];
    std::snprintf(pc, sizeof(pc), "%s pc=%08x op=%08x lr=%08x", e.row.kind.c_str(),
                  e.row.pc, e.row.word, e.lr);
    if (e.row.target) std::snprintf(target, sizeof(target), " target=%08x", *e.row.target);
    char memory[112]{};
    if (e.fault) {
        const auto& f = *e.fault;
        std::snprintf(memory, sizeof(memory), " %s%u addr=%08x (%s)",
                      f.write ? "write" : "read", f.width * 8, f.address, f.reason);
    }
    return std::string(pc) + (e.row.target ? target : "") + memory + " " + e.row.reason +
           " hits=" + std::to_string(e.hits) + "\n";
}
inline std::string Snapshot(bool full) {
    std::vector<Event> copy;
    std::size_t total;
    std::uint64_t count;
    std::string prep;
    Counts totals, recent{};
    std::size_t intervals{};
    double mean_ms{};
#ifdef SARIA_GAME_RECOMP
    std::uint64_t presented{},generated{},run{},draw{},hw{},sw{};
#endif
    {
        std::lock_guard lock(mutex);
        total = entries.size();
        count = hits;
        if (full) prep = preparation;
#ifdef SARIA_GAME_RECOMP
        if (full) {
            prep+="\n"+ServiceSummary(services);
            prep+="Randomized guest instructions="+std::to_string(randomized_slots.load())+"\n";
            if (randomized_slots.load()) prep+="Randomized "+ServiceSummary(alternate_services);
        }
#endif
        totals = session;
        if (frame_count > 1) {
            intervals = std::min(frame_count - 1, frames.size() - 1);
            const auto& end = frames[(frame_count - 1) % frames.size()];
            const auto& start = frames[(frame_count - 1 - intervals) % frames.size()];
            recent = {end.totals.aot - start.totals.aot, end.totals.jit - start.totals.jit,
                      end.totals.linked - start.totals.linked};
#ifdef SARIA_GAME_RECOMP
            run=end.run-start.run;
            draw=end.draw-start.draw;
            hw=end.hw-start.hw;
            sw=end.sw-start.sw;
            if (end.presented>=start.presented && end.generated>=start.generated) {
                presented=end.presented-start.presented;
                generated=end.generated-start.generated;
            }
#endif
            mean_ms = std::chrono::duration<double, std::milli>(end.time - start.time).count() / intervals;
        }
        if (full) copy = entries;
        else if (total) copy.push_back(entries[latest]);
    }
    std::string out = full ? "Session guest instructions  " + Split(totals, true) + "\n" : "";
    if (mean_ms > 0) {
        char timing[96];
        std::snprintf(timing, sizeof(timing), "%.1f FPS  %.2f ms/frame", 1000.0 / mean_ms, mean_ms);
        if (full) out += "Last " + std::to_string(intervals) + " game frames  ";
        out += Split(recent, full) + "\n" + timing + "\n";
#ifdef SARIA_GAME_RECOMP
        const double seconds=mean_ms*intervals/1000.0;
        std::snprintf(timing,sizeof(timing),"Output %.1f FPS (%.1f interpolated/s)",
                      presented/seconds,generated/seconds);
        out+=std::string(timing)+"\n";
        if (full) {
            char stats[256];
            std::snprintf(stats,sizeof(stats),
                "Per game frame (wall time) ARM64 slices %.2f ms, draw submission %.2f ms "
                "(may overlap, excludes GPU execution timing)\n"
                "Vertex inputs/frame hardware %.0f software %.0f\n",
                double(run)/intervals/1e6,double(draw)/intervals/1e6,
                double(hw)/intervals,double(sw)/intervals);
            out+=stats;
        }
#endif
    } else if (!full) {
        out += Split(totals, false) + "\n";
    }
#ifdef SARIA_GAME_RECOMP
    if (totals.jit || rejected.load()) out.insert(0,"WARNING: unexpected CPU or JIT activity\n");
    if (full) {
        out += "Strict ARM64 guest CPU. JIT and interpreter fallback disabled.\n"
               "Counts guest instruction slots entered, including skipped predicates. "
               "Excludes host helpers, GPU and Android.\n";
        char evidence[280];
        std::snprintf(evidence,sizeof(evidence),
            "Scheduler AOT=%llu rejected=%llu  ARM64 runs=%llu  kernel calls=%llu  last PC=%08x SVC=%06x\n"
            "Prepared vertex shader lookups=%llu misses=%llu\n",
            static_cast<unsigned long long>(selections.load()),
            static_cast<unsigned long long>(rejected.load()),
            static_cast<unsigned long long>(slices.load()),
            static_cast<unsigned long long>(kernel_calls.load()),last_pc.load(),last_service.load(),
            static_cast<unsigned long long>(shader_calls.load()),
            static_cast<unsigned long long>(shader_misses.load()));
        out+=evidence;
        auto graphics=[&](const char* phase,auto vs,auto fs,auto gs,auto pipelines) {
            out+=std::string("Vulkan game ")+phase+" VS="+std::to_string(vs)+
                " FS="+std::to_string(fs)+" GS="+std::to_string(gs)+
                " pipelines="+std::to_string(pipelines)+"\n";
        };
        out+="Vulkan scene pipelines prepared="+std::to_string(effect_pipelines.load())+"/14\n";
        graphics("prepared",startup_vs.load(),startup_fs.load(),startup_gs.load(),startup_pl.load());
        graphics("first-use requests",runtime_vs.load(),runtime_fs.load(),runtime_gs.load(),runtime_pl.load());
        out+="Prepared shader binding reuses="+std::to_string(shader_reuses.load())+"\n";
    }
#endif
    if (full) {
        if (!prep.empty()) out += prep + "\n";
        out += "Linked ARM64 instructions (included in AOT) session=" + std::to_string(totals.linked) +
               " recent=" + std::to_string(recent.linked) + "\n";
        out += "Session vertex batch routing  hardware=" + std::to_string(hardware_batches.load()) +
               " software=" + std::to_string(software_batches.load()) +
               " (of which renderer declined=" + std::to_string(declined_batches.load()) + ")\n";
    }
#ifdef SARIA_GAME_RECOMP
    if (full || count) out += "Strict stops: " + std::to_string(count) + "\n";
#else
    out += "AOT coverage: " + std::to_string(total) + " distinct, " +
                      std::to_string(count) + " hits\n";
#endif
    for (const auto& e : copy) out += Line(e);
    return out;
}
} // namespace OOT3D::NativePrototype::CoverageLog
