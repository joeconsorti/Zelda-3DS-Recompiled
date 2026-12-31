// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include "port/presentation.hpp"
#include "preferences.hpp"
#include <condition_variable>
#include <thread>

// Both the 60 Hz simulation and the independent display thread keep an
// absolute phase. Reuse one high resolution waitable timer per thread, with
// normal Win32 timers as a fallback on older releases of Windows.
class FrameTimer {
    HANDLE timer=CreateWaitableTimerExW(nullptr,nullptr,0x2,TIMER_ALL_ACCESS);
public:
    FrameTimer(){if(!timer)timer=CreateWaitableTimerW(nullptr,FALSE,nullptr);}
    FrameTimer(const FrameTimer&)=delete;
    ~FrameTimer(){if(timer)CloseHandle(timer);}
    template<typename T> void until(T deadline,HANDLE cancel=nullptr){
        using namespace std::chrono;
        auto left=duration_cast<nanoseconds>(deadline-T::clock::now()).count();
        if(left<=0)return;
        LARGE_INTEGER due{};due.QuadPart=-std::max<long long>(1,left/100);
        if(timer&&SetWaitableTimer(timer,&due,0,nullptr,nullptr,FALSE)){
            HANDLE handles[]{timer,cancel};
            if(WaitForMultipleObjects(cancel?2:1,handles,FALSE,INFINITE)!=WAIT_FAILED)return;
        }
        std::this_thread::sleep_until(deadline);
    }
};

// Only the consumer thread touches the swapchain while running. Presentation
// owns the source pair and restores the exact poses before accepting new ones.
class Screen {
    Presentation presentation;
    HANDLE cancel=CreateEventW(nullptr,TRUE,FALSE,nullptr);
    std::thread thread;
    std::atomic_bool stopping{},finished{true};
    std::atomic<unsigned> refresh{60};
public:
    std::atomic_bool resize{},failed{},sleeping{};
    void monitor(HWND window){
        MONITORINFOEXW mi{};mi.cbSize=sizeof(mi);
        DEVMODEW mode{};mode.dmSize=sizeof(mode);
        if(GetMonitorInfoW(MonitorFromWindow(window,MONITOR_DEFAULTTONEAREST),&mi) &&
           EnumDisplaySettingsW(mi.szDevice,ENUM_CURRENT_SETTINGS,&mode) && mode.dmDisplayFrequency>=24)
            refresh=std::min<DWORD>(mode.dmDisplayFrequency,480);
        beat.refresh=refresh.load();
    }
#ifdef TERMINA_BOOT
    void beginNameEntry(){presentation.invalidate();}
#endif
    void submit(Frame& input,Wide tick){
#ifdef TERMINA_BOOT
        if(!presentation.submit(input,tick)){++beat.incomplete;return;}
#else
        presentation.submit(input,tick);
#endif
        ++beat.accepted;
    }
    void run(Device& gpu,HWND window,bool interpolation){
        monitor(window);
        if(cancel)ResetEvent(cancel);
        stopping=false;finished=false;
        thread=std::thread([this,&gpu,window,interpolation]{
            try{
                using Clock=std::chrono::steady_clock;
                using namespace std::chrono;
                FrameTimer timer;
                auto deadline=Clock::now();
                Wide submitted=presentation.sourceSequence();
                unsigned consecutive=0;
                while(!stopping){
                    const auto period=nanoseconds(1000000000ll/refresh.load());
                    timer.until(deadline,cancel);
                    if(stopping)break;
                    auto now=Clock::now();
                    // Sample at the scheduled scanout time. Jitter in the OS
                    // wakeup should not change animation velocity. Rebase
                    // after a stall instead of posting several catch-up frames.
                    if(now-deadline>period/2)deadline=now;
                    const auto sample=deadline;
                    deadline+=period;
                    if(sleeping || IsIconic(window)){deadline=now+milliseconds(32);continue;}
                    if(resize.exchange(false)||gpu.needsSurface()){
                        if(!gpu.detachSurface()||!gpu.attachSurface(window)){failed=true;break;}
                    }
                    const auto ns=duration_cast<nanoseconds>(sample.time_since_epoch()).count();
                    const auto out=presentation.next(ns,period.count(),interpolation
#ifndef TERMINA_BOOT
                        ,hyrule::Chart::refresh
#endif
                    );
                    if(!out.frame || stopping)continue;
                    auto seq=presentation.sourceSequence();
                    if(seq>submitted+1)beat.skipped+=unsigned(seq-submitted-1);
                    submitted=seq;
                    const auto start=Clock::now();
#ifdef TERMINA_BOOT
                    // Keep trails on the game clock, as in Android's draw().
                    const bool rendered=gpu.render(*out.frame,out.generated);
#else
                    const bool rendered=gpu.render(*out.frame);
#endif
                    if(!rendered){
                        if(gpu.needsSurface() && ++consecutive<3)continue;
                        failed=true;break;
                    }
                    consecutive=0;
                    beat.renderUs=unsigned(duration_cast<microseconds>(Clock::now()-start).count());
                    ++beat.renders;
                    if(out.generated)++beat.generated;
                    beat.step=Device::Step::Posted;
                    // Do not try to replay missed refreshes after a cold pipeline.
                    if(Clock::now()>deadline+period)deadline=Clock::now();
                }
            }catch(...){failed=true;}
            finished=true;
        });
    }
    void stop(){
        if(!thread.joinable())return;
        stopping=true;if(cancel)::SetEvent(cancel);
        // A Win32 Vulkan driver can send synchronous messages during present.
        while(!finished){winPumpPipeline();::Sleep(1);}
        thread.join();
        presentation.invalidate();presentation.clear();
    }
    ~Screen(){stop();if(cancel)CloseHandle(cancel);}
};
