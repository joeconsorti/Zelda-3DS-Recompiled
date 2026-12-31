// SPDX-License-Identifier: GPL-2.0-or-later
// Modified for Zelda 3DS Recompiled relative to SariaUI-v1.0.0. Project revision 2026-12-30.
#pragma once
#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <cstdint>
#include <span>
#include <optional>
namespace OOT3D::Interpolation {
inline std::atomic<int> target_fps{60};
inline std::atomic<bool> match_refresh_rate{false};
inline std::atomic<float> display_refresh_rate{60};
enum class MenuPage { None, Items, Gear, Map, FileSelect, NameEntry, Save, Death };
inline std::atomic<MenuPage> menu_page{MenuPage::None};
inline constexpr unsigned MaxRateSamples=4;
inline int TargetFPS() {
    const float rate=match_refresh_rate.load()?display_refresh_rate.load():float(target_fps.load());
    return std::isfinite(rate)?std::clamp(int(std::lround(rate)),30,120):60;
}
constexpr int SourceFPS(MenuPage page) { return page==MenuPage::None ? 30 : 60; }
inline int PresentationFPS(MenuPage page, bool vsync) {
    int fps=TargetFPS();
    const float refresh=display_refresh_rate.load();
    if(vsync && std::isfinite(refresh))
        fps=std::min(fps,std::clamp(int(std::lround(refresh)),30,120));
    return std::max(fps,SourceFPS(page));
}
#ifdef ANDROID
// Keep the stored user ceiling a hard cap. Display matching cannot turn a
// 60 FPS setting into a forced 120 FPS workload on a high-refresh panel.
inline int AndroidCeilingFPS(MenuPage page, bool vsync) {
    int fps=std::clamp(target_fps.load(std::memory_order_relaxed),30,120);
    const float refresh=display_refresh_rate.load(std::memory_order_relaxed);
    if ((vsync || match_refresh_rate.load(std::memory_order_relaxed)) &&
        std::isfinite(refresh) && refresh>0.f)
        fps=std::min(fps,std::clamp(int(std::lround(refresh)),30,120));
    return std::max(fps,SourceFPS(page)); // Never cut native game/menu ticks.
}
inline std::atomic<bool> adaptive_frame_caps{true};
inline std::atomic<int> android_budget_fps{};
inline std::atomic<unsigned> android_budget_discontinuity{};
inline int AndroidBudgetFPS(MenuPage page,bool vsync) {
    const int max=AndroidCeilingFPS(page,vsync),source=SourceFPS(page);
    const int budget=android_budget_fps.load(std::memory_order_relaxed);
    if (budget) return std::clamp(budget,source,max);
    return adaptive_frame_caps.load(std::memory_order_relaxed) ? std::min(max,std::max(source,60)) : source;
}
inline bool AndroidReplayBudgetAvailable(bool vsync) {
    const auto page=menu_page.load(std::memory_order_relaxed);
    return AndroidBudgetFPS(page,vsync)>SourceFPS(page);
}
#endif

// Reduce optional render passes before they can perpetuate a slow guest
// clock. This doesn't alter emulated time, the game's update cadence or the
// core limiter. Queue pressure is from nonblocking optional-slot requests.
class CeilingGovernor {
public:
    void Reset() {*this={};}
    void ResetObservation() {observed_=false;good_=0;}
    int Observe(std::int64_t wall,std::int64_t guest,int ceiling,int source,
                std::uint64_t attempts,std::uint64_t dropped) {
        if (source_!=source || ceiling_!=ceiling || !rate_) {
            source_=source;ceiling_=ceiling;
            blocked_high_=0;retry_delay_=0;retry_after_=0;
            rate_=std::min(ceiling,std::max(source,60));
            ResetWindow(wall,guest,attempts,dropped);
            return rate_;
        }
        const auto elapsed=wall-wall_;
        if (!observed_ || elapsed<=0 || elapsed>2000000 || guest<guest_ ||
            attempts<attempts_ || dropped<dropped_) {
            ResetWindow(wall,guest,attempts,dropped);
            return rate_;
        }
        if (elapsed<500000) return rate_;
        const auto emulated=guest-guest_;
        const auto tried=attempts-attempts_,missed=dropped-dropped_;
        if (emulated*100<elapsed*96 || (tried>=5 && missed*5>tried)) {
            const int step=emulated*100<elapsed*85 ? 30 : 15;
            if (rate_>source) {
                const int rejected=rate_;
                rate_=std::max(source,rate_-step);
                // Let the stable tier breathe. Repeatedly failing a 105 FPS
                // probe from a viable 90 backs off progressively (4–32 s).
                if (rejected==blocked_high_) retry_delay_=std::min(32000000,2*retry_delay_);
                else {blocked_high_=rejected;retry_delay_=4000000;}
                retry_after_=wall+retry_delay_;
            }
            good_=0;
        } else if (emulated*100>=elapsed*98 && (!tried || missed*20<=tried)) {
            const auto next=std::min(ceiling,rate_+15);
            if (next>=blocked_high_ && wall<retry_after_) good_=0;
            else if (++good_>=4) {rate_=next;good_=0;}
        } else good_=0;
        SaveWindow(wall,guest,attempts,dropped);
        return rate_;
    }
private:
    void ResetWindow(std::int64_t wall,std::int64_t guest,std::uint64_t a,std::uint64_t d) {
        good_=0;SaveWindow(wall,guest,a,d);
    }
    void SaveWindow(std::int64_t wall,std::int64_t guest,std::uint64_t a,std::uint64_t d) {
        wall_=wall;guest_=guest;attempts_=a;dropped_=d;observed_=true;
    }
    std::int64_t wall_{},guest_{};
    std::uint64_t attempts_{},dropped_{};
    int rate_{},source_{},ceiling_{},blocked_high_{},retry_delay_{};
    std::int64_t retry_after_{};
    unsigned good_{};
    bool observed_{};
};

// With stepped caps disabled, measure complete native intervals at the selected
// ceiling. Guest timestamps exclude host stalls. Four-frame windows keep a
// late vblank followed by an early one from unnecessarily cutting interpolation.
class NativeSpeedGovernor {
public:
    void Reset() { *this = {}; }

