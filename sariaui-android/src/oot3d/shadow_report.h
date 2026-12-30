// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include <array>
#include <atomic>
#include <cstdint>
#include <mutex>
#include <sstream>
#include <string>

namespace OOT3D::ShadowReport {

// Session-only A/B switch, never persisted and off for normal play.
inline std::atomic<bool> uncap_scenery{false};

struct Frame {
    std::uint64_t token{}, frame{}, revision{};
    unsigned scene{}, camera_samples{}, candidates{}, room{}, room_clears{};
    int yaw{}, light_x{}, light_z{};
    bool sky_light{},uncapped{};
    bool enabled{}, available{}, boundary{}, deferred{}, receiver{}, attachment{};
    bool native_mask{}, caster_target_matches{}, near_limited{}, far_limited{};
    unsigned opaque{}, examined{}, decoded{}, hashed{}, rejects{}, current{}, retained{}, eligible{};
    unsigned near_tris{}, far_tris{}, near_size{}, far_size{}, link_size{};
    unsigned decode_skipped{}, reserve_skipped{}, starved_carry{};
    unsigned replay_rows{}, replay_masks{}, replay_composites{};
};

class Recorder {
public:
    static constexpr unsigned Capacity=900;
    static constexpr unsigned MaxCaptureFrames=3600;

    std::uint64_t Active() const { return active.load(std::memory_order_relaxed); }

    void Start() {
        std::scoped_lock lock{mutex};
        count=0;
        snapshot.clear();
        active.store(++serial,std::memory_order_relaxed);
    }

    void Commit(const Frame& f) {
        if (!f.token || f.token!=Active()) return;
        std::scoped_lock lock{mutex};
        if (f.token!=Active()) return;
        frames[count++%Capacity]=f;
        if (count>=MaxCaptureFrames) active.store(0,std::memory_order_relaxed);
    }

    std::string StopAndSnapshot() {
        std::scoped_lock lock{mutex};
        // A stale previous frame from a stopped capture cannot enter a new one.
        active.store(0,std::memory_order_relaxed);
        if (!count) return {};
        if (!snapshot.empty()) return snapshot;
        std::ostringstream out;
        const auto first=count>Capacity ? count-Capacity : 0;
        out << "SariaUI shadow report v4\nLatest " << count-first
            << " native frames; older omitted=" << first << '\n'
            << "room=room number plus one (0 unknown); yaw=degrees; bytes=hashed geometry bytes.\n"
            << "Native/replay masks are scheduled render passes, not GPU readback. No paths or game files.\n"
            << "frame scene room camera yaw enabled available boundary deferred recv attachment mask "
               "candidates room_clears opaque examined decoded bytes rejects match current retained eligible "
               "near_tris far_tris near_cap far_cap link_px near_px far_px revision "
               "replay_rows replay_masks replay_composites sky_light light_x1000 light_z1000 "
               "decode_skipped reserve_skipped starved_carry uncapped\n";
        for (auto i=first;i<count;++i) {
            const auto& f=frames[i%Capacity];
            out << f.frame << ' ' << f.scene << ' ' << f.room << ' ' << f.camera_samples << ' '
                << f.yaw << ' ' << f.enabled << ' ' << f.available << ' ' << f.boundary << ' '
                << f.deferred << ' ' << f.receiver << ' ' << f.attachment << ' ' << f.native_mask << ' '
                << f.candidates << ' ' << f.room_clears << ' ' << f.opaque << ' ' << f.examined << ' '
                << f.decoded << ' ' << f.hashed << ' ' << f.rejects << ' ' << f.caster_target_matches << ' '
                << f.current << ' ' << f.retained << ' ' << f.eligible << ' ' << f.near_tris << ' '
                << f.far_tris << ' ' << f.near_limited << ' ' << f.far_limited << ' ' << f.link_size << ' '
                << f.near_size << ' ' << f.far_size << ' ' << f.revision << ' ' << f.replay_rows << ' '
                << f.replay_masks << ' ' << f.replay_composites << ' ' << f.sky_light << ' '
                << f.light_x << ' ' << f.light_z << ' ' << f.decode_skipped << ' '
                << f.reserve_skipped << ' ' << f.starved_carry << ' ' << f.uncapped << '\n';
        }
        snapshot=out.str();
        return snapshot;
    }

private:
    std::mutex mutex;
    std::atomic<std::uint64_t> active{};
    std::uint64_t serial{}, count{};
    std::string snapshot;
    std::array<Frame,Capacity> frames{};
};

inline Recorder recording;
} // namespace OOT3D::ShadowReport
