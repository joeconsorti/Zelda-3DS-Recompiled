// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include "../render/device.hpp"
#include "../render/window_copy.hpp"
#include <android/log.h>
#include <android/native_window.h>
#include <memory>
namespace saria::port {
struct WindowPresenter {
    using Step=Device::Step;
    std::atomic<Step> step{Step::Waiting};
    std::atomic_bool copyOutput{};
    bool recoveringDevice{},configured{};
    int misses{};
    WindowCopy bufferSize{0,0};
    Device::View copiedView{};
    bool filterFailed{};
    // Run with display held. A replacement window gets a new chance at
    // direct Vulkan. Never reconnect a CPU-locked producer to a swapchain.
    void retrySurface(std::unique_ptr<Device>& gpu){
        if(++misses<3)return;
        __android_log_print(ANDROID_LOG_WARN,"Saria","Switching to Vulkan readback at step %d",int(step.load()));
        step=Step::Rebuild;
        gpu.reset();
        copyOutput=true;
        configured=false;
    }
    bool postPixels(const std::unique_ptr<Device>& gpu,ANativeWindow* window,Device::View view){
        step=Step::Copy;
        if(!configured || copiedView!=view){
            configured=false;
            bufferSize=WindowCopy(ANativeWindow_getWidth(window),ANativeWindow_getHeight(window),
                                  view!=Device::View::Dual,view==Device::View::Touch);
            if(!bufferSize.width || ANativeWindow_setBuffersGeometry(window,bufferSize.width,
                    bufferSize.height,WINDOW_FORMAT_RGBX_8888)!=0)return false;
            copiedView=view;
            configured=true;
        }
        ANativeWindow_Buffer out{};
        if(ANativeWindow_lock(window,&out,nullptr)!=0)return false;
        const bool ok=out.format==WINDOW_FORMAT_RGBX_8888 &&
            bufferSize.copy(out.bits,out.width,out.height,out.stride,gpu->pixels());
        return ANativeWindow_unlockAndPost(window)==0 && ok;
    }
    template<class Configure,class Bind>
    bool ensureDevice(ANativeWindow* window,std::unique_ptr<Device>& gpu,Configure configure,Bind bind){
        const bool copy=copyOutput.load();
        if(!copy && gpu && !gpu->hasSurface()){
            step=Step::Window;
            if(!gpu->attachSurface(window)){
                const bool stale=gpu->needsSurface();
                gpu.reset();
                if(stale){retrySurface(gpu);return true;}
            }
        }
        if(!gpu){
            step=Step::DeviceSetup;
            gpu=std::make_unique<Device>();
            gpu->progress=&step;
            configure(*gpu,copy,filterFailed);
            if(!gpu->init(copy?nullptr:window,UINT32_MAX,(gpu->features&(15|Device::Mist))!=0 || (!copy && (gpu->features&Device::Grass)))){
                if(gpu->features || gpu->resolution){
                    filterFailed=true;
                    gpu.reset();
                    return true;
                }
                gpu.reset();
                if(copy)return false;
                retrySurface(gpu);
                return true;
            }
            bind(*gpu);
        }
        return true;
    }
    template<class Configure,class Bind,class Posted>
    bool present(ANativeWindow* window,Device::View view,std::unique_ptr<Device>& gpu,
                 const Frame& frame,bool clear,Configure configure,Bind bind,Posted posted){
        if(!ensureDevice(window,gpu,configure,bind))return false;
        if(!gpu)return true;
        const bool copy=copyOutput.load();
        if(clear?gpu->clearScreen():gpu->render(frame)){
            if(copy){
                if(!postPixels(gpu,window,view))return true;
            }else if(!gpu->presented()){
                // A timed-out acquire has no outstanding image. A pending
                // fence, however, must finish before retiring its resources.
                if(step.load()==Step::Acquire)retrySurface(gpu);
                return true;
            }
            step=Step::Posted;
            posted(*gpu);
            recoveringDevice=false;
            misses=0;
            return true;
        }
        if(gpu->needsRebuild()){
            step=Step::Rebuild;
            gpu.reset();
            if(recoveringDevice)return false;
            recoveringDevice=true;
            return true;
        }
        if(copy || !gpu->needsSurface())return false;
        if(!gpu->detachSurface())gpu.reset();
        retrySurface(gpu);
        return true;
    }
};
}
