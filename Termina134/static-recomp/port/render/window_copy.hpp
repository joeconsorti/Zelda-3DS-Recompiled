// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include <algorithm>
#include <cstdint>
#include <cstring>
#include <cmath>

namespace saria::port {
// The recovery surface has to preserve *the whole window*. Cropping a
// fixed game rectangle would also crop face icons over the letterbox.
// Keep the readback below the smallest device arena's 1 MiB reservation.
struct GameReadback {
    int width{},height{};
    GameReadback(int w,int h){
        if(w<=0 || h<=0)return;
        double scale=std::max(400./w,240./h);
        scale=std::min({1.,scale,std::sqrt(262144./(double(w)*h)),4096./w,4096./h});
        width=int(w*scale);height=int(h*scale);
    }
    bool copy(void* output,int w,int h,int stride,const unsigned char* pixels)const{
        if(!width || !height || !pixels || !output || w!=width || h!=height || stride<w)return false;
        for(int i=0;i<h;++i)
            std::memcpy(static_cast<unsigned char*>(output)+size_t(i)*stride*4,pixels+size_t(i)*w*4,w*4);
        return true;
    }
};
// Legacy capture layout. Pack the Vulkan readback (400x480, lower view at
// 40,240) into a window buffer with the same aspect ratio as the display.
// A fixed-size game pixel maps to the corresponding TouchControls viewport.
struct WindowCopy {
    int width{},height{};
    bool wide{},single{},lower{};
    explicit WindowCopy(int w,int h,bool solo=false,bool touch=false):single(solo),lower(touch){
        if(w<=0 || h<=0)return;
        wide=w>h;
        width=single?(lower?320:400):(wide?720:400);
        height=single||wide?240:480;
        if(int64_t(width)*h>int64_t(height)*w)
            height=int((int64_t(width)*h+w/2)/w);
        else width=int((int64_t(height)*w+h/2)/h);
        if(width>4096 || height>4096)width=height=0;
    }
    bool copy(void* output,int w,int h,int stride,const unsigned char* pixels)const{
        if(!width || !height || !pixels || !output || w!=width || h!=height || stride<w)return false;
        auto* dst=static_cast<unsigned char*>(output);
        const int span=single?(lower?320:400):(wide?720:400),rows=single||wide?240:480;
        const int x=(w-span)/2,y=(h-rows)/2;
        for(int row=0;row<h;++row){
            auto* line=dst+size_t(row)*stride*4;
            const int i=row-y;
            if(i<0 || i>=rows){
                std::memset(line,0,w*4);
                continue;
            }
            std::memset(line,0,x*4);
            if(single){
                const int start=lower?240*400+40:0;
                std::memcpy(line+x*4,pixels+(start+400*i)*4,span*4);
                std::memset(line+(x+span)*4,0,(w-x-span)*4);
                continue;
            }
            std::memcpy(line+x*4,pixels+i*1600,1600);
            if(wide)std::memcpy(line+(x+400)*4,pixels+(i+240)*1600+160,1280);
            const int right=x+(wide?720:400);
            std::memset(line+right*4,0,(w-right)*4);
        }
        return true;
    }
};
}
