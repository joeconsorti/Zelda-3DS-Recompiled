// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstdint>
#include <iomanip>
#include <mutex>
#include <sstream>
#include <string>
#include <vector>

namespace OOT3D::GrassMaterialReport {

struct Sample {
    std::uint64_t hash;
    unsigned width, height, slot, scene;
    std::string classification;
    unsigned observations = 0, underfoot = 0;
};

using Clock = std::chrono::steady_clock;
inline std::atomic<Clock::rep> deadline_ticks{0};
inline std::mutex mutex;
inline std::vector<Sample> samples;
inline bool started = false;
inline bool truncated = false;

inline bool Active() {
    auto deadline = deadline_ticks.load(std::memory_order_relaxed);
    if (!deadline) return false;
    if (Clock::now().time_since_epoch().count() < deadline) return true;
    deadline_ticks.compare_exchange_strong(deadline, 0, std::memory_order_relaxed);
    return false;
}

inline void Start() {
    std::lock_guard lock(mutex);
    samples.clear();
    started = true;
    truncated = false;
    const auto deadline = Clock::now() + std::chrono::seconds(15);
    deadline_ticks.store(deadline.time_since_epoch().count(), std::memory_order_relaxed);
}

inline void Observe(std::uint64_t hash, unsigned width, unsigned height, unsigned slot,
                    const char* classification, unsigned scene, bool underfoot = false) {
    if (!Active()) return;
    std::lock_guard lock(mutex);
    if (!deadline_ticks.load(std::memory_order_relaxed)) return;
    auto it = std::find_if(samples.begin(), samples.end(), [&](const Sample& entry) {
        return entry.hash == hash && entry.width == width && entry.height == height &&
               entry.slot == slot && entry.scene == scene && entry.classification == classification;
    });
    if (it == samples.end()) {
        constexpr std::size_t max_samples = 128;
        Sample entry{hash, width, height, slot, scene, classification};
        if (samples.size() < max_samples) {
            samples.push_back(entry);
            it = samples.end() - 1;
        } else {
            truncated = true;
            if (!underfoot) return;
            it = std::find_if(samples.begin(), samples.end(),
                              [](const Sample& row) { return row.underfoot == 0; });
            if (it == samples.end()) return;
            *it = entry;
        }
    }
    ++it->observations;
    if (underfoot) ++it->underfoot;
}

inline std::string StopAndSnapshot() {
    std::lock_guard lock(mutex);
    if (!started) return {};
    deadline_ticks.store(0, std::memory_order_relaxed);
    std::stable_sort(samples.begin(), samples.end(), [](const Sample& a, const Sample& b) {
        if (a.underfoot != b.underfoot) return a.underfoot > b.underfoot;
        return a.observations > b.observations;
    });
    std::ostringstream out;
    out << "SariaUI+ grass texture report\n"
           "Underfoot counts are observations of floor geometry beneath Link. "
           "Multiple texture slots can contribute to one floor.\n"
           "scene,hash,width,height,slot,classification,underfoot,observations\n";
    for (const auto& row : samples) {
        out << row.scene << ",0x" << std::hex << std::setw(16) << std::setfill('0') << row.hash
            << std::dec << ',' << row.width << ',' << row.height << ',' << row.slot << ','
            << row.classification << ',' << row.underfoot << ',' << row.observations << '\n';
    }
    if (samples.empty()) out << "No terrain samples captured.\n";
    if (truncated) out << "Material list reached its limit; underfoot samples were prioritized.\n";
    return out.str();
}

} // namespace OOT3D::GrassMaterialReport
