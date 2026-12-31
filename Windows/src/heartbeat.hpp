// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#ifdef TERMINA_BOOT
#include "mm_timing.hpp"
#endif

// Python takes snapshots on a background thread while play() is running.
// Never dereference the live session or call into the driver from that thread.
namespace {
struct Heartbeat {
    std::atomic<const char*> stage{"loading"};
    std::atomic<Device::Step> step{Device::Step::Waiting};
    std::atomic<U> frames{}, draws{}, renders{}, vendor{}, device{}, driver{}, width{}, height{};
    std::atomic<ULONGLONG> pump{}, lastFrame{};
    std::atomic<bool> controller{}, minimized{}, focused{}, sound{};
    std::atomic<const char*> compiling{"idle"};
    std::atomic<U> pipelineJobs{},pipelineId{},pipelineCount{},longestMs{},cacheBytes{};
    std::atomic<U> accepted{},generated{},skipped{},incomplete{},refresh{},renderUs{},audioFrames{},audioDrops{},restarts{};
#ifdef TERMINA_BOOT
    desktop::MmTiming timing;
#endif
    RenderJournal events;
};
Heartbeat beat;
}

extern "C" void winGpuStage(const char* name,const void* props){
    if(props){
        auto& p=*static_cast<const VkPhysicalDeviceProperties*>(props);
        beat.vendor=p.vendorID;beat.device=p.deviceID;beat.driver=p.driverVersion;
    }
    beat.stage=name;
}

extern "C" __declspec(dllexport) void heartbeat(char* dest,size_t size){
    const auto age=[](ULONGLONG stamp)->long long{
        return stamp?static_cast<long long>(GetTickCount64()-stamp):-1;
    };
    static const char* steps[]={"waiting","window","setup","pipelines","fence","acquire",
        "submit","present","posted","rebuild","copy","failed","validate"};
    const auto step=unsigned(beat.step.load());
    const auto used=std::snprintf(dest,size,
        "stage=%s frame=%u renders=%u draws=%u vk=%s frame_age_ms=%lld pump_age_ms=%lld "
        "minimized=%d focus=%d xinput=%d audio=%d window=%ux%u gpu=%04x:%04x driver=0x%08x jobs=%u last_pass=%s id=%u compiled=%u max_compile_ms=%u cache_bytes=%u hz=%u accepted=%u interpolated=%u skipped=%u incomplete=%u render_us=%u audio_frames=%u audio_drops=%u gpu_restarts=%u",
        beat.stage.load(),beat.frames.load(),beat.renders.load(),beat.draws.load(),
        step<std::size(steps)?steps[step]:"unknown",age(beat.lastFrame.load()),age(beat.pump.load()),
        int(beat.minimized.load()),int(beat.focused.load()),int(beat.controller.load()),int(beat.sound.load()),
        beat.width.load(),beat.height.load(),beat.vendor.load(),beat.device.load(),beat.driver.load(),
        beat.pipelineJobs.load(),beat.compiling.load(),beat.pipelineId.load(),beat.pipelineCount.load(),beat.longestMs.load(),beat.cacheBytes.load(),
        beat.refresh.load(),beat.accepted.load(),beat.generated.load(),beat.skipped.load(),beat.incomplete.load(),
        beat.renderUs.load(),beat.audioFrames.load(),beat.audioDrops.load(),beat.restarts.load());
#ifdef TERMINA_BOOT
    if(used>0 && size_t(used)<size){
        const auto& t=beat.timing;
        std::snprintf(dest+used,size-used,
            " mm_clock=2 base_us=%u p95_us=%u game_us=%u vblank_us=%u ui_us=%u handoff_us=%u ticks_30=%u",
            t.avg.load(),t.p95.load(),t.game.load(),t.vblank.load(),t.ui.load(),t.send.load(),t.ticks.load());
    }
#else
    (void)used;
#endif
}
extern "C" __declspec(dllexport) void liveEvents(char* dest,size_t size) try {
    const auto rows=beat.events.snapshot();
    if(size && rows.size()<size)std::memcpy(dest,rows.c_str(),rows.size()+1);
}catch(...){if(size)dest[0]=0;}