    int Observe(std::uint64_t tick, std::int64_t wall, std::int64_t guest,
                int ceiling, int source, std::uint64_t attempts) {
        const auto period = 1'000'000 / source;
        const auto elapsed = wall - wall_;
        const auto emulated = guest - guest_;
        if (source_ == source && ceiling_ == ceiling && tick_ == tick) return Budget();
        if (source_ != source || ceiling_ != ceiling || tick != tick_ + 1 ||
            guest < 0 || elapsed <= 0 || elapsed > 2'000'000 || attempts < attempts_ ||
            emulated < period * 3 / 4 || emulated > period * 3 / 2) {
            Reset();
            source_ = source;
            ceiling_ = ceiling;
            rate_ = last_on_time_rate_ = source;
        } else {
            const unsigned extras = static_cast<unsigned>(std::min<std::uint64_t>(
                attempts - attempts_, MaxRateSamples - 1));
            wall_window_ += elapsed;
            guest_window_ += emulated;
            extra_samples_ += extras;
            if (extras && elapsed - emulated > std::max<std::int64_t>(100, emulated / 250))
                ++late_samples_;
            ++samples_;
            const auto lag = wall_window_ - guest_window_;
            if (elapsed - emulated >= period || lag >= period) {
                rate_ = last_on_time_rate_ = source;
                stable_time_ = 0;
                cold_ = false;
                if (extras) BackOff(wall);
                ClearWindow();
            } else if (samples_ >= (cold_ ? 2u : 4u)) {
                if (lag > std::max<std::int64_t>(400, guest_window_ / 250)) {
                    double affordable = rate_ * guest_window_ / wall_window_;
                    if (late_samples_) {
                        affordable = std::min(affordable, source * (1.0 +
                            double(extra_samples_ - late_samples_) / samples_));
                        if (last_on_time_rate_ < rate_)
                            affordable = std::max(affordable, last_on_time_rate_);
                    }
                    rate_ = std::max<double>(source, std::min(rate_ - 1., affordable));
                    stable_time_ = 0;
                    if (late_samples_) BackOff(wall);
                } else {
                    const auto previous_stable = stable_time_;
                    last_on_time_rate_ = rate_;
                    stable_time_ += guest_window_;
                    if (cold_) {
                        rate_ = ceiling;
                    } else if (wall >= retry_after_) {
                        const auto settling = 6LL * period;
                        const auto probe_time = std::max<std::int64_t>(0, stable_time_ - settling) -
                            std::max<std::int64_t>(0, previous_stable - settling);
                        rate_ = std::min<double>(ceiling,
                            rate_ + double(ceiling - source) * probe_time / 1'000'000.);
                    }
                    if (rate_ == ceiling && stable_time_ >= 1'000'000) {
                        previous_fallback_ = 0;
                        retry_delay_ = retry_after_ = 0;
                    }
                }
                cold_ = false;
                ClearWindow();
            }
        }
        tick_ = tick;
        wall_ = wall;
        guest_ = guest;
        attempts_ = attempts;
        return Budget();
    }

private:
    int Budget() const { return std::clamp(int(std::lround(rate_)), source_, ceiling_); }
    void BackOff(std::int64_t wall) {
        const bool repeated = std::abs(rate_ - previous_fallback_) <= source_ / 4.;
        retry_delay_ = repeated ? std::min<std::int64_t>(4'000'000, 2 * retry_delay_) : 250'000;
        previous_fallback_ = rate_;
        retry_after_ = wall + retry_delay_;
    }
    void ClearWindow() {
        wall_window_ = guest_window_ = 0;
        samples_ = extra_samples_ = late_samples_ = 0;
    }
    std::uint64_t tick_{}, attempts_{};
    std::int64_t wall_{}, guest_{}, wall_window_{}, guest_window_{}, stable_time_{};
    std::int64_t retry_delay_{}, retry_after_{};
    unsigned samples_{}, extra_samples_{}, late_samples_{};
    int source_{}, ceiling_{};
    double rate_{}, last_on_time_rate_{}, previous_fallback_{};
    bool cold_{true};
};

// Scoped to the renderer thread. Native hooks and existing 60 Hz tests retain
// their half-frame default; replay histories sample the requested phase.
inline thread_local float sample_fraction=.5f;
template<class T> inline auto SampleMix(const T& before,const T& after) {
    return before+(after-before)*sample_fraction;
}
struct RatePlan {
    std::array<float,MaxRateSamples> phases{};
    unsigned count{},sample_slots{};
    int fps=60, source_fps=30;
};
inline int SubmittedPacingRate(const RatePlan& plan, unsigned dropped) {
    if (!dropped) return plan.fps;
    const unsigned delivered = plan.count - std::min(dropped, plan.count);
    return std::min(plan.fps, plan.source_fps * int(std::max(1u, delivered)));
}
class RateClock {
    std::uint64_t last=~std::uint64_t{};
    int rate{};
    bool native_priority{};
    unsigned remainder{};
    RatePlan plan;
public:
    void Reset(){last=~std::uint64_t{};rate=0;remainder=0;plan={};}
    const RatePlan& Next(std::uint64_t frame,int requested,int source_fps=30,bool native_last=false) {
        requested=std::clamp(requested,source_fps,120);
        if(last==frame && rate==requested && plan.source_fps==source_fps && native_priority==native_last)return plan;
        if(plan.source_fps!=source_fps || rate!=requested || frame!=last+1 || native_priority!=native_last)remainder=0;
        plan={};plan.fps=requested;plan.source_fps=source_fps;
        plan.sample_slots=(requested+source_fps-1)/source_fps;
        // Exact integer phase accumulator avoids drift at 59, 75, 119 Hz.
        for(unsigned tick=source_fps-remainder;tick<=unsigned(requested);tick+=source_fps)
            plan.phases[plan.count++]=float(tick)/requested;
        remainder=(remainder+requested)%source_fps;
        for(unsigned i=plan.count;i<plan.sample_slots;++i)plan.phases[i]=1;
        // Preserve the total number of output opportunities but never make
        // a synthetic sample the one blocking presentation is required to keep.
        if (native_last && plan.count) plan.phases[plan.count-1]=1.f;
        last=frame;rate=requested;native_priority=native_last;return plan;
    }
};
}

namespace OOT3D::Interpolation {
inline std::atomic<unsigned> skipped_present_samples{};
inline bool CanBorrowIntermediate(unsigned ready_frames) {return ready_frames>=2;}
enum class NativeReserve { None, ReadyFence, ReturnedSlot };

template <class IsReady>
std::optional<unsigned> ReadyFrameIndex(unsigned returned, NativeReserve policy, IsReady is_ready) {
    const unsigned required_slots = policy == NativeReserve::None ? 1u : 2u;
    if (returned < required_slots) return std::nullopt;
    // A returned frame is no longer retained or in the presenter queue. Its
    // fence may still be pending. On Android reserve this slot for the native
    // acquisition (which can wait) while giving an already ready slot to the
    // optional intermediate (which must never wait).
    const unsigned required_ready = policy == NativeReserve::ReadyFence ? 2u : 1u;
    std::optional<unsigned> first;
    unsigned count = 0;
    for (unsigned i = 0; i < returned; ++i) {
        if (!is_ready(i)) continue;
        if (!first) first = i;
        if (++count == required_ready) return first;
    }
    return std::nullopt;
}
inline std::optional<unsigned> ReadyFrameIndex(std::span<const bool> ready, bool reserve_native) {
    return ReadyFrameIndex(static_cast<unsigned>(ready.size()),
        reserve_native ? NativeReserve::ReadyFence : NativeReserve::None,
        [&](unsigned i) { return ready[i]; });
}
inline bool NeedsSoftwarePacing(bool vsync,int fps,float display_hz) {
    // FIFO already clocks a display-matched stream. A second host timer can
    // miss the next vblank and accidentally divide the presentation rate.
    return !vsync || !std::isfinite(display_hz) || fps<int(std::lround(display_hz));
}
}
